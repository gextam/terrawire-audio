// The Fourier transform of a real signal, for filters that work frequency by frequency.
#pragma once

#include <cmath>
#include <vector>

class Fourier
{
public:
    /** The size is a power of two. A signal of that many samples has size / 2 + 1 frequencies. */
    explicit Fourier (int sizeToUse)
        : half (sizeToUse / 2), order ((size_t) half), cosine ((size_t) half), sine ((size_t) half), c ((size_t) half), s ((size_t) half), a ((size_t) half), b ((size_t) half)
    {
        constexpr double pi = 3.14159265358979323846;
        for (int i = 0, bits = 0; i < half; ++i)
        {
            order[(size_t) i] = bits;
            for (int bit = half / 2; bit > 0; bit /= 2) { bits ^= bit; if ((bits & bit) != 0) break; }
        }
        for (int m = 1; m < half; m *= 2)
            for (int k = 0; k < m; ++k)
            {
                cosine[(size_t) (m + k)] = (float) std::cos (pi * k / m);
                sine[(size_t) (m + k)] = (float) -std::sin (pi * k / m);
            }
        for (int k = 0; k < half; ++k)
        {
            c[(size_t) k] = (float) std::cos (pi * k / half);
            s[(size_t) k] = (float) std::sin (pi * k / half);
        }
    }

    int size() const noexcept                           { return 2 * half; }
    int lines() const noexcept                          { return half + 1; }

    void forward (const float* x, float* re, float* im) noexcept
    {
        // Even samples as real parts and odd ones as imaginary parts: half the work
        for (int i = 0; i < half; ++i)
        {
            a[(size_t) order[(size_t) i]] = x[2 * i];
            b[(size_t) order[(size_t) i]] = x[2 * i + 1];
        }
        run();
        re[0] = a[0] + b[0];
        re[half] = a[0] - b[0];
        im[0] = im[half] = 0.0f;
        for (int k = 1; k < half; ++k)
        {
            const auto i = (size_t) k, j = (size_t) (half - k);
            const float er = 0.5f * (a[i] + a[j]), ei = 0.5f * (b[i] - b[j]), dr = 0.5f * (b[i] + b[j]), di = 0.5f * (a[j] - a[i]);
            re[k] = er + c[i] * dr + s[i] * di;
            im[k] = ei + c[i] * di - s[i] * dr;
        }
    }

    /** Undoes forward(). */
    void backward (const float* re, const float* im, float* x) noexcept
    {
        for (int k = 0; k < half; ++k)
        {
            const int j = half - k;
            const float er = 0.5f * (re[k] + re[j]), ei = 0.5f * (im[k] - im[j]), dr = 0.5f * (re[k] - re[j]), di = 0.5f * (im[k] + im[j]);
            const float cs = c[(size_t) k], sn = s[(size_t) k];
            a[(size_t) order[(size_t) k]] = er - (dr * sn + di * cs);
            b[(size_t) order[(size_t) k]] = -(ei + (dr * cs - di * sn));
        }
        run();
        const float scale = 1.0f / (float) half;
        for (int i = 0; i < half; ++i)
        {
            x[2 * i] = scale * a[(size_t) i];
            x[2 * i + 1] = -scale * b[(size_t) i];
        }
    }

private:
    void run() noexcept
    {
        for (int m = 1; m < half; m *= 2)
        {
            const float* wr = cosine.data() + m;
            const float* wi = sine.data() + m;
            for (int i = 0; i < half; i += 2 * m)
            {
                float* __restrict ar = a.data() + i;
                float* __restrict ai = b.data() + i;
                float* __restrict br = ar + m;
                float* __restrict bi = ai + m;
                for (int k = 0; k < m; ++k)
                {
                    const float tr = wr[k] * br[k] - wi[k] * bi[k], ti = wr[k] * bi[k] + wi[k] * br[k];
                    br[k] = ar[k] - tr;
                    bi[k] = ai[k] - ti;
                    ar[k] += tr;
                    ai[k] += ti;
                }
            }
        }
    }

    int half;
    std::vector<int> order;
    std::vector<float> cosine, sine, c, s, a, b;
};
