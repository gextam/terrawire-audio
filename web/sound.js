// Everything behind the front: the microphone, the worker with the effects, the loudspeaker, and the takes.

const beside = file => new URL (file, import.meta.url);

// Every message fits the display: two lines of sixteen characters
const faults = {
    NotAllowedError: 'Mic blocked by the browser',
    NotFoundError: 'No mic found',
    NotReadableError: 'Another app uses the mic',
    AbortError: 'Another app uses the mic',
};

const pause = ms => new Promise (done => setTimeout (done, ms));
const named = number => `Take ${String (number).padStart (3, '0')}`;

export class Sound
{
    microphones = [];                                                   // { id, name }, the system's own preference first
    speakers = [];
    microphone = '';                                                    // the ids of the chosen ones, or nothing for the system's choice
    speaker = '';
    gains = new Map();                                                  // how much louder the voice from each microphone has to be made, in dB, by name
    onGain = () => {};                                                  // these have changed
    allowed = false;                                                    // to use the microphone
    asking = false;                                                     // the browser is asking for that right now
    ready = false;
    broken = false;                                                     // the engine did not load
    hearing = false;
    fault = '';
    takes = [];                                                         // { number, name, seconds, gaps, rate, file, address, saved }, the latest last
    current = null;                                                     // the take that PLAY and DOWNLOAD are about
    recording = 0;                                                      // the number of the take being recorded
    next = 1;                                                           // the number of the next one
    playing = false;
    latest = { levels: new Float32Array (30).fill (-120), seconds: 0, gaps: 0, silence: 0, tooLoud: false, turnedDown: 0, rate: 0 };

    #worker;
    #stream = null;
    #opening = null;                                                    // { id, done }
    #way = null;                                                        // to the loudspeaker: a promise of the context below
    #context = null;
    #carriesMicrophone = false;                                         // then it must go on even when nobody listens
    #node = null;
    #audible = false;                                                   // whether the live sound is switched on, and the switching
    #switching = Promise.resolve();
    #player = new Audio();
    #asked = 0;
    #samples = 0;                                                       // that the worker has heard so far, and when there were new ones
    #samplesAt = 0;

