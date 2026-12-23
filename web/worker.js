// The microphone's side: noise filter, effects and recording.
//
// This runs beside the page and at the pace of the microphone. Web pages usually let the loudspeaker set the pace, and drop
// or repeat a little sound whenever the two devices' clocks have drifted apart. Here nothing gets lost: a recording holds
// every sample the microphone has delivered, however busy the page, the loudspeaker or the computer is.
import { startEngine } from './engine.js';

let studio;
let rate = 0, block = 0, channels = 0;                                  // what the microphone delivers
let speaker = null, hearing = false, tail = 0;                          // the port to the loudspeaker; portions still to send
let listening = 0;                                                      // counts the microphones, to tell the current one from old ones
let microphone = null, fresh = false;                                   // the current one: { id, gain }; whether nothing has been heard from it yet
let gaps = 0, loudAt = -1e9, heard = 0;
let take = null;

const settings = { knobs: [0, 0, 0, 0, 0], key: 0, scale: 0, noise: true };

function apply()
{
    if (studio === undefined) return;
    settings.knobs.forEach ((value, k) => studio.setKnob (k, value));
    studio.setNotes (settings.key, settings.scale);
    studio.setNoiseFilter (settings.noise ? 1 : 0);
    studio.setHearing (hearing ? 1 : 0);
}

//---- The microphone --------------------------------------------------------------------------------------------------
function connect (newRate, newBlock, newChannels)
{
    if (rate !== newRate || block !== newBlock)
    {
        if (take !== null && take.length > 0) finish();                 // a file has one sample rate
        rate = newRate;
        block = newBlock;
        studio.prepare (rate, Math.min (block, studio.most()));
        apply();
        if (take !== null) { take.rate = studio.rate(); studio.setRecording (take.ending ? 0 : 1); }    // somebody was quicker than the microphone
        speaker?.postMessage ({ rate: studio.rate(), block: Math.round (block * studio.rate() / rate) });
    }
    if (fresh) { studio.startWith (microphone.gain); fresh = false; }
    channels = Math.min (newChannels, 8);
}

/** Up to most() samples, which are in the engine's input already. */
function work (samples)
{
    const made = studio.run (channels, samples);
    heard += samples;
    if (studio.tooLoud()) loudAt = performance.now();

    const bytes = studio.wavBytes();
    if (take !== null && bytes > 0) take.add (studio.bytes (studio.wav(), bytes));

    if (speaker !== null && (hearing || tail > 0))
    {
        tail = hearing ? 20 : tail - 1;                                 // silence until the loudspeaker is told to stop
        const left = studio.at (studio.heard (0), made).slice(), right = studio.at (studio.heard (1), made).slice();
        speaker.postMessage ({ left, right }, [left.buffer, right.buffer]);
    }
    if (take !== null && take.ending && bytes < 6 * made) finish();      // faded out
}

function silence (samples)
{
    for (let left = samples; left > 0;)
    {
        const n = Math.min (left, studio.most());
        for (let c = 0; c < channels; ++c) studio.at (studio.input (c), n).fill (0);
        work (n);
        left -= n;
    }
}

/** One portion of sound as the browser hands it out. */
function takeIn (sound)
{
    const { numberOfFrames: n, numberOfChannels, sampleRate } = sound;
    connect (sampleRate, n, numberOfChannels);
    for (let from = 0; from < n;)
    {
        const count = Math.min (n - from, studio.most());
        for (let c = 0; c < channels; ++c)
            sound.copyTo (studio.at (studio.input (c), count), { planeIndex: c, frameOffset: from, frameCount: count, format: 'f32-planar' });
        work (count);
        from += count;
    }
    sound.close();
}

/** Reads what the browser hands out as it comes from the microphone. */
async function listen (stream)
{
    const mine = ++listening, reader = stream.getReader();
    let expected = null, late = [], by = 0;                             // when the next portion should start; portions that came later than that
    for (;;)
    {
        const { value: sound, done } = await reader.read();
        if (done || mine !== listening) { sound?.close(); break; }

        // Is a portion late, or has the system lost some sound? A delay is made up for soon. Only if four in a row are late,
        // something is missing: then silence takes its place, so that the rest stays in time with the music.
        const delay = expected === null ? 0 : sound.timestamp - expected, length = sound.numberOfFrames * 1e6 / sound.sampleRate, end = sound.timestamp + length;
        if (delay > 5000)
        {
            by = late.length === 0 ? delay : Math.min (by, delay);
            late.push (sound);
            expected += length;
            if (late.length < 4) continue;
            ++gaps;
            if (rate > 0) silence (Math.round (Math.min (by * 1e-6, 10) * rate));
        }
        else late.push (sound);
        late.forEach (takeIn);
        late = [];
        expected = end;
    }
    if (mine === listening) late.forEach (takeIn); else late.forEach (sound => sound.close());
    reader.cancel().catch (() => {});
    if (mine === listening) postMessage ({ lost: true });
}

