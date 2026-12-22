// Small building blocks shared by every stage of the engine. Plain C++17, no framework.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace tw
{

constexpr double kPi = 3.14159265358979323846;

template <typename T>
inline T limit (T v, T lo, T hi) noexcept          { return v < lo ? lo : (v > hi ? hi : v); }

inline float mix (float a, float b, float t) noexcept { return a + (b - a) * t; }

inline float smoothstep (float lo, float hi, float x) noexcept
{
    const float t = limit ((x - lo) / (hi - lo), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline float dbToGain (float db) noexcept   { return std::pow (10.0f, 0.05f * db); }
inline float midiToHz (float m) noexcept    { return 440.0f * std::exp2 ((m - 69.0f) / 12.0f); }
inline float hzToMidi (float hz) noexcept   { return 69.0f + 12.0f * std::log2 (hz / 440.0f); }

/** Works even when the compiler is told that infinities and NaNs do not happen. */
inline bool isBad (float x) noexcept
{
    uint32_t bits;
    std::memcpy (&bits, &x, sizeof (bits));
    return (bits & 0x7f800000u) == 0x7f800000u;
}

inline int nextPowerOfTwo (int n) noexcept
{
    int p = 1;
    while (p < n) p <<= 1;
    return p;
}

//======================================================================================================================
/** Exponential glide that lands exactly on its target, so that "off" really is off. */
class Glide
{
public:
    void prepare (double rate, double ms) noexcept   { coef = (float) std::exp (-1.0 / (rate * ms * 0.001)); }
    void snap (float v) noexcept                     { value = v; }
    float get() const noexcept                       { return value; }

    float next (float target) noexcept
    {
        value = target + coef * (value - target);
        if (std::abs (value - target) < 1.0e-5f) value = target;
        return value;
    }

private:
    float value = 0.0f, coef = 0.0f;
};

//======================================================================================================================
/** Second-order filter, transposed direct form II. */
class Biquad
{
public:
    void reset() noexcept                            { z1 = z2 = 0.0f; }

    float process (float x) noexcept
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }

    void lowPass (double sr, double hz, double q)    { design (sr, hz, q, 0.0, 0); }
    void highPass (double sr, double hz, double q)   { design (sr, hz, q, 0.0, 1); }
    void bandPass (double sr, double hz, double q)   { design (sr, hz, q, 0.0, 2); }
    void lowShelf (double sr, double hz, double db)  { design (sr, hz, 0.7071, db, 3); }
    void highShelf (double sr, double hz, double db) { design (sr, hz, 0.7071, db, 4); }

    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;

private:
    void design (double sr, double hz, double q, double db, int type)
    {
        const double w = 2.0 * kPi * std::min (hz, 0.47 * sr) / sr;
        const double c = std::cos (w), alpha = std::sin (w) / (2.0 * q);
        const double A = std::pow (10.0, db / 40.0), s = 2.0 * std::sqrt (A) * alpha;
        double n0 = 1.0, n1 = 0.0, n2 = 0.0, d0 = 1.0 + alpha, d1 = -2.0 * c, d2 = 1.0 - alpha;

        switch (type)
        {
            case 0:  n0 = n2 = 0.5 * (1.0 - c); n1 = 1.0 - c; break;
            case 1:  n0 = n2 = 0.5 * (1.0 + c); n1 = -(1.0 + c); break;
            case 2:  n0 = alpha; n1 = 0.0; n2 = -alpha; break;
            case 3:
                n0 = A * ((A + 1.0) - (A - 1.0) * c + s);  n1 = 2.0 * A * ((A - 1.0) - (A + 1.0) * c);
                n2 = A * ((A + 1.0) - (A - 1.0) * c - s);  d0 = (A + 1.0) + (A - 1.0) * c + s;
                d1 = -2.0 * ((A - 1.0) + (A + 1.0) * c);   d2 = (A + 1.0) + (A - 1.0) * c - s;
                break;
            default:
                n0 = A * ((A + 1.0) + (A - 1.0) * c + s);  n1 = -2.0 * A * ((A - 1.0) + (A + 1.0) * c);
                n2 = A * ((A + 1.0) + (A - 1.0) * c - s);  d0 = (A + 1.0) - (A - 1.0) * c + s;
                d1 = 2.0 * ((A - 1.0) - (A + 1.0) * c);    d2 = (A + 1.0) - (A - 1.0) * c - s;
                break;
        }

        b0 = (float) (n0 / d0);  b1 = (float) (n1 / d0);  b2 = (float) (n2 / d0);
        a1 = (float) (d1 / d0);  a2 = (float) (d2 / d0);
    }

    float z1 = 0.0f, z2 = 0.0f;
};

//======================================================================================================================
/** Weights for reading a signal between two samples: a 16-point windowed sinc. */
class Sinc
{
public:
    static constexpr int taps = 16, before = 7, phases = 512;

    /** Built on first use; every prepare() calls this so that it never happens on the audio thread. */
    static const Sinc& get()                         { static const Sinc table; return table; }

    /** Weights of the samples (i - before) .. (i - before + taps - 1) for the value at i + frac, 0 <= frac < 1. */
    void weights (float frac, float* w) const noexcept
    {
        const float p = frac * (float) phases;
        const int i = std::min ((int) p, phases - 1);
        const float f = p - (float) i;
        const float* a = data.data() + i * taps;
        const float* b = a + taps;
        for (int k = 0; k < taps; ++k) w[k] = a[k] + f * (b[k] - a[k]);
    }

private:
    Sinc() : data ((size_t) (phases + 1) * taps)
    {
        const auto bessel = [] (double x)
        {
            double sum = 1.0, term = 1.0;
            for (int k = 1; k < 40; ++k) { term *= (x * 0.5 / k) * (x * 0.5 / k); sum += term; }
            return sum;
        };

        const double beta = 6.5, half = taps * 0.5;

        for (int p = 0; p <= phases; ++p)
        {
            const double frac = (double) p / phases;
            double sum = 0.0;
            for (int k = 0; k < taps; ++k)
            {
                const double x = (double) (k - before) - frac;
                const double r = x / half;
                const double win = std::abs (r) >= 1.0 ? 0.0 : bessel (beta * std::sqrt (1.0 - r * r)) / bessel (beta);
                const double s = std::abs (x) < 1.0e-9 ? 1.0 : std::sin (kPi * x) / (kPi * x);
                data[(size_t) (p * taps + k)] = (float) (s * win);
                sum += s * win;
            }
            for (int k = 0; k < taps; ++k) data[(size_t) (p * taps + k)] /= (float) sum;
        }
    }

    std::vector<float> data;
};

//======================================================================================================================
/** The most recent stretch of a signal, addressed by absolute sample number. */
class History
{
public:
    void prepare (int minSamples)
    {
        size = nextPowerOfTwo (minSamples);
        mask = size - 1;
        data.assign ((size_t) (size + guard), 0.0f);
    }

    void reset() noexcept                            { std::fill (data.begin(), data.end(), 0.0f); }
    int capacity() const noexcept                    { return size; }

    void write (int64_t i, float x) noexcept
    {
        const int k = (int) (i & mask);
        data[(size_t) k] = x;
        if (k < guard) data[(size_t) (size + k)] = x;      // so that a short run never has to wrap
    }

    float operator[] (int64_t i) const noexcept      { return data[(size_t) (i & mask)]; }

    /** Pointer to at least `guard` consecutive samples starting at i. */
    const float* run (int64_t i) const noexcept      { return data.data() + (i & mask); }

    float read (double t) const noexcept
    {
        const double fl = std::floor (t);
        float w[Sinc::taps];
        Sinc::get().weights ((float) (t - fl), w);
        const float* s = run ((int64_t) fl - Sinc::before);
        float y = 0.0f;
        for (int k = 0; k < Sinc::taps; ++k) y += w[k] * s[k];
        return y;
    }

    static constexpr int guard = 32;

private:
    std::vector<float> data;
    int size = 0, mask = 0;
};

//======================================================================================================================
/** Tiny random generator; the same seed always gives the same sequence. */
class Random
{
public:
    explicit Random (uint64_t seed = 0x9e3779b97f4a7c15ull) noexcept : state (seed) {}

    uint64_t bits() noexcept
    {
        uint64_t z = (state += 0x9e3779b97f4a7c15ull);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
        return z ^ (z >> 31);
    }

    float unit() noexcept                            { return (float) (bits() >> 40) * (1.0f / 16777216.0f); }
    float bipolar() noexcept                         { return 2.0f * unit() - 1.0f; }
    int pick (int n) noexcept                        { return (int) ((bits() >> 33) % (uint64_t) n); }

private:
    uint64_t state;
};

} // namespace tw
