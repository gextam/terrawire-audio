#include "NoiseFilter.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numeric>

extern "C"
{
#include "denoise.h"
#include "rnn.h"

extern const kiss_fft_state rnn_kfft;
extern const float rnn_half_window[];
}

static float decibels (float power) noexcept            { return 10.0f * std::log10 (std::max (power, 1.0e-20f)); }

static float ramp (float x, float low, float high) noexcept
{
    const float t = std::min (1.0f, std::max (0.0f, (x - low) / (high - low)));
    return t * t * (3.0f - 2.0f * t);
}

//======================================================================================================================
/** Works on 10 ms at a time. What comes out is 20 ms old: a frame needs the next one to fade into, and the network hears one
    more before it decides. */
struct NoiseFilter::Network
{
    static constexpr int bands = NB_BANDS, lines = FREQ_SIZE, singing = 20;     // bands up to 4 kHz tell whether somebody sings
    static constexpr float least = 0.063f;              // noise is turned down by 24 dB, not cut off: that would sound choppy

    Network()                                           { init_rnnoise (&model, rnnoise_arrays); }
    ~Network()                                          { rnnoise_destroy (features); }

    void reset()
    {
        rnnoise_destroy (features);
        features = rnnoise_create (nullptr);
        memory = {};
        std::fill (std::begin (lowCut), std::end (lowCut), 0.0f);
        std::fill (std::begin (tail), std::end (tail), 0.0f);
        std::fill (std::begin (gains), std::end (gains), 1.0f);
        std::fill (std::begin (kept), std::end (kept), 0.0f);
        std::memset (previous, 0, sizeof (previous));
        started = false;
        lasting = held = usual = apart = 0.0f;
    }

    /** Returns how sure it is that there is a voice, 0 to 1. */
    float process (const float* in, float* out) noexcept
    {
        float x[frame];
        for (int i = 0; i < frame; ++i) x[i] = 32768.0f * in[i];
        static const float poles[] { -1.99599f, 0.99600f }, zeros[] { -2.0f, 1.0f };
        rnn_biquad (x, lowCut, x, zeros, poles, frame);

        kiss_fft_cpx now[lines], earlier[lines];
        float energy[bands], energyEarlier[bands], likeness[bands], facts[NB_FEATURES], wanted[bands] {}, voice = 0.0f, sure = 0.0f;
        if (rnn_compute_frame_features (features, now, earlier, energy, energyEarlier, likeness, facts, x) == 0)
        {
            compute_rnn (&model, &memory, wanted, &voice, facts, 0);
            const float singer = listen (energy, likeness, voice);
            sure = std::max (singer, voice * apart);
            for (int b = 0; b < bands; ++b)
            {
                // The gains are for the frame before this one, so either of the two can speak up for it
                const float keep = singer * ramp (decibels ((energy[b] + 1.0f) / noise[b]), 3.0f, 11.0f);
                gains[b] = std::max (std::max (wanted[b], 0.6f * gains[b]), std::max (least, std::max (keep, kept[b])));
                kept[b] = keep;
            }
        }
        synthesise (out);
        std::memcpy (previous, now, sizeof (now));
        return sure;
    }

private:
    /** How sure it is that somebody is singing or speaking, 0 to 1. Keeps track of the steady noise on the way. */
    float listen (const float* energy, const float* likeness, float voice) noexcept
    {
        float loud = 0.0f, quiet = 0.0f, weights = 0.0f, pitched = 0.0f;
        for (int b = 0; b < bands; ++b)
        {
            const float e = energy[b] + 1.0f;
            level[b] = started ? 0.6f * level[b] + 0.4f * e : e;
            if (! started) noise[b] = level[b];
            if (b >= singing) continue;
            const float above = std::max (0.0f, e - 2.0f * noise[b]), w = std::sqrt (above);
            loud += above;
            quiet += noise[b];
            weights += w;
            pitched += w * likeness[b];                 // with the sound one period earlier: near 1 for a voice
        }
        started = true;

        const float clear = ramp (decibels (loud / quiet), 7.0f, 13.0f);
        apart = ramp (decibels (loud / quiet), 0.0f, 6.0f);                     // the network takes the hum of some fans for a voice
        const float pitch = weights > 0.0f ? std::min (1.0f, std::max (0.0f, (pitched / weights - 0.1f) / 0.3f)) : 0.0f;
        const float close = usual > 0.0f ? ramp (decibels ((loud + 1.0f) / usual), -34.0f, -26.0f) : 1.0f;      // not the television next door
        lasting = 0.88f * lasting + 0.12f * clear * pitch * close;              // a click is over before this gets anywhere
        held = std::max (clear * close * ramp (lasting, 0.40f, 0.65f), 0.85f * held);
        usual *= 0.9977f;                                                       // forgets 1 dB a second
        if (held > 0.5f || voice > 0.8f) usual = std::max (usual, loud);

        // The steady noise is what is left when it is quiet. It may rise slowly, and hardly at all during a note.
        const float rise = held < 0.3f ? 1.0069f : 1.00046f;                    // 3 dB a second, 0.2 dB a second
        for (int b = 0; b < bands; ++b)
            noise[b] = level[b] < noise[b] ? 0.8f * noise[b] + 0.2f * level[b] : std::min (level[b], noise[b] * rise);
        return held;
    }

