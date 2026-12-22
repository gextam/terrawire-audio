// A room that grows with the knob: sixteen delays feeding each other through a mixing matrix, each losing a little level
// and a little treble on every trip, behind a chain of diffusers that turns single echoes into a wash.
#pragma once

#include "Dsp.h"

namespace tw
{

class Reverb
{
public:
    void prepare (double sampleRate);
    void reset();

    /** amount 0..1. At 0 the signal is not touched. */
    void process (float& l, float& r, float amount) noexcept;

    static double tailSeconds()                      { return 6.0; }

private:
    static constexpr int kLines = 16, kDiffusers = 4, kSwings = 4;

    struct Delay
    {
        void prepare (int maximum)                   { data.assign ((size_t) nextPowerOfTwo (maximum + 4), 0.0f); mask = (int) data.size() - 1; pos = 0; }
        void clear() noexcept                        { std::fill (data.begin(), data.end(), 0.0f); }
        void push (float x) noexcept                 { data[(size_t) pos] = x; pos = (pos + 1) & mask; }
        float at (int d) const noexcept              { return data[(size_t) ((pos - d) & mask)]; }
        float at (float d) const noexcept            { const int i = (int) d; const float f = d - (float) i; return at (i) + f * (at (i + 1) - at (i)); }
        std::vector<float> data;
        int mask = 0, pos = 0;
    };

    float diffuse (int channel, float x) noexcept;
    void setDecay (float seconds) noexcept;

    double rate = 44100.0;
    Delay preL, preR, line[kLines], diffuser[2][kDiffusers];
    int preTime = 0, length[kLines] {}, diffuserTime[2][kDiffusers] {};
    float feedback[kLines] {}, damp[kLines] {}, tone[kLines] {};
    Biquad lowCut[2], highCut[2];
    float swing[kSwings] {}, swingStep[kSwings] {};
    float depth = 0.0f, decay = -1.0f;
    float knob = -1.0f, wet = 0.0f, dry = 1.0f;                 // worked out from the amount
    int tick = 0;
    bool idle = true;
};

} // namespace tw
