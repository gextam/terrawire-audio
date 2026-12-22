// Checks that every knob does what it says, on voices whose pitch is known exactly.
#include "Spectrum.h"
#include "VoiceEngine.h"

#include <chrono>
#include <cstdio>
#include <functional>
#include <limits>
#include <string>
#include <xmmintrin.h>
#include <pmmintrin.h>

using tw::Settings;

static int passed = 0, failed = 0;

static void check (bool ok, const std::string& what, const std::string& detail = {})
{
    (ok ? passed : failed)++;
    std::printf ("%s  %s%s%s\n", ok ? "  ok  " : " FAIL ", what.c_str(), detail.empty() ? "" : ": ", detail.c_str());
}

static std::string num (double v, int digits = 2)
{
    char b[64];
    std::snprintf (b, sizeof (b), "%.*f", digits, v);
    return b;
}

using Sound = std::vector<float>;
struct Stereo { Sound l, r; };

/** A vowel: glottal pulses at the given pitch through four resonances. */
static Sound vowel (double rate, double seconds, const std::function<double (double)>& hz, double breath = 0.01)
{
    const int n = (int) (seconds * rate);
    Sound out ((size_t) n);
    tw::Random dice (42);
    const double hzs[4] = { 730.0, 1090.0, 2440.0, 3400.0 }, widths[4] = { 80.0, 90.0, 120.0, 180.0 };
    double z1[4] {}, z2[4] {}, phase = 0.0, last = 0.0, peak = 0.0;
    std::vector<double> y ((size_t) n);

    for (int i = 0; i < n; ++i)
    {
        phase += hz (i / rate) / rate;
        phase -= std::floor (phase);
        const double g = phase < 0.4 ? 0.5 * (1.0 - std::cos (tw::kPi * phase / 0.4))
                       : phase < 0.6 ? std::cos (0.5 * tw::kPi * (phase - 0.4) / 0.2) : 0.0;
        double x = (g - last) * rate / 8000.0 + breath * dice.bipolar();
        last = g;
        for (int k = 0; k < 4; ++k)
        {
            const double r = std::exp (-tw::kPi * widths[k] / rate), c = 2.0 * r * std::cos (2.0 * tw::kPi * hzs[k] / rate);
            const double v = (1.0 - c + r * r) * x + c * z1[k] - r * r * z2[k];
            z2[k] = z1[k];
            z1[k] = v;
            x = v;
        }
        y[(size_t) i] = x;
        peak = std::max (peak, std::abs (x));
    }
    for (int i = 0; i < n; ++i) out[(size_t) i] = (float) (0.5 * y[(size_t) i] / peak);
    return out;
}

static Stereo run (double rate, const Sound& l, const Sound& r, const Settings& s, int block = 256)
{
    tw::VoiceEngine e;
    e.prepare (rate);
    Stereo o { l, r };
    const int n = (int) l.size();
    for (int at = 0; at < n; at += block)
    {
        Settings now = s;
        now.beat = at / rate * s.bpm / 60.0;
        e.process (o.l.data() + at, o.r.data() + at, std::min (block, n - at), now);
    }
    return o;
}

static Sound run (double rate, const Sound& in, const Settings& s, int block = 256) { return run (rate, in, in, s, block).l; }

