#include "Reverb.h"

namespace tw
{

namespace
{
    // Milliseconds. No two share a simple ratio, so the echoes never line up into a pitch
    constexpr double kLineMs[16] = { 31.3, 34.9, 38.7, 42.9, 47.3, 51.1, 55.7, 59.9, 64.3, 69.1, 74.3, 79.7, 85.1, 91.9, 98.3, 106.7 };
    constexpr double kSwingHz[4] = { 0.41, 0.53, 0.67, 0.83 };
    constexpr double kDiffuserMs[2][4] = { { 4.77, 3.59, 12.73, 9.31 }, { 5.03, 3.41, 11.93, 9.89 } };
}

void Reverb::prepare (double sampleRate)
{
    rate = sampleRate;
    const auto samples = [sampleRate] (double ms) { return std::max (1, (int) std::lround (ms * 0.001 * sampleRate)); };

    preTime = samples (14.0);
    preL.prepare (preTime);
    preR.prepare (preTime);
    depth = (float) (0.00022 * sampleRate);

    for (int k = 0; k < kLines; ++k)
    {
        length[k] = samples (kLineMs[k]) | 1;
        line[k].prepare (length[k] + (int) (2.0f * depth) + 4);
    }

    for (int c = 0; c < 2; ++c)
    {
        for (int k = 0; k < kDiffusers; ++k)
        {
            diffuserTime[c][k] = samples (kDiffuserMs[c][k]);
            diffuser[c][k].prepare (diffuserTime[c][k]);
        }
        lowCut[c].highPass (sampleRate, 170.0, 0.7071);
        highCut[c].lowPass (sampleRate, 9500.0, 0.7071);
    }
    for (int k = 0; k < kSwings; ++k) swingStep[k] = (float) (2.0 * kPi * kSwingHz[k] / sampleRate);
    reset();
}

void Reverb::reset()
{
    preL.clear();
    preR.clear();
    for (int k = 0; k < kLines; ++k) { line[k].clear(); tone[k] = 0.0f; }
    for (int c = 0; c < 2; ++c)
    {
        for (int k = 0; k < kDiffusers; ++k) diffuser[c][k].clear();
        lowCut[c].reset();
        highCut[c].reset();
    }
    for (auto& s : swing) s = 0.0f;
    decay = knob = -1.0f;
    tick = 0;
    idle = true;
}

/** Sets how long the room rings; the treble dies away about twice as fast as the rest. */
void Reverb::setDecay (float seconds) noexcept
{
    decay = seconds;
    for (int k = 0; k < kLines; ++k)
    {
        const float trip = (float) (length[k] / rate);
        const float low = std::pow (10.0f, -3.0f * trip / seconds);
        const float high = std::pow (10.0f, -3.0f * trip / (0.45f * seconds));
        // One-pole low-pass with unity gain at the bottom and `high / low` at the top
        const float ratio = high / low;
        damp[k] = (1.0f - ratio) / (1.0f + ratio);
        feedback[k] = low;
    }
}

float Reverb::diffuse (int c, float x) noexcept
{
    for (int k = 0; k < kDiffusers; ++k)
    {
        const float d = diffuser[c][k].at (diffuserTime[c][k]);
        const float v = x - 0.62f * d;
        diffuser[c][k].push (v);
        x = d + 0.62f * v;
    }
    return x;
}

void Reverb::process (float& l, float& r, float amount) noexcept
{
    if (amount <= 0.0f)
    {
        // Turned off: forget the room, so that turning it up again starts from silence
        if (! idle) reset();
        return;
    }
    idle = false;

    if (amount != knob)
    {
        knob = amount;
        wet = 0.41f * std::pow (amount, 0.6f);
        dry = 1.0f - 0.37f * smoothstep (0.5f, 1.0f, amount);
    }

    if (--tick < 0)
    {
        tick = 63;
        const float seconds = 0.7f * std::pow (8.0f, amount);         // 0.7 s to 5.6 s
        if (std::abs (seconds - decay) > 0.001f * seconds) setDecay (seconds);
    }

    preL.push (highCut[0].process (lowCut[0].process (l)));
    preR.push (highCut[1].process (lowCut[1].process (r)));
    const float a = diffuse (0, preL.at (preTime)), b = diffuse (1, preR.at (preTime));

    float wobble[kSwings];
    for (int k = 0; k < kSwings; ++k)
    {
        swing[k] += swingStep[k];
        if (swing[k] > (float) (2.0 * kPi)) swing[k] -= (float) (2.0 * kPi);
        wobble[k] = depth * (1.0f + std::sin (swing[k]));
    }

    // Every line drifts slightly, which keeps the tail from ringing like metal
    float v[kLines], wetL = 0.0f, wetR = 0.0f;
    for (int k = 0; k < kLines; ++k)
    {
        const float d = line[k].at ((float) length[k] + wobble[k & (kSwings - 1)]);
        tone[k] = d * (1.0f - damp[k]) + tone[k] * damp[k];
        v[k] = feedback[k] * tone[k];
    }
    for (int k = 0; k < kLines; k += 4)
    {
        wetL += v[k] - v[k + 2];
        wetR += v[k + 1] - v[k + 3];
    }

    // Hadamard matrix: every line feeds every other, and no energy is gained or lost
    for (int span = 1; span < kLines; span <<= 1)
        for (int i = 0; i < kLines; i += span * 2)
            for (int k = i; k < i + span; ++k)
            {
                const float p = v[k], q = v[k + span];
                v[k] = p + q;
                v[k + span] = p - q;
            }
    for (int k = 0; k < kLines; ++k)
        line[k].push (v[k] * 0.25f + ((k & 1) ? b : a) * 0.5f);

    l = dry * l + wet * wetL;
    r = dry * r + wet * wetR;
}

} // namespace tw