    /** Turns the previous frame down, band by band, and joins it to what came before. */
    void synthesise (float* out) noexcept
    {
        float gain[lines] {};
        for (int b = 0; b < bands; ++b)
        {
            const int from = eband20ms[b + 1], to = eband20ms[b + 2];
            const float next = gains[std::min (b + 1, bands - 1)];
            for (int k = from; k < to; ++k) gain[k] = gains[b] + (next - gains[b]) * (float) (k - from) / (float) (to - from);
        }
        gain[0] = gain[1] = gains[0];

        kiss_fft_cpx spectrum[WINDOW_SIZE], sound[WINDOW_SIZE];
        for (int k = 0; k < lines; ++k) spectrum[k] = { gain[k] * previous[k].r, gain[k] * previous[k].i };
        for (int k = lines; k < WINDOW_SIZE; ++k) spectrum[k] = { spectrum[WINDOW_SIZE - k].r, -spectrum[WINDOW_SIZE - k].i };
        rnn_fft (&rnn_kfft, spectrum, sound, 0);        // forwards, so the result is back to front

        constexpr float scale = (float) WINDOW_SIZE / 32768.0f;
        for (int i = 0; i < frame; ++i)
        {
            const float first = sound[(WINDOW_SIZE - i) % WINDOW_SIZE].r, second = sound[frame - i].r;
            out[i] = tail[i] + scale * rnn_half_window[i] * first;
            tail[i] = scale * rnn_half_window[frame - 1 - i] * second;
        }
    }

    RNNoise model {};
    RNNState memory {};
    DenoiseState* features = nullptr;
    kiss_fft_cpx previous[lines] {};
    float lowCut[2] {}, tail[frame] {}, gains[bands] {}, kept[bands] {}, level[bands] {}, noise[bands] {}, lasting = 0.0f, held = 0.0f;
    float usual = 0.0f;                                 // power of the voice, when it was last heard
    float apart = 0.0f;                                 // whether there is anything but steady noise
    bool started = false;
};

//======================================================================================================================
NoiseFilter::NoiseFilter() : network (std::make_unique<Network>())  { prepare (48000.0, frame); }
NoiseFilter::~NoiseFilter() = default;

void NoiseFilter::prepare (double sampleRate, int block)
{
    times = sampleRate > 140000.0 ? 4 : sampleRate > 70000.0 ? 2 : 1;
    network->reset();
    step = 1.0f / (0.02f * (float) sampleRate);
    mix = active.load() ? 1.0f : 0.0f;
    somebody = 0.0f;

    // A low-pass filter for changing the sample rate: a windowed sinc
    const int length = times == 1 ? 0 : 32 * times + 1;
    taps.assign ((size_t) length, 0.0f);
    float sum = 0.0f;
    for (int i = 0; i < length; ++i)
    {
        const double x = i - length / 2, pi = 3.14159265358979323846, cut = 0.88 / times;
        taps[(size_t) i] = (float) ((x == 0.0 ? cut : std::sin (pi * cut * x) / (pi * x)) * (0.42 + 0.5 * std::cos (pi * x / (length / 2 + 1)) + 0.08 * std::cos (2.0 * pi * x / (length / 2 + 1))));
        sum += taps[(size_t) i];
    }
    for (auto& t : taps) t /= sum;
    before.assign ((size_t) (length + frame * times), 0.0f);
    after.assign ((size_t) (length / times + 1 + frame), 0.0f);

    in.assign ((size_t) (frame * times), 0.0f);
    slow.assign ((size_t) frame, 0.0f);
    clean.assign ((size_t) (frame * times), 0.0f);
    filled = 0;

    // Sound comes and goes in blocks that need not match the network's. This much must be in hand to always have enough.
    const int spare = frame * times - std::gcd (frame * times, std::max (1, block));
    ready.assign ((size_t) 1 << 14, 0.0f);
    read = 0;
    written = (size_t) spare;
    late = 2 * frame * times + spare + std::max (0, length - 1);
}

void NoiseFilter::process (float* sound, int numSamples) noexcept
{
    const size_t mask = ready.size() - 1;
    for (int done = 0; done < numSamples;)
    {
        const int n = std::min (numSamples - done, 1024);
        auto* x = sound + done;
        for (int i = 0; i < n; ++i)
        {
            in[(size_t) filled] = x[i];
            if (++filled < (int) in.size()) continue;
            filled = 0;
            work();
        }

        // Not enough after all, because a block had another size than expected: from now on, keep more in hand
        for (; written - read < (size_t) n; ++late) ready[--read & mask] = 0.0f;

        const float goal = active.load() ? 1.0f : 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float y = ready[read++ & mask];
            mix += std::min (step, std::max (-step, goal - mix));
            x[i] += mix * (y - x[i]);
        }
        done += n;
    }
}

/** One frame: from `in` to `ready`. */
void NoiseFilter::work() noexcept
{
    if (times == 1) somebody = network->process (in.data(), clean.data());
    else
    {
        const auto length = taps.size();
        std::copy (before.end() - (std::ptrdiff_t) length, before.end(), before.begin());
        std::copy (in.begin(), in.end(), before.begin() + (std::ptrdiff_t) length);
        for (int i = 0; i < frame; ++i)
            slow[(size_t) i] = std::inner_product (taps.begin(), taps.end(), before.begin() + 1 + i * times, 0.0f);

        const int reach = (int) length / times + 1;
        std::copy (after.end() - reach, after.end(), after.begin());
        somebody = network->process (slow.data(), after.data() + reach);
        for (int i = 0; i < frame * times; ++i)
        {
            float y = 0.0f;
            for (int k = i % times, from = reach + i / times; k < (int) length; k += times, --from) y += taps[(size_t) k] * after[(size_t) from];
            clean[(size_t) i] = (float) times * y;
        }
    }
    const size_t mask = ready.size() - 1;
    for (const float y : clean) ready[written++ & mask] = y;
}