    constructor()
    {
        this.#worker = new Worker (beside ('./worker.js'), { type: 'module' });
        this.#worker.onmessage = ({ data }) => this.#hear (data);
        this.#worker.onerror = () => { this.broken = true; };
        this.#player.onended = this.#player.onerror = () => { this.playing = false; this.#switchLive(); };
        navigator.mediaDevices?.addEventListener ('devicechange', () => this.#devicesChanged());
    }

    //---- The microphone ----------------------------------------------------------------------------------------------
    /** Uses the microphone right away if that has been allowed on an earlier visit. */
    async begin()
    {
        try
        {
            const permission = await navigator.permissions.query ({ name: 'microphone' });
            if (permission.state === 'granted') await this.openMicrophone();
        }
        catch { /* this browser does not tell: wait for a click */ }
    }

    /** Asks for permission where needed. Returns whether there is a microphone now. One after the other: somebody may press
        RECORD while the microphone is still opening. */
    openMicrophone (id = this.microphone)
    {
        if (this.#opening?.id === id) return this.#opening.done;
        const opening = { id }, before = this.#opening?.done ?? Promise.resolve();
        opening.done = before.then (() => this.#open (id)).finally (() => { if (this.#opening === opening) this.#opening = null; });
        this.#opening = opening;
        return opening.done;
    }

    async #open (id)
    {
        if (! navigator.mediaDevices) { this.fault = 'Needs an https address'; return false; }
        this.stop();
        this.#close();

        // Without the browser's own processing, which is made for calls
        const wishes = { echoCancellation: false, noiseSuppression: false, autoGainControl: false, channelCount: { ideal: 2 } };
        let stream;
        this.asking = ! this.allowed;
        try { stream = await navigator.mediaDevices.getUserMedia ({ audio: id ? { ...wishes, deviceId: { exact: id } } : wishes }); }
        catch (error)
        {
            if (id && error.name !== 'NotAllowedError') return this.#open ('');         // not there today: take the system's choice
            this.fault = faults[error.name] ?? 'The mic does not start';
            this.asking = false;
            await this.#findDevices();
            return false;
        }

        this.#stream = stream;
        this.asking = false;
        this.allowed = true;
        this.fault = '';
        const [track] = stream.getAudioTracks();
        track.onended = () => this.#lost (stream);
        this.microphone = track.getSettings().deviceId ?? id;
        await this.#findDevices();

        try { await this.#connect (stream, track); }
        catch (error)
        {
            console.error (error);
            this.#close();
            this.fault = 'The mic does not start';
        }
        return this.#stream !== null;
    }

    /** Passes the microphone's sound on to the worker. */
    async #connect (stream, track)
    {
        const id = track.label || this.microphone, about = { id, gain: this.gains.get (id) ?? -1 };        // the system's choice may be another one by now
        if (globalThis.MediaStreamTrackProcessor)
        {
            // Five seconds may pile up before anything is lost
            const { readable } = new MediaStreamTrackProcessor ({ track, maxBufferSize: 500 });
            this.#worker.postMessage ({ microphone: readable, about }, [readable]);
        }
        else
        {
            const context = await this.#openContext(), { port1, port2 } = new MessageChannel();
            const source = context.createMediaStreamSource (stream), node = new AudioWorkletNode (context, 'microphone', { outputChannelCount: [1] });
            node.port.postMessage ({ port: port1 }, [port1]);
            this.#worker.postMessage ({ port: port2, about, rate: context.sampleRate, channels: track.getSettings().channelCount ?? 1 }, [port2]);
            source.connect (node).connect (context.destination);
            this.#carriesMicrophone = true;
            context.resume();
        }
    }

    #close()
    {
        if (this.#stream === null) return;
        this.#worker.postMessage ({ deaf: true });
        for (const track of this.#stream.getTracks()) { track.onended = null; track.stop(); }
        this.#stream = null;
    }

    #lost (stream)
    {
        if (stream !== this.#stream) return;
        this.stop();
        this.#close();
        this.fault = 'The mic is unplugged';
    }

    async #devicesChanged()
    {
        const wanted = this.microphone;
        await this.#findDevices();
        if (this.allowed && this.#stream === null && this.microphones.length > 0)
            this.openMicrophone (this.microphones.some (m => m.id === wanted) ? wanted : '');
    }

    /** The names are only told after the microphone has been allowed. */
    async #findDevices()
    {
        const all = await navigator.mediaDevices.enumerateDevices();
        const list = kind =>
        {
            const some = all.filter (d => d.kind === kind && d.label), usual = some.find (d => d.deviceId === 'default');
            const real = some.filter (d => d.deviceId !== 'default' && d.deviceId !== 'communications');
            const isUsual = d => usual !== undefined && usual.label.endsWith (d.label);
            return real.sort ((a, b) => isUsual (b) - isUsual (a)).map (d => ({ id: d.deviceId, name: d.label.replace (/ \([0-9a-f]{4}:[0-9a-f]{4}\)$/, '').replace (/\(\d+- /, '(') }));
        };
        this.microphones = list ('audioinput');
        this.speakers = 'setSinkId' in AudioContext.prototype ? list ('audiooutput') : [];
        if (this.microphone === 'default' && this.microphones.length > 0) this.microphone = this.microphones[0].id;
        if (! this.speakers.some (s => s.id === this.speaker)) this.speaker = this.speakers[0]?.id ?? '';
    }

    //---- The loudspeaker ---------------------------------------------------------------------------------------------
    /** The way to the loudspeaker. Its parts have to be fetched first, so everybody waits for the same promise. */
    #openContext()
    {
        return this.#way ??= this.#makeContext().catch (error => { this.#way = this.#context = this.#node = null; throw error; });
    }

    async #makeContext()
    {
        // As quick as the loudspeaker allows. With the right one from the start: no other shall make a sound.
        const chosen = this.speaker !== '' && this.speaker !== this.speakers[0]?.id, context = new AudioContext ({ latencyHint: 0, ...(chosen && { sinkId: this.speaker }) });
        this.#context = context;
        const [answer] = await Promise.all ([fetch (beside ('./speaker.wasm')), context.audioWorklet.addModule (beside ('./worklet.js'))]);
        if (! answer.ok) throw new Error (`speaker.wasm: ${answer.status}`);
        this.#node = new AudioWorkletNode (context, 'speaker', { numberOfInputs: 0, outputChannelCount: [2],
                                                                 processorOptions: { engine: await answer.arrayBuffer(), block: Math.max (128, Math.round (context.baseLatency * context.sampleRate)) + Math.round (0.005 * context.sampleRate) } });
        this.#node.connect (context.destination);
        const { port1, port2 } = new MessageChannel();
        this.#node.port.postMessage ({ port: port1 }, [port1]);
        this.#worker.postMessage ({ speaker: port2 }, [port2]);
        await this.#useSpeaker();
        return context;
    }

    async #useSpeaker()
    {
        if (this.speaker === '') return;
        const usual = this.speaker === this.speakers[0]?.id;
        try { await this.#context?.setSinkId?.(usual ? '' : this.speaker); } catch { /* gone: the system's choice goes on */ }
        try { await this.#player.setSinkId?.(usual ? '' : this.speaker); } catch { /* the same */ }
    }

    async setSpeaker (id)
    {
        this.speaker = id;
        await this.#useSpeaker();
    }

    /** To hear yourself. Call this from a click: browsers insist on that before a page may make a sound. Returns false if there
        is no way to the loudspeaker. */
    async setHearing (shouldHear)
    {
        if (shouldHear) this.#openContext().then (context => context.resume()).catch (() => { /* see #switchLive */ });
        if (shouldHear && this.#stream === null && ! await this.openMicrophone()) return true;
        this.hearing = shouldHear;
        await this.#switchLive();
        return this.hearing === shouldHear;
    }

    /** Switches the live sound on or off as it should be now, one change after the other. */
    #switchLive()
    {
        return this.#switching = this.#switching.then (async () =>
        {
            const on = this.hearing && ! this.playing;
            if (on === this.#audible) return;
            this.#audible = on;
            if (on)
            {
                // A loudspeaker swallows a lot at once when it starts, so give it a quarter of a second of silence first
                const context = await this.#openContext(), from = context.currentTime;
                await context.resume();
                for (let k = 0; k < 60 && context.currentTime < from + 0.25; ++k) await pause (25);
                this.#node.port.postMessage ({ awake: true });
                this.#worker.postMessage ({ hearing: true });
            }
            else
            {
                this.#worker.postMessage ({ hearing: false });
                await pause (120);                                      // until it has faded out
                this.#node.port.postMessage ({ awake: false });
                if (! this.hearing && ! this.#carriesMicrophone) await this.#context.suspend();
            }
        }).catch (error =>
        {
            console.error (error);
            this.hearing = this.#audible = false;
        });
    }

    //---- Settings ----------------------------------------------------------------------------------------------------
    /** @param settings  any of knobs (five numbers), key, scale, noise */
    set (settings)                                                      { this.#worker.postMessage ({ settings }); }

    //---- Takes -------------------------------------------------------------------------------------------------------
    async record()
    {
        if (this.recording > 0) return;
        this.stopPlaying();
        if (this.#stream === null && ! await this.openMicrophone()) return;
        this.recording = this.next++;
        this.current = null;
        this.latest.seconds = 0;
        this.#worker.postMessage ({ record: this.recording });
    }

    stop()                                                              { if (this.recording > 0) this.#worker.postMessage ({ stop: true }); }

    async play()
    {
        if (this.recording > 0 || this.current === null) return;
        this.playing = true;
        this.#switchLive();
        this.#player.src = this.current.address;
        try { await this.#player.play(); } catch { this.playing = false; }
        if (! this.playing) this.#switchLive();
    }

    stopPlaying()
    {
        this.#player.pause();
        this.playing = false;
        this.#switchLive();
    }

    choose (take)                                                       { this.stopPlaying(); this.current = take; }

    download (take = this.current)
    {
        if (take === null) return;
        const link = Object.assign (document.createElement ('a'), { href: take.address, download: `${take.name}.wav` });
        link.click();
        take.saved = true;
    }

    get unsaved()                                                       { return this.recording > 0 || this.takes.some (t => ! t.saved); }

    /** Position in the take being recorded or played, or else the length of the chosen one. */
    get seconds()                                                       { return this.recording > 0 ? this.latest.seconds : this.playing ? this.#player.currentTime : this.current?.seconds ?? 0; }

    //---- For the front -----------------------------------------------------------------------------------------------
    /** What the user should know about, or nothing. */
    get trouble()
    {
        if (this.broken) return 'Loading failed';
        if (this.fault !== '') return this.fault;
        if (this.#stream !== null && this.latest.silence > 5) return 'This mic is silent';
        if (this.latest.tooLoud) return 'The mic is too loud';
        return '';
    }

    get isListening()                                                   { return this.#stream !== null; }

    /** 15 for what comes in and 15 for what goes out, in dB, or nothing when the microphone has stopped. */
    get levels()                                                        { return this.#stream !== null && performance.now() - this.#samplesAt < 150 ? this.latest.levels : null; }

    /** Call this once per picture on the screen: `latest` is brought up to date as soon as the worker finds the time. */
    look()
    {
        const time = performance.now();
        if (! this.ready || (this.#asked > 0 && time - this.#asked < 1000)) return;
        this.#asked = time;
        this.#worker.postMessage ({ look: true });
    }

    /** How the loudspeaker is doing, for the tests. */
    async report()
    {
        if (this.#node === null) return null;
        const answer = await new Promise (done => { this.#node.port.onmessage = ({ data }) => done (data); this.#node.port.postMessage ({ ask: true }); });
        const { sampleRate, baseLatency, outputLatency, state } = this.#context;
        return { ...answer, sampleRate, baseLatency, outputLatency, state };
    }

    #hear (data)
    {
        if (data.ready) this.ready = true;
        if (data.broken) this.broken = true;
        if (data.levels)
        {
            this.latest = data;
            this.#asked = 0;
            if (data.samples !== this.#samples) { this.#samples = data.samples; this.#samplesAt = performance.now(); }
            if (data.gain && ! (Math.abs (data.gain.dB - this.gains.get (data.gain.id)) < 1))
            {
                this.gains.delete (data.gain.id);                       // the latest comes last
                this.gains.set (data.gain.id, data.gain.dB);
                this.onGain();
            }
        }
        if (data.lost && this.#stream !== null) this.#lost (this.#stream);
        if (data.take)
        {
            const { number, file } = data.take;
            if (number === this.recording) this.recording = 0;
            if (file === null) return;
            const take = { ...data.take, name: named (number), address: URL.createObjectURL (file), saved: false };
            this.takes.push (take);
            if (this.recording === 0) this.current = take;
        }
    }
}
