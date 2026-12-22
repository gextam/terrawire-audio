// How loud a sound is from the lowest to the highest notes, for the analyzers on the front panel.
#pragma once

#include <algorithm>
#include <cmath>
#include <vector>
#include "Fourier.h"

namespace tw
{

class Spectrum
{
public:
    static constexpr int bands = 15;
    static constexpr double middles[bands] { 37, 57, 88, 134, 231, 400, 630, 1000, 1500, 2200, 3700, 6300, 10000, 16000, 20000 };      // Hz

    void prepare (double sampleRate)
    {
        // Low notes need a long look to be told apart; for the high ones a short one shows more of what is going on
        int size = 1024;
        while (size < 0.07 * sampleRate) size *= 2;
        slow = Look (size, sampleRate);
        quick = Look (size / 4, sampleRate);
    }

    /** How many samples measure() wants. */
    int samples() const noexcept                        { return slow.fourier.size(); }

    /** @param latest  the last samples(), the newest at the end
        @param levels  the bands in dB: 0 for a tone at full level. High notes get a lift, as they are softer in everything we hear. */
    void measure (const float* latest, float* levels) noexcept
    {
        slow.transform (latest);
        quick.transform (latest + samples() - quick.fourier.size());
        for (int b = 0; b < bands; ++b)
        {
            const double low = b > 0 ? std::sqrt (middles[b - 1] * middles[b]) : 30.0, high = b < bands - 1 ? std::sqrt (middles[b] * middles[b + 1]) : 21500.0;
            const float power = (middles[b] < 600.0 ? slow : quick).between (low, high);
            levels[b] = 10.0f * std::log10 (power + 1.0e-12f) + (float) (2.5 * std::max (0.0, std::log2 (middles[b] / 400.0)));
        }
    }

private:
    struct Look
    {
        Look() : Look (1024, 48000.0) {}
        Look (int size, double rate)
            : fourier (size), linesPerHz (size / rate), bell ((size_t) size), work ((size_t) size), re ((size_t) fourier.lines()), im (re), power (re)
        {
            for (int i = 0; i < size; ++i) bell[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * 3.14159265358979323846 * i / size));
        }

        void transform (const float* x) noexcept
        {
            for (size_t i = 0; i < work.size(); ++i) work[i] = bell[i] * x[i];
            fourier.forward (work.data(), re.data(), im.data());
            const float scale = 32.0f / (3.0f * (float) work.size() * (float) work.size());         // so that a tone at full level gives 1
            for (size_t k = 0; k < power.size(); ++k) power[k] = scale * (re[k] * re[k] + im[k] * im[k]);
        }

        /** The power between two frequencies. A line at the edge counts with the part of it that is inside. */
        float between (double low, double high) const noexcept
        {
            const double from = low * linesPerHz + 0.5, to = std::min (high * linesPerHz + 0.5, (double) power.size());
            float sum = 0.0f;
            for (int k = (int) from; k < (int) std::ceil (to); ++k)
                sum += power[(size_t) k] * (float) (std::min (to, k + 1.0) - std::max (from, (double) k));
            return sum;
        }

        Fourier fourier;
        double linesPerHz;
        std::vector<float> bell, work, re, im, power;
    };

    Look slow, quick;
};

} // namespace tw
