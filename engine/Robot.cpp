#include "Robot.h"

namespace tw
{

void Robot::Bank::reset() noexcept
{
    for (int b = 0; b < kBands; ++b) s1[b] = s2[b] = t1[b] = t2[b] = 0.0f;
}

void Robot::Bank::process (float x, float* y) noexcept
{
    for (int b = 0; b < kBands; ++b)
    {
        const float p = b0[b] * x;
        const float v = p + s1[b];
        s1[b] = s2[b] - a1[b] * v;
        s2[b] = -p - a2[b] * v;

        const float q = b0[b] * v;
        const float w = q + t1[b];
        t1[b] = t2[b] - a1[b] * w;
        t2[b] = -q - a2[b] * w;
        y[b] = w;
    }
}

void Robot::prepare (double sampleRate)
{
    rate = sampleRate;

    // Bands spaced evenly by ear from 90 Hz to 11 kHz
    const double lowest = 90.0, highest = std::min (11000.0, 0.42 * sampleRate);
    const double step = std::pow (highest / lowest, 1.0 / (kBands - 1));
    const double q = 0.72 * std::sqrt (step) / (step - 1.0);

    for (int b = 0; b < kBands; ++b)
    {
        const double hz = lowest * std::pow (step, b);
        Biquad f;
        f.bandPass (sampleRate, hz, q);
        for (auto* bank : { &voiceBank, &buzzBank })
        {
            bank->b0[b] = f.b0;
            bank->a1[b] = f.a1;
            bank->a2[b] = f.a2;
        }
        sign[b] = (b & 1) ? -1.0f : 1.0f;                       // neighbouring bands meet in phase this way
    }

    followVoice = (float) (1.0 - std::exp (-1.0 / (0.007 * sampleRate)));
    followBuzz  = (float) (1.0 - std::exp (-1.0 / (0.012 * sampleRate)));
    glide       = (float) (1.0 - std::exp (-1.0 / (0.003 * sampleRate)));
    powerCoef   = (float) (1.0 - std::exp (-1.0 / (0.150 * sampleRate)));
    levelCoef   = (float) (1.0 - std::exp (-1.0 / (0.050 * sampleRate)));

    peakFall    = (float) std::exp (-1.0 / (0.120 * sampleRate));

    // All-pass filters that turn over around 900 Hz: they smear each click over a couple of milliseconds, which lowers
    // the peaks a great deal and leaves the spectrum alone
    const double w = std::tan (kPi * 900.0 / sampleRate);
    spreadBy = (float) ((w - 1.0) / (w + 1.0));
    holdLength  = (int) (0.024 * sampleRate);

    tubeA.assign ((size_t) (0.0037 * sampleRate), 0.0f);
    tubeB.assign ((size_t) (0.0053 * sampleRate), 0.0f);
    reset();
}

void Robot::reset()
{
    voiceBank.reset();
    buzzBank.reset();
    for (int b = 0; b < kBands; ++b) voicePower[b] = buzzPower[b] = target[b] = held[b] = gain[b] = 0.0f;
    std::fill (tubeA.begin(), tubeA.end(), 0.0f);
    std::fill (tubeB.begin(), tubeB.end(), 0.0f);
    posA = posB = tick = holdCount = 0;
    for (auto& z : spread) z = 0.0f;
    tubeTone = lastHiss = 0.0f;
    knob = -1.0f;
    inPower = outPower = 0.0f;
    level = 1.0f;
    voicePeak = 0.0f;
}

void Robot::process (float& l, float& r, float amount, float pulse, float voicing) noexcept
{
    if (amount != knob)
    {
        knob = amount;
        freeze = smoothstep (0.45f, 1.0f, amount);
        metal = 0.55f * smoothstep (0.35f, 1.0f, amount);
        const float turn = smoothstep (0.0f, 0.85f, amount) * (float) (0.5 * kPi);
        dryGain = std::cos (turn);
        wetGain = std::sin (turn);
    }

    const float voice = 0.5f * (l + r);
    const float hiss = noise.bipolar() * 1.7320508f;            // unit power, like the pulse train
    const float breath = 0.2f * (hiss - lastHiss);              // a little air at the top of the vowels
    lastHiss = hiss;

    for (auto& z : spread)
    {
        const float y = spreadBy * pulse + z;
        z = pulse - spreadBy * y;
        pulse = y;
    }

    float v[kBands], c[kBands];
    voiceBank.process (voice, v);
    buzzBank.process ((pulse + breath) * voicing + hiss * (1.0f - voicing), c);

    float y = 0.0f;
    for (int b = 0; b < kBands; ++b)
    {
        voicePower[b] += followVoice * (v[b] * v[b] - voicePower[b]);
        buzzPower[b]  += followBuzz * (c[b] * c[b] - buzzPower[b]);
        gain[b]       += glide * (target[b] - gain[b]);
        y += sign[b] * gain[b] * c[b];
    }

    if (++tick >= 16)
    {
        tick = 0;
        holdCount -= 16;
        const bool sample = holdCount <= 0;
        if (sample) holdCount = holdLength;

        for (int b = 0; b < kBands; ++b)
        {
            const float g = std::min (std::sqrt (voicePower[b] / (buzzPower[b] + 1.0e-7f)), 12.0f);
            if (sample) held[b] = g;
            target[b] = mix (g, held[b], freeze);
        }
    }

    // Metal tube: two short echoes that feed back and lose their top end
    const float ring = 0.5f * (tubeA[(size_t) posA] + tubeB[(size_t) posB]);
    tubeTone += 0.55f * (ring - tubeTone);
    tubeA[(size_t) posA] = y + 0.62f * tubeTone;
    tubeB[(size_t) posB] = y - 0.58f * tubeTone;
    posA = posA + 1 == (int) tubeA.size() ? 0 : posA + 1;
    posB = posB + 1 == (int) tubeB.size() ? 0 : posB + 1;
    y += metal * ring;

    // Keep the machine as loud as the voice it replaces
    inPower  += powerCoef * (voice * voice - inPower);
    outPower += powerCoef * (y * y - outPower);
    const float want = limit (std::sqrt ((inPower + 1.0e-9f) / (outPower + 1.0e-9f)), 0.4f, 1.6f);
    level += levelCoef * (want - level);
    y *= level;

    // ... and no spikier: peaks are rounded off just above those of the voice
    voicePeak = std::max (std::abs (voice), voicePeak * peakFall);
    const float ceiling = 1.1f * voicePeak + 1.0e-6f;
    const float over = y / ceiling, over2 = over * over;
    y /= std::sqrt (std::sqrt (1.0f + over2 * over2));

    l = dryGain * l + wetGain * y;
    r = dryGain * r + wetGain * y;
}

} // namespace tw