/** The same through an audio worklet, for browsers that cannot do the above. */
function listenTo (port, newRate, newChannels)
{
    const mine = ++listening;
    port.onmessage = ({ data }) =>
    {
        if (mine !== listening) return port.close();
        connect (newRate, data[0].length, newChannels);
        data.forEach ((sound, c) => c < channels && studio.at (studio.input (c), sound.length).set (sound));
        work (data[0].length);
    };
}

//---- Takes -----------------------------------------------------------------------------------------------------------
/** A WAV file in the making: 24 bits, two channels. The browser keeps finished pieces out of the working memory. */
class Take
{
    constructor (number)
    {
        this.number = number;
        this.rate = studio.rate();
        this.pieces = [];
        this.piece = new Uint8Array (1 << 20);
        this.filled = this.length = 0;
        this.gapsBefore = gaps;
        this.ending = false;
    }

    get seconds()                                                       { return this.length / (6 * this.rate); }

    add (bytes)
    {
        for (let from = 0; from < bytes.length;)
        {
            const n = Math.min (bytes.length - from, this.piece.length - this.filled);
            this.piece.set (bytes.subarray (from, from + n), this.filled);
            this.filled += n;
            from += n;
            if (this.filled === this.piece.length) this.putAway();
        }
        this.length += bytes.length;
    }

    putAway()
    {
        this.pieces.push (new Blob ([this.piece.subarray (0, this.filled)]));
        this.filled = 0;
    }

    file()
    {
        this.putAway();
        const head = new DataView (new ArrayBuffer (44)), word = (at, text) => [...text].forEach ((letter, k) => head.setUint8 (at + k, letter.charCodeAt (0)));
        word (0, 'RIFF');  head.setUint32 (4, 36 + this.length, true);  word (8, 'WAVEfmt ');  head.setUint32 (16, 16, true);
        head.setUint16 (20, 1, true);  head.setUint16 (22, 2, true);  head.setUint32 (24, this.rate, true);  head.setUint32 (28, 6 * this.rate, true);
        head.setUint16 (32, 6, true);  head.setUint16 (34, 24, true);  word (36, 'data');  head.setUint32 (40, this.length, true);
        return new Blob ([head.buffer, ...this.pieces], { type: 'audio/wav' });
    }
}

/** Fades out with the next portion of sound, or closes the take as it is if there is none. */
function stop()
{
    if (take === null || take.ending) return;
    studio.setRecording (0);
    take.ending = true;
    const mine = take;
    setTimeout (() => take === mine && finish(), 300);
}

function finish()
{
    if (take === null) return;
    studio.setRecording (0);
    const { number, seconds, rate: takeRate, gapsBefore } = take, file = take.length > 0 ? take.file() : null;
    take = null;
    postMessage ({ take: { number, seconds, rate: takeRate, gaps: gaps - gapsBefore, file } });
}

//---- What the page asks for ------------------------------------------------------------------------------------------
function obey ({ data })
{
    if (data.settings) { Object.assign (settings, data.settings); apply(); }
    if (data.about) { microphone = data.about; fresh = true; }
    if (data.microphone) listen (data.microphone);
    if (data.port) listenTo (data.port, data.rate, data.channels);
    if (data.deaf) ++listening;
    if (data.speaker) { speaker = data.speaker; if (rate > 0) speaker.postMessage ({ rate: studio.rate(), block: Math.round (block * studio.rate() / rate) }); }
    if ('hearing' in data) { hearing = data.hearing; studio.setHearing (hearing ? 1 : 0); }
    if (data.record) { finish(); take = new Take (data.record); studio.setRecording (1); }
    if (data.stop) stop();
    if (data.look)
    {
        // Two analyzers and what the display wants to know, once per picture on the screen
        const levels = new Float32Array (30), dB = studio.worthRemembering();
        levels.set (studio.at (studio.spectrum (0), 15), 0);
        levels.set (studio.at (studio.spectrum (1), 15), 15);
        postMessage ({ levels, seconds: take?.seconds ?? 0, gaps: take !== null ? gaps - take.gapsBefore : 0, silence: studio.silence(),
                       tooLoud: performance.now() - loudAt < 2500, turnedDown: studio.turnedDown(), rate, samples: heard,
                       gain: microphone !== null && ! fresh && dB >= 0 ? { id: microphone.id, dB } : null }, [levels.buffer]);
    }
}

// Messages wait until the engine runs
const waiting = [];
onmessage = message => waiting.push (message);
try
{
    const answer = await fetch (new URL ('./studio.wasm', import.meta.url));
    if (! answer.ok) throw new Error (`studio.wasm: ${answer.status}`);
    studio = startEngine (await WebAssembly.compile (await answer.arrayBuffer()));
    apply();
    onmessage = obey;
    waiting.forEach (obey);
    postMessage ({ ready: true });
}
catch (error) { postMessage ({ broken: String (error) }); }