/** Pitch of a stretch of sound by plain autocorrelation, independent of the engine's own detector. */
static double pitchOf (const Sound& x, double rate, double from, double seconds, double lowest = 40.0, double highest = 1200.0)
{
    const int a = (int) (from * rate), n = (int) (seconds * rate), top = (int) (rate / lowest), bottom = (int) (rate / highest);
    std::vector<double> c ((size_t) top + 2);
    double best = 0.0;
    for (int lag = bottom; lag <= top + 1; ++lag)
    {
        double xy = 0.0, xx = 1e-12, yy = 1e-12;
        for (int i = 0; i < n; ++i)
        {
            const double p = x[(size_t) (a + i)], q = x[(size_t) (a + i + lag)];
            xy += p * q; xx += p * p; yy += q * q;
        }
        c[(size_t) lag] = xy / std::sqrt (xx * yy);
        if (lag > bottom && lag <= top) best = std::max (best, c[(size_t) lag]);
    }
    for (int lag = bottom + 1; lag <= top; ++lag)
        if (c[(size_t) lag] > 0.9 * best && c[(size_t) lag] >= c[(size_t) lag - 1] && c[(size_t) lag] > c[(size_t) lag + 1])
        {
            const double p = c[(size_t) lag - 1], q = c[(size_t) lag], r = c[(size_t) lag + 1], den = p - 2.0 * q + r;
            return rate / (lag + (den < 0.0 ? 0.5 * (p - r) / den : 0.0));
        }
    return 0.0;
}

static double toMidi (double hz)                     { return 69.0 + 12.0 * std::log2 (std::max (hz, 1e-6) / 440.0); }
static double rmsOf (const Sound& x, size_t a, size_t b)
{
    double e = 0.0;
    for (size_t i = a; i < b; ++i) e += (double) x[i] * x[i];
    return std::sqrt (e / (double) std::max<size_t> (1, b - a));
}
static double peakOf (const Sound& x)                { double p = 0.0; for (float v : x) p = std::max (p, (double) std::abs (v)); return p; }
static bool clean (const Sound& x)                   { for (float v : x) if (tw::isBad (v)) return false; return true; }

