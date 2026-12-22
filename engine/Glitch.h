// Breaks the finished sound up in time with the song: stutters, reversals, tape stops, octave jumps, chopping and
// bit-crushing, on a grid of sixteenth notes.
//
// Which step gets which accident is worked out from its place in the song, so a passage glitches the same way every time
// it is played. With the song stopped, the grid runs on by itself at the song's tempo.
#pragma once

#include "Dsp.h"

namespace tw
{

class Glitch
{
public:
    void prepare (double sampleRate);
    void reset();

    /** Call at the start of every block. `beat` is the song position in quarter notes. */
    void setClock (double bpm, double beat, bool playing) noexcept;

    /** amount 0..1. At 0 the signal is not touched. */
    void process (float& l, float& r, float amount) noexcept;

private:
    enum class Kind { none, stutter, chop, reverse, tapeStop, crush, octaveUp, octaveDown };
    struct Step { Kind kind = Kind::none; int offset = 0, length = 1; uint64_t seed = 0; };

    Step lookUp (int64_t step, float amount) const noexcept;
    void begin (const Step&, float amount) noexcept;
    void stop() noexcept                             { kind = Kind::none; }
    void render (float liveL, float liveR, float& l, float& r) noexcept;
    float readAt (const History& h, double t) const noexcept;

    double rate = 44100.0, beatsPerSample = 120.0 / 60.0 / 44100.0, position = 0.0;
    int64_t lastStep = -1;
    History left, right;
    int64_t count = 0;

    Kind kind = Kind::none;
    int64_t start = 0, age = 0, span = 0;            // where the accident began, how far into it we are, how long it lasts
    double loop = 0.0, head = 0.0, speed = 1.0, bend = 1.0;
    int hold = 1, holdCount = 0;
    float crushL = 0.0f, crushR = 0.0f, levels = 16.0f, gate = 1.0f;

    // Whenever the sound jumps, it slides from the last sample played to the new sound in about a millisecond, so that
    // the join is heard as an edit and not as a click
    float outL = 0.0f, outR = 0.0f, fromL = 0.0f, fromR = 0.0f, slide = 0.0f, slideStep = 0.0f;
    bool jumped = false;
};

} // namespace tw
