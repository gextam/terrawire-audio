// The sound of the browser version: what app/Studio.cpp does with every portion of the microphone's sound, for
// web/worker.js to call.
//
//   microphone -> noise filter -> level -> effects -> recording and loudspeaker
#include "Level.h"
#include "NoiseFilter.h"
#include "Room.h"
#include "Sinc.h"
#include "Spectrum.h"
#include "VoiceEngine.h"

#include <emscripten/emscripten.h>

#define FOR_JAVASCRIPT extern "C" EMSCRIPTEN_KEEPALIVE

namespace
{

constexpr int largest = 2048, room = 8 * largest, sides = 8;    // samples at a time: of the microphone, and after changing the rate; channels
constexpr int fade = 256;                                       // samples at both ends of a take

/** Leaves sound below 0.9 exactly as it is and bends what is louder, so that it never reaches 1 and cracks. */
float soften (float x) noexcept
{
    const float over = std::abs (x) - 0.9f;
    return over > 0.0f ? std::copysign (0.9f + 0.0999f * over / (0.0999f + over), x) : x;
}

float limit (float low, float high, float x) noexcept   { return std::min (high, std::max (low, x)); }

/** The latest sound, for an analyzer. */
struct Memory
{
    void prepare (double rate)
    {
        spectrum.prepare (rate);
        sound.assign ((size_t) spectrum.samples(), 0.0f);
        view = sound;
        at = 0;
    }

    void add (const float* left, const float* right, int n) noexcept
    {
        for (int i = 0; i < n; ++i, at = at + 1 < sound.size() ? at + 1 : 0) sound[at] = 0.5f * (left[i] + right[i]);
    }

    void measure() noexcept
    {
        std::copy (sound.begin() + (std::ptrdiff_t) at, sound.end(), view.begin());
        std::copy (sound.begin(), sound.begin() + (std::ptrdiff_t) at, view.end() - (std::ptrdiff_t) at);
        spectrum.measure (view.data(), levels);
    }

    tw::Spectrum spectrum;
    std::vector<float> sound, view;
    size_t at = 0;
    float levels[tw::Spectrum::bands] {};
};

struct Studio
{
    Studio()
    {
        for (auto& s : in) s.resize (largest);
        for (auto* s : { &raw, &left, &right, &toLeft, &toRight }) s->resize (room);
        wav.resize (6 * room);
        noise.setActive (true);
        prepare (48000.0, 480);
    }

    void prepare (double sampleRate, int block)
    {
        // Headsets without a cable may send as little as 8000 samples a second. The effects and the filter want more.
        micRate = sampleRate;
        rate = sampleRate < 40000.0 ? 48000.0 : sampleRate;
        step = micRate / rate;
        if (step != 1.0) sinc.design (0.95);
        before.assign ((size_t) (2 * Sinc::half + largest), 0.0f);
        place = 0.0;

        engine.prepare (rate);
        noise.prepare (rate, step == 1.0 ? block : 1);
        level.prepare (rate, level.worthRemembering());
        guardBlock = rate > 140000.0 ? 1024 : rate > 70000.0 ? 512 : 256;
        guard.prepare (rate, guardBlock);
        ear.clear();
        ear.reserve ((size_t) guardBlock);
        memories[0].prepare (rate);
        memories[1].prepare (rate);

        std::fill (std::begin (levels), std::end (levels), 0.0f);
        listeningTo = previous = 0;
        swing = 1.0f;
        hearingNow = 0.0f;
        turned = 1.0f;
        silence = 0.0;
        recording = false;
        gain = 0.0f;
        count = bytes = 0;
    }

