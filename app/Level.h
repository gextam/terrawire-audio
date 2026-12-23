// Makes a quiet microphone as loud as speech and music usually are.
//
// Microphones deliver a voice at any level, often 20 or 30 dB too soft. Windows and the browsers make up for that, but only
// together with the rest of what they do to a phone call. So this finds out how loud the voice is, and turns it up as far as
// it takes: never down, never by a sound that is not a voice, and never in a pause. It goes by the last ten seconds of voice,
// so that a soft line in a song stays soft. A shout is held back while it lasts.
#pragma once

#include <atomic>
#include "Dsp.h"

class Level
{
public:
    Level()                                             { prepare (48000.0); }

    /** Call this while no sound is running.
        @param startWith  what was worth remembering of this microphone the last time; less than 0 if it is a new one */
    void prepare (double sampleRate, float startWith = -1.0f);

    /** Works in place and without delay.
        @param voice  how sure it is that somebody speaks or sings right now, 0 to 1 */
    void process (float* sound, int numSamples, float voice) noexcept;

    /** How much louder it makes the voice, in dB: 0 to 40. */
    float gain() const noexcept                         { return shown.load(); }

    /** Whether the sound has been about as loud as it lets it get for a third of a second. Hardly any voice stays there for so
        long, but a howl does. Never if it has little to do with how loud it is. */
    bool isFull() const noexcept                        { return louder > 1.4f && pressure > 0.7f; }

    /** What to start with the next time; less than 0 as long as it has not heard enough of the voice. */
    float worthRemembering() const noexcept             { return learnt.load(); }

    /** How much louder it will probably make the voice before long. */
    float likely() const noexcept                       { return learnt.load() < 0.0f ? std::max (gain(), 20.0f) : gain(); }

private:
    static constexpr int memory = 100, latest = 40;     // tenths of a second

    void judge (float loudness) noexcept;
    void go (float dB, float speed) noexcept;

    double rate = 48000.0;
    tw::Biquad shelf, cut;                              // how the ear weighs high and low notes
    float louder = 1.0f, goal = 1.0f, step = 1.0f;      // the gain: now, where it goes, and by which factor per sample
    bool moving = false;                                // only while there is a voice

    float power = 0.0f, spoken = 0.0f;                  // of the current tenth of a second
    int filled = 0, piece = 4800;
    float past[memory] {};                              // how loud the voice has been lately, in LUFS, the latest last
    int count = 0, unsure = 0;                          // how many of these there are; how many more until it knows the voice
    float usual = 0.0f, own = 0.0f;                     // how loud these are as a whole, and the loudest voice in the last minutes

    float mean = 0.0f, quick = 0.0f, slow = 0.0f, lasting = 0.0f, ease = 0.0f;     // loudness of the last moment, to hold back what lasts
    float peak = 0.0f, peakBefore = 0.0f, top = 0.0f, fall = 0.0f;      // to hold back single waves
    int ticks = 0, hold = 480;
    float pressure = 0.0f;                              // how loud it has come out lately: 1 is as loud as it lets it get
    std::atomic<float> shown { 0.0f }, learnt { -1.0f };
};
