// Joins the front with the sound behind it, and remembers the settings until the next visit.
import { Sound } from './sound.js';
import { Front, keys, scales } from './front.js';

export const sound = new Sound();

//---- What is remembered ----------------------------------------------------------------------------------------------
const store = 'terrawire audio', settings = { knobs: [0, 0, 0, 0, 0], key: 0, scale: 0, noise: true, microphone: '', speaker: '', gains: [], next: 1 };
try
{
    const old = JSON.parse (localStorage.getItem (store)) ?? {}, whole = (x, most) => Number.isInteger (x) && x >= 0 && x < most;
    if (Array.isArray (old.knobs)) settings.knobs = settings.knobs.map ((zero, k) => Number.isFinite (old.knobs[k]) ? old.knobs[k] : zero);
    if (whole (old.key, keys.length)) settings.key = old.key;
    if (whole (old.scale, scales.length)) settings.scale = old.scale;
    if (whole (old.next, 1e6)) settings.next = Math.max (1, old.next);
    for (const name of ['microphone', 'speaker']) if (typeof old[name] === 'string') settings[name] = old[name];
    if (Array.isArray (old.gains)) settings.gains = old.gains.filter (g => Array.isArray (g) && typeof g[0] === 'string' && g[1] >= 0 && g[1] <= 40);
    settings.noise = old.noise !== false;
}
catch { /* a private window remembers nothing */ }

function remember (news)
{
    Object.assign (settings, news);
    try { localStorage.setItem (store, JSON.stringify (settings)); } catch { /* the same */ }
}

Object.assign (sound, { microphone: settings.microphone, speaker: settings.speaker, gains: new Map (settings.gains), next: settings.next });
sound.onGain = () => remember ({ gains: [...sound.gains].slice (-10) });
sound.set ({ knobs: settings.knobs, key: settings.key, scale: settings.scale, noise: settings.noise });

//---- The display -----------------------------------------------------------------------------------------------------
let note = '', noteUntil = 0, liveSince = 0;

/** Says something for a moment. Two lines of sixteen characters. */
function tell (text)
{
    note = text;
    noteUntil = performance.now() + 3000;
}

function clock (seconds)
{
    const tenths = Math.floor (10 * seconds + 1e-6), minutes = Math.floor (tenths / 600), rest = String (Math.floor (tenths / 10) % 60).padStart (2, '0');
    return minutes < 60 ? `${minutes}:${rest}.${tenths % 10}` : `${Math.floor (minutes / 60)}:${String (minutes % 60).padStart (2, '0')}:${rest}`;
}

const withGaps = (name, gaps) => gaps > 0 ? `${name.slice (5)}, ${gaps} ${gaps === 1 ? 'gap' : 'gaps'}` : name;

function read()
{
    const time = clock (sound.seconds), take = sound.current, now = performance.now(), show = (state, detail, dot = false) => ({ time, state, detail, dot });
    if (sound.recording > 0) return show ('RECORDING', sound.latest.tooLoud ? 'Mic too loud' : withGaps (`Take ${String (sound.recording).padStart (3, '0')}`, sound.latest.gaps), Math.floor (now / 500) % 2 === 0);
    if (sound.playing) return show ('PLAYING', take.name);
    if (sound.asking) return show ('', 'Please allow the microphone');
    if (sound.trouble !== '') return show ('', sound.trouble);
    if (now < noteUntil) return show ('', note);
    if (! sound.ready) return show ('LOADING', 'One moment');
    if (sound.hearing && sound.latest.turnedDown < -8) return show ('WHISTLE', 'Use headphones');
    if (sound.hearing && now - liveSince < 5000) return show ('LIVE', 'Use headphones');
    const state = sound.hearing ? 'LIVE' : take === null ? 'READY' : take.saved ? 'SAVED' : 'DONE';
    return show (state, take === null ? 'Press RECORD' : withGaps (take.name, take.gaps));
}

//---- The buttons -----------------------------------------------------------------------------------------------------
async function toggleRecording()
{
    noteUntil = 0;
    if (sound.recording > 0) return sound.stop();
    await sound.record();
    remember ({ next: sound.next, microphone: sound.microphone });
}

function togglePlaying()
{
    if (sound.playing) sound.stopPlaying();
    else if (sound.current !== null) sound.play();
}

async function toggleHearing()
{
    liveSince = performance.now();
    if (! await sound.setHearing (! sound.hearing)) tell ('No sound output');
}

const canDragOut = navigator.userAgentData !== undefined;               // browsers made from Chromium can drag a file out of a page
const free = () => sound.recording === 0;