    void run (int channels, int n) noexcept
    {
        const float* mic = pick (std::min (channels, (int) sides), n);
        tooLoud = 0;
        for (int i = 0; i < n; ++i) tooLoud += std::abs (mic[i]) > 0.998f ? 1 : 0;

        if (step == 1.0) { std::copy (mic, mic + n, left.begin()); count = n; }
        else count = change (mic, n);

        watch (left.data(), count);
        noise.process (left.data(), count);
        level.process (left.data(), count, hearing && guard.isSuspicious() ? 0.0f : noise.voice());

        // Numbers that die away to almost nothing make processors crawl, and a browser cannot round them to zero. So there is
        // always a trace of noise, 180 dB down: a WAV file ends at 144.
        for (int i = 0; i < count; ++i)
        {
            dice = dice * 1664525u + 1013904223u;
            left[(size_t) i] += 1.0e-9f * (float) (int32_t) dice / 2147483648.0f;
        }
        std::copy (left.begin(), left.begin() + count, right.begin());

        memories[0].add (left.data(), right.data(), count);
        engine.process (left.data(), right.data(), count, settings);
        memories[1].add (left.data(), right.data(), count);
        for (int i = 0; i < count; ++i)
        {
            left[(size_t) i] = soften (left[(size_t) i]);
            right[(size_t) i] = soften (right[(size_t) i]);
        }
        write();

        float loud = 0.0f;
        for (int i = 0; i < count; ++i) loud += left[(size_t) i] * left[(size_t) i];
        if (hearing && count > 0) guard.weigh (loud / (float) count, count / rate, level.isFull());

        // What goes to the loudspeaker: turned down by the guard should it start to whistle
        const float goal = hearing ? 1.0f : 0.0f, pace = 1.0f / (0.01f * (float) rate), down = std::pow (10.0f, 0.05f * guard.turn()), ease = 1.0f / (0.004f * (float) rate);
        for (int i = 0; i < count; ++i)
        {
            hearingNow += limit (-pace, pace, goal - hearingNow);
            turned += ease * (down - turned);
            toLeft[(size_t) i] = hearingNow * turned * left[(size_t) i];
            toRight[(size_t) i] = hearingNow * turned * right[(size_t) i];
        }
    }

    //---- The microphone ----------------------------------------------------------------------------------------------
    /** A microphone may be on either side of a stereo input: listens to the side that has something to say. */
    const float* pick (int channels, int n) noexcept
    {
        const float keep = std::exp (-(float) n / (0.2f * (float) micRate));
        if (listeningTo >= channels) { listeningTo = 0; swing = 1.0f; }
        int best = listeningTo;
        bool alive = false;
        for (int c = 0; c < channels; ++c)
        {
            float energy = 0.0f;
            for (int i = 0; i < n; ++i) energy += in[c][(size_t) i] * in[c][(size_t) i];
            alive = alive || energy > 0.0f;
            levels[c] = keep * levels[c] + (1.0f - keep) * energy / (float) n;
            if (levels[c] > levels[best]) best = c;
        }
        silence = alive ? 0.0 : silence + n / micRate;
        if (swing >= 1.0f && best != listeningTo && levels[best] > 1.0e-6f && levels[best] > 16.0f * levels[listeningTo])
        {
            previous = listeningTo;
            listeningTo = best;
            swing = 0.0f;
        }
        for (int i = 0; i < n; ++i)
        {
            if (swing < 1.0f) swing = std::min (1.0f, swing + 1.0f / 480.0f);
            const float a = in[previous][(size_t) i], b = in[listeningTo][(size_t) i];
            raw[(size_t) i] = swing < 1.0f ? a + swing * (b - a) : b;
        }
        return raw.data();
    }

    /** From the microphone's sample rate to that of the effects, into `left`. Returns how many samples that makes. */
    int change (const float* mic, int n) noexcept
    {
        constexpr int reach = 2 * Sinc::half;
        std::copy (mic, mic + n, before.begin() + reach);
        int made = 0;
        for (; place < n && made < room; place += step, ++made)
        {
            const int whole = (int) place;
            left[(size_t) made] = sinc.at (before.data() + Sinc::half - 1 + whole, (float) (place - whole));
        }
        place -= n;
        std::copy (before.begin() + n, before.begin() + n + reach, before.begin());
        return made;
    }

    void watch (const float* x, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            ear.push_back (x[i]);
            if ((int) ear.size() < guardBlock) continue;
            if (hearing) guard.listen (ear.data(), false, tw::dbToGain (level.gain()));
            ear.clear();
        }
    }

    //---- The recording -----------------------------------------------------------------------------------------------
    /** 24 bits a sample, left and right by turns, as in a WAV file. Fades in and out. */
    void write() noexcept
    {
        bytes = 0;
        for (int i = 0; i < count && (recording || gain > 0.0f); ++i)
        {
            gain = limit (0.0f, 1.0f, gain + (recording ? 1.0f : -1.0f) / (float) fade);
            for (const float x : { gain * left[(size_t) i], gain * right[(size_t) i] })
            {
                const auto v = (uint32_t) (int32_t) std::lrint (8388607.0f * limit (-1.0f, 1.0f, x));
                wav[(size_t) bytes++] = (uint8_t) v;
                wav[(size_t) bytes++] = (uint8_t) (v >> 8);
                wav[(size_t) bytes++] = (uint8_t) (v >> 16);
            }
        }
    }