int main()
{
    _MM_SET_FLUSH_ZERO_MODE (_MM_FLUSH_ZERO_ON);
    _MM_SET_DENORMALS_ZERO_MODE (_MM_DENORMALS_ZERO_ON);
    const double sr = 44100.0;

    std::puts ("Everything off");
    {
        tw::Random dice (9);
        Sound l ((size_t) sr), r ((size_t) sr);
        for (auto& v : l) v = 0.4f * dice.bipolar();
        for (auto& v : r) v = 0.4f * dice.bipolar();
        const auto o = run (sr, l, r, {});
        tw::VoiceEngine e;
        e.prepare (sr);
        const size_t d = (size_t) e.latency();
        bool same = true;
        for (size_t i = d; i < l.size(); ++i) same = same && o.l[i] == l[i - d] && o.r[i] == r[i - d];
        check (same, "the voice passes through bit for bit, left and right kept apart");
        check (d == 512, "delay", num (1000.0 * (double) d / sr, 1) + " ms");
    }

    std::puts ("Autotune");
    for (double base : { 87.0, 131.0, 220.0, 466.0 })
    {
        const auto wobble = [base] (double t) { return base * std::exp2 ((0.3 * std::sin (2.0 * tw::kPi * 5.5 * t) + 0.2 * std::sin (2.0 * tw::kPi * 0.7 * t)) / 12.0); };
        const Sound in = vowel (sr, 2.0, wobble);
        Settings s;
        s.autotune = 100.0f;
        const Sound hard = run (sr, in, s);
        s.autotune = 60.0f;
        const Sound soft = run (sr, in, s);
        double worst = 0.0, inOff = 0.0, softOff = 0.0;
        for (double t = 0.4; t < 1.8; t += 0.05)
        {
            const double m = toMidi (pitchOf (hard, sr, t, 0.04)), k = toMidi (pitchOf (in, sr, t, 0.04)), q = toMidi (pitchOf (soft, sr, t, 0.04));
            worst = std::max (worst, std::abs (m - std::round (m)));
            inOff += std::abs (k - std::round (k));
            softOff += std::abs (q - std::round (q));
        }
        check (worst < 0.09, "at 100 a wavering " + num (base, 0) + " Hz voice sits on the note", "never more than " + num (100.0 * worst, 1) + " cents off");
        check (softOff < 0.75 * inOff && softOff > 0.0, "at 60 it is pulled closer but keeps some life", num (100.0 * softOff / inOff, 0) + "% of the error left");
    }

    std::puts ("Key and scale");
    {
        // A slow slide over two octaves passes every pitch there is; only notes of the scale may come out
        const double from = 48.0, octaves = 2.0, seconds = 8.0;
        const Sound slide = vowel (sr, seconds, [&] (double t) { return 440.0 * std::exp2 ((from + 12.0 * octaves * t / seconds - 69.0) / 12.0); });
        for (const auto& [key, scale] : { std::pair { 0, 0 }, { 0, 1 }, { 9, 2 }, { 4, 3 }, { 7, 4 }, { 9, 5 }, { 2, 6 }, { 2, 7 }, { 10, 8 } })
        {
            Settings s;
            s.autotune = 100.0f;
            s.key = key;
            s.scale = scale;
            const Sound o = run (sr, slide, s);
            tw::NoteGrid grid;
            grid.set (key, scale);
            int right = 0, all = 0;
            bool heard[128] {};
            for (double t = 0.3; t < seconds - 0.2; t += 0.02, ++all)
            {
                const double m = toMidi (pitchOf (o, sr, t, 0.03, 100.0, 700.0));
                const int n = (int) std::lround (m);
                if (grid.has (n) && std::abs (m - n) < 0.15) { ++right; heard[n] = true; }
            }
            int wanted = 0, found = 0;
            for (int n = 51; n <= 69; ++n) if (grid.has (n)) { ++wanted; found += heard[n]; }
            check (right > 0.93 * all && found == wanted, std::string (tw::kKeyNames[key]) + " " + tw::kScaleNames[scale],
                   num (100.0 * right / all, 0) + "% of the slide lands on the scale, " + std::to_string (found) + " of " + std::to_string (wanted) + " notes used");
        }

        Settings s;
        s.robot = 100.0f;
        s.key = 0;
        s.scale = 1;
        const Sound machine = run (sr, vowel (sr, 1.5, [] (double) { return 440.0 * std::exp2 ((60.7 - 69.0) / 12.0); }), s);
        const double m = toMidi (pitchOf (machine, sr, 0.9, 0.05, 100.0, 600.0));
        check (std::abs (m - 60.0) < 0.1 || std::abs (m - 62.0) < 0.1, "the robot keeps to the scale too", "C# in C major becomes note " + num (m, 1));
    }

    std::puts ("Voice changer");
    for (double base : { 115.0, 205.0 })
        for (float v : { -10.0f, -4.0f, 4.0f, 10.0f })
        {
            Settings s;
            s.voice = v;
            const Sound in = vowel (sr, 1.5, [base] (double) { return base; }), o = run (sr, in, s);
            const double moved = toMidi (pitchOf (o, sr, 0.8, 0.06)) - toMidi (base);
            const double louder = 20.0 * std::log10 (rmsOf (o, 20000, 60000) / rmsOf (in, 20000, 60000));
            check (std::abs (moved - v) < 0.05, "knob at " + num (v, 0) + " on a " + num (base, 0) + " Hz voice", "moved " + num (moved) + " semitones");
            check (std::abs (louder) < 2.5, "  ... at about the same loudness", num (louder, 1) + " dB");
        }

    std::puts ("Robot");
    {
        // Speech never holds a pitch, so the robot should hold one for it
        const Sound glide = vowel (sr, 3.0, [] (double t) { return 120.0 * std::exp2 ((2.6 * std::sin (2.0 * tw::kPi * 2.1 * t) + 1.5 * std::sin (2.0 * tw::kPi * 3.7 * t)) / 12.0); });
        Settings s;
        s.robot = 100.0f;
        const Sound o = run (sr, glide, s);
        double low = 1e9, high = 0.0;
        for (double t = 1.6; t < 2.8; t += 0.05)
        {
            const double m = toMidi (pitchOf (o, sr, t, 0.05, 60.0, 400.0));
            low = std::min (low, m);
            high = std::max (high, m);
        }
        check (high - low < 0.3, "speech comes out as a monotone", "pitch travels " + num (high - low) + " semitones instead of " + num (8.0, 0));

        // Singing holds its notes, so the robot should sing them
        const double notes[] = { 48.0, 52.0, 55.0, 60.0 };
        const Sound tune = vowel (sr, 2.4, [&] (double t) { return 440.0 * std::exp2 ((notes[std::min (3, (int) (t / 0.6))] - 69.0) / 12.0); });
        const Sound sung = run (sr, tune, s);
        bool right = true;
        std::string heard;
        for (int k = 0; k < 4; ++k)
        {
            const double m = toMidi (pitchOf (sung, sr, 0.6 * k + 0.3, 0.05, 60.0, 600.0));
            right = right && std::abs (m - notes[k]) < 0.1;
            heard += num (m, 1) + " ";
        }
        check (right, "a sung melody is followed", heard);
        const double louder = 20.0 * std::log10 (rmsOf (o, 40000, 120000) / rmsOf (glide, 40000, 120000));
        check (std::abs (louder) < 2.5, "it is as loud as the voice", num (louder, 1) + " dB");
    }

    std::puts ("Reverb");
    {
        Sound in = vowel (sr, 0.5, [] (double) { return 150.0; });
        in.resize ((size_t) (6.0 * sr), 0.0f);
        double before = 0.0;
        for (float k : { 0.0f, 25.0f, 50.0f, 100.0f })
        {
            Settings s;
            s.reverb = k;
            const Sound o = run (sr, in, s);
            const double tail = rmsOf (o, (size_t) (0.8 * sr), (size_t) (1.2 * sr));
            if (k == 0.0f) check (tail == 0.0, "at 0 there is no tail at all");
            else           check (tail > 1.5 * before, "at " + num (k, 0) + " the room is bigger than at the last setting", num (20.0 * std::log10 (tail), 0) + " dB half a second later");
            before = tail;
        }
    }

    std::puts ("Glitch");
    {
        const Sound in = vowel (sr, 8.0, [] (double t) { return 140.0 + 25.0 * std::sin (t * 9.0); });
        double before = -1.0;
        for (float k : { 0.0f, 20.0f, 60.0f, 100.0f })
        {
            Settings s;
            s.glitch = k;
            s.playing = true;
            const Sound o = run (sr, in, s);
            const int step = (int) (0.125 * sr);
            int broken = 0, all = 0;
            for (int at = step; at + step < (int) in.size(); at += step, ++all)
            {
                double d = 0.0, e = 1e-9;
                for (int i = at; i < at + step; ++i) { const double q = in[(size_t) (i - 512)]; d += (o[(size_t) i] - q) * (o[(size_t) i] - q); e += q * q; }
                broken += d > 0.01 * e;
            }
            const double share = (double) broken / all;
            check (k == 0.0f ? share == 0.0 : share > before, "at " + num (k, 0), num (100.0 * share, 0) + "% of the sixteenth notes are broken up");
            before = share;
        }
        Settings s;
        s.glitch = 80.0f;
        s.playing = true;
        check (run (sr, in, s) == run (sr, in, s), "a passage glitches the same way every time");
    }

    std::puts ("Behaving in a DAW");
    {
        Settings all;
        all.autotune = 70.0f; all.voice = 3.0f; all.robot = 40.0f; all.reverb = 35.0f; all.glitch = 40.0f; all.playing = true;
        const Sound in = vowel (sr, 2.0, [] (double t) { return 160.0 + 30.0 * std::sin (5.0 * t); }, 0.03);
        const Sound reference = run (sr, in, all, 256);
        for (int block : { 1, 37, 2048 }) check (run (sr, in, all, block) == reference, "same sound with a buffer of " + std::to_string (block));

        for (double rate : { 22050.0, 32000.0, 48000.0, 88200.0, 96000.0, 192000.0 })
        {
            const Sound v = vowel (rate, 1.2, [] (double) { return 150.0; });
            Settings s;
            s.autotune = 100.0f;
            const Sound o = run (rate, v, s);
            const double m = toMidi (pitchOf (o, rate, 0.7, 0.05)), p = peakOf (run (rate, v, all));
            check (std::abs (m - 50.0) < 0.05 && p > 0.1 && p < 1.5, "at " + num (rate / 1000.0, 1) + " kHz", "150 Hz is tuned to note " + num (m) + ", all effects peak at " + num (p));
        }

        // Bad input must not get stuck in the reverb or the filters
        Sound bad = in;
        for (size_t i = 20000; i < 20050; ++i) bad[i] = i & 1 ? std::numeric_limits<float>::infinity() : std::numeric_limits<float>::quiet_NaN();
        const Sound o = run (sr, bad, all);
        check (clean (o) && rmsOf (o, 60000, 80000) > 0.01, "a burst of garbage in the input does no lasting harm");

        // Spin every knob while a steady voice is playing
        const Sound calm = vowel (sr, 4.0, [] (double) { return 140.0; }, 0.0);
        tw::VoiceEngine e;
        e.prepare (sr);
        Sound l = calm, r = calm;
        tw::Random dice (5);
        double slowest = 0.0;
        for (size_t at = 0; at + 64 <= l.size(); at += 64)
        {
            Settings s;
            s.autotune = 100.0f * dice.unit(); s.voice = 20.0f * dice.unit() - 10.0f; s.robot = 100.0f * dice.unit();
            s.reverb = 100.0f * dice.unit();
            const auto t = std::chrono::steady_clock::now();
            e.process (l.data() + at, r.data() + at, 64, s);
            slowest = std::max (slowest, std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t).count());
        }
        check (clean (l) && peakOf (l) < 2.0, "knobs can be thrown about while it runs", "peak " + num (peakOf (l)));
        check (slowest < 1.0, "slowest buffer of 64 samples (1.45 ms of sound)", num (slowest, 3) + " ms");
    }

    std::puts ("Analyzer");
    for (double rate : { 22050.0, 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        tw::Spectrum spectrum;
        spectrum.prepare (rate);
        Sound x ((size_t) spectrum.samples());
        float level[tw::Spectrum::bands];
        bool own = true;
        double nearest = -200.0, off = 0.0;
        int tones = 0;
        for (int b = 0; b < tw::Spectrum::bands && tw::Spectrum::middles[b] < 0.45 * rate; ++b, ++tones)
        {
            // A tone at a tenth of full level belongs into its own bar, and hardly into the ones beside it
            const double hz = tw::Spectrum::middles[b], lift = 2.5 * std::max (0.0, std::log2 (hz / 400.0));
            for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (0.1 * std::sin (2.0 * tw::kPi * hz * (double) i / rate));
            spectrum.measure (x.data(), level);
            own &= std::max_element (level, level + tw::Spectrum::bands) == level + b;
            off = std::max (off, std::abs (level[b] + 20.0 - lift));
            for (int other : { b - 1, b + 1 })                          // below 80 Hz, where no voice sings, notes are too close to tell apart
                if (b >= 2 && other < tw::Spectrum::bands) nearest = std::max (nearest, (double) (level[other] - level[b]));
        }
        std::fill (x.begin(), x.end(), 0.0f);
        spectrum.measure (x.data(), level);
        check (own && off < 2.0 && nearest < -15.0 && *std::max_element (level, level + tw::Spectrum::bands) < -90.0f, "at " + num (rate / 1000.0, 1) + " kHz",
               std::to_string (tones) + " tones light their own bars to within " + num (off, 1) + " dB, the bars beside them stay " + num (-nearest, 0) + " dB lower");
    }

    std::printf ("\n%d passed, %d failed\n", passed, failed);
    return failed == 0 ? 0 : 1;
}
