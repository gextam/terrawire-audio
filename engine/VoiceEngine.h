// The whole plugin without its window: microphone in, finished voice out.
//
//   input -> autotune -> voice changer -> robot -> reverb -> glitch -> output
//
// The first two are one operation (a voice is retuned and moved in a single step, which costs half the delay and half
// the wear of doing it twice); the order is the order of the knobs.
#pragma once

#include "Dsp.h"
#include "Glitch.h"
#include "PitchShifter.h"
#include "PitchTracker.h"
#include "Reverb.h"
#include "Robot.h"
#include "Scale.h"

namespace tw
{

/** The settings, in the units shown on the front, and where the song is. */
struct Settings
{
    float autotune = 0.0f;         // 0 .. 100
    float voice = 0.0f;            // -10 (deep, male) .. 0 (unchanged) .. +10 (high, female)
    float robot = 0.0f;            // 0 .. 100
    float reverb = 0.0f;           // 0 .. 100
    float glitch = 0.0f;           // 0 .. 100
    int key = 0, scale = 0;        // the notes autotune and the robot may use: see kKeyNames and kScaleNames

    double bpm = 120.0;
    double beat = 0.0;             // song position in quarter notes at the start of the block
    bool playing = false;
};

class VoiceEngine
{
public:
    void prepare (double sampleRate);
    void reset();

    /** Fixed delay from input to output, in samples. */
    int latency() const noexcept                     { return shifter.latency(); }

    /** Processes in place. Left and right may be the same buffer. */
    void process (float* left, float* right, int numSamples, const Settings&) noexcept;

    // For tests and tuning
    const PitchTracker::Reading& pitch() const noexcept { return tracker.reading(); }
    float outputNote() const noexcept                { return sungOut; }

private:
    static constexpr int kStep = 16;                 // samples between updates of the knob positions

    /** Straight line between two updates. */
    struct Ramp
    {
        float value = 0.0f, inc = 0.0f, goal = 0.0f;
        void snap (float v) noexcept                 { value = goal = v; inc = 0.0f; }
        void aim (float v) noexcept                  { value = goal; goal = v; inc = (v - value) * (1.0f / kStep); }
        float next() noexcept                        { return value += inc; }
        bool off() const noexcept                    { return value == 0.0f && goal == 0.0f; }
    };

    void updateKnobs (const Settings&) noexcept;
    void steer() noexcept;
    float robotNote (float pitch) noexcept;

    double rate = 44100.0;
    PitchTracker tracker;
    PitchShifter shifter;
    Robot robot;
    Reverb reverb;
    Glitch glitch;

    Glide autotuneGlide, voiceGlide, robotGlide, reverbGlide, glitchGlide, engage;
    float tune = 0.0f, shift = 0.0f;                 // autotune 0..1, voice -1..1
    Ramp machine, room, broken, wet;
    int phase = 0;
    bool first = true;

    // Autotune
    NoteGrid grid;
    float correction = 0.0f, sungOut = 0.0f;
    int noteNow = -1000, quiet = 0;

    // The robot's note: a monotone while someone is speaking, the melody while someone is singing
    static constexpr int kTrail = 128;
    float past (int readingsAgo) const noexcept      { return trail[(trailLength - 1 - readingsAgo) & (kTrail - 1)]; }
    float trail[kTrail] {};                          // the pitch of the last third of a second
    int heard = 0, trailLength = 0;                  // readings since the phrase began, since the voice last paused
    float machineNote = 0.0f, settled = 0.0f, usual = 0.0f, evenness = 1.0f;
    bool singing = true;

    Biquad body[2], air[2];
    float bodyShift = 0.0f, trim = 1.0f;
};

} // namespace tw