    std::vector<float> in[sides], raw, left, right, toLeft, toRight;
    std::vector<uint8_t> wav;
    int count = 0, bytes = 0;                           // in the latest portion
    double micRate = 0.0, rate = 0.0;

    float levels[sides] {};                             // loudness of each channel, to find the one with the microphone
    int listeningTo = 0, previous = 0, tooLoud = 0;
    float swing = 1.0f;                                 // from the previous channel to this one
    double silence = 0.0;                               // seconds since the microphone last gave anything but zeros

    Sinc sinc;
    std::vector<float> before;
    double step = 1.0, place = 0.0;

    NoiseFilter noise;
    Level level;
    tw::VoiceEngine engine;
    tw::Settings settings;
    uint32_t dice = 1;
    Memory memories[2];                                 // before the effects, after them

    bool recording = false, hearing = false;
    float gain = 0.0f, hearingNow = 0.0f, turned = 1.0f;
    room::Guard guard;
    int guardBlock = 256;
    std::vector<float> ear;
};

Studio studio;

} // namespace

//======================================================================================================================
FOR_JAVASCRIPT void prepare (double sampleRate, int block)          { studio.prepare (sampleRate, block); }
FOR_JAVASCRIPT double rate()                                        { return studio.rate; }
FOR_JAVASCRIPT int most()                                           { return largest; }

/** For every new microphone, after prepare(): how much louder it had to be made the last time, in dB, or less than 0 if nobody
    knows. And what that should be the next time. */
FOR_JAVASCRIPT void startWith (float dB)                            { studio.level.prepare (studio.rate, dB); }
FOR_JAVASCRIPT float worthRemembering()                             { return studio.level.worthRemembering(); }

/** Put the microphone's sound here, channel by channel, and call run(). */
FOR_JAVASCRIPT float* input (int channel)                           { return studio.in[channel].data(); }
FOR_JAVASCRIPT int run (int channels, int samples)                  { studio.run (channels, samples); return studio.count; }

FOR_JAVASCRIPT void setKnob (int which, float value)
{
    auto& s = studio.settings;
    float* const knobs[] { &s.autotune, &s.voice, &s.robot, &s.reverb, &s.glitch };
    if (which >= 0 && which < 5) *knobs[which] = value;
}
FOR_JAVASCRIPT void setNotes (int key, int scale)                   { studio.settings.key = key; studio.settings.scale = scale; }
FOR_JAVASCRIPT void setNoiseFilter (int on)                         { studio.noise.setActive (on != 0); }
FOR_JAVASCRIPT void setHearing (int on)                             { if (! studio.hearing && on) studio.guard.reset(); studio.hearing = on != 0; }
FOR_JAVASCRIPT void setRecording (int on)                           { studio.recording = on != 0; }

/** What the latest run() has made: the finished voice, the same for the loudspeaker, and for the file. */
FOR_JAVASCRIPT float* voice (int side)                              { return (side == 0 ? studio.left : studio.right).data(); }
FOR_JAVASCRIPT float* heard (int side)                              { return (side == 0 ? studio.toLeft : studio.toRight).data(); }
FOR_JAVASCRIPT uint8_t* wav()                                       { return studio.wav.data(); }
FOR_JAVASCRIPT int wavBytes()                                       { return studio.bytes; }

/** For the front: 15 levels in dB, and what the user should know about the microphone. */
FOR_JAVASCRIPT float* spectrum (int which)                          { studio.memories[which].measure(); return studio.memories[which].levels; }
FOR_JAVASCRIPT int tooLoud()                                        { return studio.tooLoud > 3 ? 1 : 0; }
FOR_JAVASCRIPT double silence()                                     { return studio.silence; }
FOR_JAVASCRIPT float turnedDown()                                   { return studio.guard.turn(); }
FOR_JAVASCRIPT int delay()                                          { return studio.engine.latency() + (studio.noise.isActive() ? studio.noise.delay() : 0); }
