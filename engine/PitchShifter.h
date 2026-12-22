// Moves the pitch and the resonances of a voice independently, with a short fixed delay.
//
// The voice is cut into grains, one per vibration of the vocal cords and centred on it (pitch-synchronous overlap-add).
// Playing the grains closer together raises the pitch, further apart lowers it. Playing each grain faster or slower moves
// the resonances of the throat and mouth, which is what makes a voice sound smaller or bigger.
#pragma once

#include "Dsp.h"

namespace tw
{

class PitchShifter
{
public:
    struct Control
    {
        bool voiced = false;
        double period = 0.0;       // of the voice, in samples
        double outPeriod = 0.0;    // wanted, in samples
        float formant = 1.0f;      // above 1 moves the resonances up
        float breath = 1.0f;       // the same for sounds without a pitch
        double idle = 220.0;       // grain spacing while there is no pitch
    };

    Control control;

    void prepare (double sampleRate);
    void reset();

    int latency() const noexcept                     { return delay; }

    /** Takes one sample per channel and replaces it with the output. */
    void process (float& l, float& r) noexcept;

    /** The untouched input, delayed by the same amount as the output. */
    float dryLeft() const noexcept                   { return left[played]; }
    float dryRight() const noexcept                  { return right[played]; }

    /** One band-limited click per output vibration, at unit power: raw material for the robot. */
    float pulse() const noexcept                     { return pulseNow; }
    /** How much of what is playing now is pitched, 0..1. */
    float voicing() const noexcept                   { return voicingNow; }

private:
    struct Grain
    {
        bool active = false, voiced = false;
        double out = 0.0, in = 0.0;                  // centre of the grain where it is played and where it is read
        float rate = 1.0f, rise = 0.0f, fall = 0.0f, gain = 1.0f;
        int64_t offset = 0;                          // while rate is 1: whole samples from playing to reading position,
        float w[Sinc::taps] {};                      // and the weights for the remaining fraction
    };

    double fadeIn() const noexcept;
    void startGrain (double now) noexcept;
    void placeMarks() noexcept;
    double alignTo (double mark, double guess, double period) const noexcept;
    double loudestNear (double from, double to) const noexcept;
    double nearestMark (double t) const noexcept;
    void addPulse (double at, double spacing) noexcept;

    static constexpr int kGrains = 16, kMarks = 32;

    double rate = 44100.0;
    int delay = 512, stride = 1;
    History left, right, guide;
    Biquad guideFilter;
    int64_t count = 0, played = 0;

    Grain grains[kGrains];
    int newest = -1;
    double centre = 0.0, lastCentre = 0.0;           // next and latest grain centres on the output
    bool lastVoiced = false;

    double marks[kMarks] {};                         // one per vibration, on the input
    int64_t numMarks = 0;

    std::vector<float> pulses;
    int pulseMask = 0;
    float pulseNow = 0.0f, voicingNow = 0.0f;
};

} // namespace tw
