// The loudspeaker's side, and a stand-in for the microphone in browsers that do not hand out its sound directly.
import { startEngine } from './engine.js';

/** Seconds, on a clock that goes on between calls. Worklets of most browsers have only the coarser one. */
const now = globalThis.performance?.now ? () => 0.001 * performance.now() : () => 0.001 * Date.now();

/** Plays what the worker sends. The loudspeaker has a clock of its own: app/ClockBridge.cpp stretches or squeezes the sound
    by a few millionths to fit it. */
registerProcessor ('speaker', class extends AudioWorkletProcessor
{
    constructor ({ processorOptions })
    {
        super();
        this.bridge = startEngine (processorOptions.engine);
        this.awake = false;
        this.port.onmessage = ({ data }) =>
        {
            if ('awake' in data) { this.awake = data.awake; this.bridge.setOutput (sampleRate, processorOptions.block); }       // starts afresh
            if (data.port) data.port.onmessage = message => this.arrive (message.data);
            if (data.ask) this.port.postMessage ({ delay: this.bridge.delay(), drift: this.bridge.drift(), dropouts: this.bridge.dropouts(), fine: globalThis.performance?.now !== undefined });
        };
    }

    arrive ({ left, right, rate, block })
    {
        const { bridge } = this;
        if (rate) return bridge.setInput (rate, block);
        const n = Math.min (left.length, bridge.most());
        bridge.at (bridge.input (0), n).set (left.subarray (0, n));
        bridge.at (bridge.input (1), n).set (right.subarray (0, n));
        bridge.push (n, now());
    }

    process (inputs, [output])
    {
        const { bridge } = this, n = output[0].length;
        if (! this.awake) return true;
        bridge.pull (n, now());
        output.forEach ((side, c) => side.set (bridge.at (bridge.output (Math.min (c, 1)), n)));
        return true;
    }
});

/** Collects the microphone's sound and passes it to the worker. */
registerProcessor ('microphone', class extends AudioWorkletProcessor
{
    constructor()
    {
        super();
        this.sound = [];
        this.filled = 0;
        this.port.onmessage = ({ data }) => { this.worker = data.port; };
    }

    process ([input])
    {
        const size = 512;
        if (input.length === 0 || this.worker === undefined) return true;
        if (this.sound.length !== input.length) { this.sound = input.map (() => new Float32Array (size)); this.filled = 0; }
        input.forEach ((x, c) => this.sound[c].set (x, this.filled));
        this.filled += input[0].length;
        if (this.filled >= size)
        {
            this.worker.postMessage (this.sound, this.sound.map (x => x.buffer));
            this.sound = [];
        }
        return true;
    }
});
