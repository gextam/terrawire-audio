// Reads a signal between its samples, which is what changing its speed or sample rate comes down to.
#pragma once

#include <cmath>
#include <vector>

class Sinc
{
public:
    static constexpr int half = 32;                              // samples used on either side

    /** `cutoff` is the highest frequency let through, as a fraction of half the signal's sample rate. */
    void design (double cutoff)
    {
        const auto bessel = [] (double x)
        {
            double sum = 1.0, term = 1.0;
            for (int k = 1; k < 40; ++k) { term *= 0.25 * x * x / (k * k); sum += term; }
            return sum;
        };
        constexpr double pi = 3.14159265358979323846, beta = 8.0;

        table.resize ((size_t) ((places + 1) * taps));
        for (int p = 0; p <= places; ++p)
        {
            auto* row = &table[(size_t) (p * taps)];
            double sum = 0.0;
            for (int k = 0; k < taps; ++k)
            {
                const double x = (double) (k + 1 - half) - (double) p / places, edge = x / half;
                const double window = std::abs (edge) >= 1.0 ? 0.0 : bessel (beta * std::sqrt (1.0 - edge * edge)) / bessel (beta);
                const double wave = std::abs (x) < 1.0e-9 ? cutoff : std::sin (pi * cutoff * x) / (pi * x);
                row[k] = (float) (wave * window);
                sum += wave * window;
            }
            for (int k = 0; k < taps; ++k) row[k] = (float) (row[k] / sum);
        }
    }

    /** The value `fraction` (0 to 1) of the way from x[0] to x[1]. Reads x[1 - half] to x[half]. */
    float at (const float* x, float fraction) const noexcept
    {
        const float place = fraction * (float) places;
        const int p = place >= (float) places ? places - 1 : (int) place;
        const float between = place - (float) p;
        const float* a = &table[(size_t) (p * taps)];
        const float* b = a + taps;
        x += 1 - half;

        float sum = 0.0f;
        for (int k = 0; k < taps; ++k) sum += x[k] * (a[k] + between * (b[k] - a[k]));
        return sum;
    }

private:
    static constexpr int taps = 2 * half, places = 256;
    std::vector<float> table;
};