const deck = {
    record: { name: 'Record', sign: 'record', colour: [255, 53, 36], isLit: () => sound.recording > 0, press: toggleRecording, tip: () => 'Record your finished voice (R)' },
    play: { name: 'Play', sign: 'play', colour: [53, 224, 106], isLit: () => sound.playing, isEnabled: () => free() && sound.current !== null, press: togglePlaying, tip: () => 'Play the take (space bar)' },
    noise: { name: 'Noise filter', sign: 'noise', colour: [58, 164, 255], isLit: () => settings.noise, press: () => { remember ({ noise: ! settings.noise }); sound.set ({ noise: settings.noise }); },
             tip: () => 'Takes out fans, hiss, hum and typing' },
    hear: { name: 'Hear myself', sign: 'hear', colour: [255, 176, 46], isLit: () => sound.hearing, press: toggleHearing, tip: () => 'Plays your finished voice live. Wear headphones, or the speakers will howl' },
    download: { name: 'Download', sign: 'download', colour: [214, 226, 255], isLit: () => sound.current !== null && ! sound.current.saved, isEnabled: () => sound.current !== null, press: () => sound.download(),
                tip: () => 'Save the take as a WAV file' },

    display: {
        read,
        tip: () => canDragOut ? 'Click for all takes. You can also drag the take from here into a folder' : 'Click for all takes',
        press (element, e)
        {
            if (! free()) return;
            if (sound.takes.length === 0) return tell ('No takes yet');
            front.menu.open (element, sound.takes.map (t => `${t.name}  ${clock (t.seconds)}${t.saved ? '  saved' : ''}`), sound.takes.indexOf (sound.current), which => sound.choose (sound.takes[which]), e);
        },
        drag (e)
        {
            const take = sound.current;
            if (take === null || ! canDragOut || ! free()) return e.preventDefault();
            e.dataTransfer.effectAllowed = 'copy';
            e.dataTransfer.setData ('DownloadURL', `audio/wav:${take.name}.wav:${take.address}`);
            e.target.addEventListener ('dragend', end => { if (end.dataTransfer.dropEffect !== 'none') take.saved = true; }, { once: true });
        },
    },

    microphone: {
        name: 'Microphone',
        choices: () => sound.microphones.map (m => m.name),
        chosen: () => sound.microphones.findIndex (m => m.id === sound.microphone),
        text: () => sound.isListening ? sound.microphones.find (m => m.id === sound.microphone)?.name ?? 'Microphone' : sound.allowed ? 'None' : 'Click to allow',
        relevant: free,
        enabled: free,
        before: async () => sound.isListening || sound.microphones.length > 0 || (await sound.openMicrophone(), false),
        pick: async which => { await sound.openMicrophone (sound.microphones[which].id); remember ({ microphone: sound.microphone }); },
        tip: () => free() ? sound.isListening ? deck.microphone.text() : 'The browser asks you once' : 'Stop recording first',
    },
    speaker: {
        name: 'Speaker',
        choices: () => sound.speakers.map (s => s.name),
        chosen: () => sound.speakers.findIndex (s => s.id === sound.speaker),
        text: () => sound.speakers.find (s => s.id === sound.speaker)?.name ?? 'System default',
        relevant: free,
        enabled: free,
        pick: async which => { await sound.setSpeaker (sound.speakers[which].id); remember ({ speaker: sound.speaker }); },
        tip: () => free() ? deck.speaker.text() : 'Stop recording first',
    },
};

const front = new Front (document.getElementById ('device'), settings, {
    knob: (which, value) => { settings.knobs[which] = value; remember(); sound.set ({ knobs: settings.knobs }); },
    key: which => { remember ({ key: which }); sound.set ({ key: which }); },
    scale: which => { remember ({ scale: which }); sound.set ({ scale: which }); },
}, deck);

//---- The page --------------------------------------------------------------------------------------------------------
document.addEventListener ('keydown', e =>
{
    if (e.ctrlKey || e.metaKey || e.altKey || e.repeat || front.menu.isOpen) return;
    if (e.key === 'r' || e.key === 'R') toggleRecording();
    else if (e.key === ' ' && ! e.target.closest ('button, a, summary')) togglePlaying();
    else return;
    e.preventDefault();
});

window.addEventListener ('beforeunload', e => { if (sound.unsaved) e.preventDefault(); });      // the browser asks whether to leave

(function picture()
{
    requestAnimationFrame (picture);
    if (front.refresh (sound.levels)) sound.look();
})();

sound.begin();
