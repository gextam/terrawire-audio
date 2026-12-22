// Turns a voice into a machine.
//
// A channel vocoder: the voice is split into narrow bands, and the loudness of each band is imposed on the same band of
// a buzzing pulse train. The words survive, the vocal cords are replaced by an oscillator. Towards the top of the range
// the band levels are also frozen for a moment at a time, like early speech chips, and the result rings in a metal tube.
#pragma once

#include "Dsp.h"

namespace tw
{

class Robot
{
public:
    void prepare (double sampleRate);
    void reset();

    /** amount 0..1; pulse and voicing come from the pitch shifter, so the machine and the voice share one pitch. */
    void process (float& l, float& r, float amount, float pulse, float voicing) noexcept;

private:
    static constexpr int kBands = 28;

    /** Two identical band-pass filters in series for every band, laid out so that the bands run in parallel. */
    struct Bank
    {
        void process (float x, float* y) noexcept;
        void reset() noexcept;
        float b0[kBands] {}, a1[kBands] {}, a2[kBands] {};
        float s1[kBands] {}, s2[kBands] {}, t1[kBands] {}, t2[kBands] {};
    };

    double rate = 44100.0;
    Bank voiceBank, buzzBank;
    float voicePower[kBands] {}, buzzPower[kBands] {};
    float target[kBands] {}, held[kBands] {}, gain[kBands] {}, sign[kBands] {};
    float followVoice = 0.0f, followBuzz = 0.0f, glide = 0.0f;
    int tick = 0, holdCount = 0, holdLength = 900;
    float lastHiss = 0.0f;
    static constexpr int kSpread = 6;
    float spread[kSpread] {}, spreadBy = 0.0f;

    float knob = -1.0f, freeze = 0.0f, metal = 0.0f, dryGain = 1.0f, wetGain = 0.0f;    // worked out from the amount

    std::vector<float> tubeA, tubeB;
    int posA = 0, posB = 0;
    float tubeTone = 0.0f;

    float inPower = 0.0f, outPower = 0.0f, level = 1.0f, powerCoef = 0.0f, levelCoef = 0.0f;
    float voicePeak = 0.0f, peakFall = 0.0f;
    Random noise { 0x7e44a };
};

} // namespace tw
