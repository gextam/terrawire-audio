#include "PitchTracker.h"

namespace tw
{

namespace
{
    constexpr double kLowestHz = 65.0, kHighestHz = 1050.0;
    constexpr float  kStart = 0.80f;       // clarity needed to call a sound pitched
    constexpr float  kKeep = 0.70f;        // clarity needed to go on following it
    constexpr float  kResume = 0.86f;      // clarity needed to pick up again near the last note
    constexpr float  kFirst = 0.92f;       // the shortest delay whose match is this close to the best one wins
    constexpr float  kSilence = 0.0015f;   // about -56 dB below full scale
    constexpr int    kHang = 4;            // readings (12 ms) a note is held through a dropout
    constexpr int    kWideEvery = 12;      // readings between whole-range searches while following

    float dot (const float* a, const float* b, int n) noexcept
    {
        float s = 0.0f;
        for (int i = 0; i < n; ++i) s += a[i] * b[i];
        return s;
    }
}

void PitchTracker::prepare (double sampleRate)
{
    factor = std::max (1, (int) std::lround (sampleRate / 23000.0));
    rate = sampleRate / factor;
    hop = std::max (1, (int) std::lround (0.003 * rate));
    window = (int) std::lround (0.030 * rate);
    minLag = std::max (8, (int) (rate / kHighestHz));
    maxLag = (int) (rate / kLowestHz) + 2;

    // Low-pass around 2.4 kHz: the pitch lives in the lowest harmonics, hiss and sibilance do not
    const int half = std::max (8, (int) std::lround (0.00075 * sampleRate));
    const int n = 2 * half + 1;
    taps.resize ((size_t) n);
    double sum = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double x = i - half, c = 2.0 * 2400.0 / sampleRate;
        const double s = x == 0.0 ? c : std::sin (kPi * c * x) / (kPi * x);
        const double w = 0.42 + 0.5 * std::cos (kPi * x / (half + 1)) + 0.08 * std::cos (2.0 * kPi * x / (half + 1));
        taps[(size_t) i] = (float) (s * w);
        sum += s * w;
    }
    for (auto& t : taps) t /= (float) sum;

    line.assign ((size_t) (2 * n), 0.0f);
    dcR = (float) std::exp (-2.0 * kPi * 45.0 / rate);
    ring.assign (4096, 0.0f);
    frame.assign ((size_t) window + 8, 0.0f);
    match.assign ((size_t) maxLag + 8, 0.0f);
    reset();
}

void PitchTracker::reset()
{
    std::fill (line.begin(), line.end(), 0.0f);
    std::fill (ring.begin(), ring.end(), 0.0f);
    linePos = phase = 0;
    dcX = dcY = 0.0f;
    written = 0;
    sinceHop = 0;
    now = {};
    track = recent = candidate = 0.0f;
    agreed = misses = sinceWide = sinceVoiced = 0;
    doubt = false;
}

bool PitchTracker::push (float x) noexcept
{
    const int n = (int) taps.size();
    line[(size_t) linePos] = line[(size_t) (linePos + n)] = x;
    linePos = linePos + 1 == n ? 0 : linePos + 1;

    if (++phase < factor) return false;
    phase = 0;

    const float v = dot (taps.data(), line.data() + linePos, n);
    dcY = v - dcX + dcR * dcY;
    dcX = v;
    ring[(size_t) (written++ & 4095)] = dcY;

    if (++sinceHop < hop) return false;
    sinceHop = 0;
    analyse();
    return true;
}

/** Copies the newest samples into `frame`; returns their energy. */
float PitchTracker::fetch (int n) noexcept
{
    float e = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const float v = ring[(size_t) ((written - n + i) & 4095)];
        frame[(size_t) i] = v;
        e += v * v;
    }
    return e;
}

/** How well the frame matches itself at each delay: 1 is a perfect repeat, 0 is unrelated. */
void PitchTracker::compare (int n, int from, int to) noexcept
{
    const float* x = frame.data();
    float m = 2.0f * dot (x, x, n);
    for (int lag = 1; lag <= to; ++lag)
    {
        m -= x[lag - 1] * x[lag - 1] + x[n - lag] * x[n - lag];
        if (lag >= from) match[(size_t) lag] = m > 1.0e-9f ? 2.0f * dot (x, x + lag, n - lag) / m : 0.0f;
    }
}

/** Sub-sample position of a peak. Short periods are measured over several repeats, which divides the error. */
PitchTracker::Peak PitchTracker::refine (int lag, int n) const noexcept
{
    const auto top = [this] (int t, float& height)
    {
        const float a = match[(size_t) (t - 1)], b = match[(size_t) t], c = match[(size_t) (t + 1)];
        const float den = a - 2.0f * b + c;
        const float d = den < -1.0e-9f ? limit (0.5f * (a - c) / den, -0.5f, 0.5f) : 0.0f;
        height = b - 0.25f * (a - c) * d;
        return (float) t + d;
    };

    Peak p;
    p.ok = true;
    p.period = top (lag, p.clarity);

    for (int k = 2; k <= 4; ++k)
    {
        const int guess = (int) std::lround (p.period * (float) k);
        if (guess > n / 2 || guess + 3 > maxLag) break;
        int best = guess;
        for (int t = guess - 2; t <= guess + 2; ++t)
            if (match[(size_t) t] > match[(size_t) best]) best = t;
        if (best == guess - 2 || best == guess + 2 || match[(size_t) best] < 0.6f) break;
        float unused;
        p.period = top (best, unused) / (float) k;
    }
    return p;
}

bool PitchTracker::searchAll (Peak& result) noexcept
{
    const float e = fetch (window);
    if (std::sqrt (e / (float) window) < kSilence) return false;
    compare (window, 1, maxLag + 2);

    // The highest point of every positive hump after the one around delay 0
    int at[48], count = 0;
    float best = 0.0f;
    int lag = 1;
    while (lag <= maxLag && match[(size_t) lag] > 0.0f) ++lag;
    while (lag <= maxLag && count < 48)
    {
        while (lag <= maxLag && match[(size_t) lag] <= 0.0f) ++lag;
        if (lag > maxLag) break;
        int top = lag;
        while (lag <= maxLag && match[(size_t) lag] > 0.0f)
        {
            if (match[(size_t) lag] > match[(size_t) top]) top = lag;
            ++lag;
        }
        if (top >= maxLag) break;                  // cut off by the end of the range, so not a real peak
        if (top >= minLag)
        {
            at[count++] = top;
            best = std::max (best, match[(size_t) top]);
        }
    }

    for (int i = 0; i < count; ++i)
        if (match[(size_t) at[i]] >= kFirst * best)
        {
            result = refine (at[i], window);
            return result.clarity >= kStart;
        }
    return false;
}

bool PitchTracker::follow (float around, float minClarity, Peak& result) noexcept
{
    const int n = limit ((int) (2.5f * around) + 8, (int) (0.008 * rate), window);
    const int lo = std::max (minLag, (int) (around * 0.8f));
    const int hi = std::min (std::min (maxLag, (int) (around * 1.25f) + 2), n - 8);
    if (hi <= lo + 1) return false;

    const float e = fetch (n);
    if (std::sqrt (e / (float) n) < kSilence) return false;
    compare (n, lo - 1, std::min (maxLag + 2, std::max (hi + 1, n / 2 + 4)));

    int best = lo;
    for (int t = lo + 1; t <= hi; ++t)
        if (match[(size_t) t] > match[(size_t) best]) best = t;
    if (match[(size_t) best] < match[(size_t) (best - 1)] || match[(size_t) best] < match[(size_t) (best + 1)]) return false;

    const Peak p = refine (best, n);
    if (p.clarity < minClarity) return false;
    result = p;
    return true;
}

void PitchTracker::analyse() noexcept
{
    Peak near, wide;
    const bool followed = track > 0.0f && follow (track, kKeep, near);
    const bool look = ! followed || doubt || ++sinceWide >= kWideEvery;
    bool found = false;

    if (look)
    {
        sinceWide = 0;
        found = searchAll (wide);
        // Speech usually resumes close to where it stopped; a short window notices that sooner
        if (! found && track == 0.0f && recent > 0.0f) found = follow (recent, kResume, wide);
    }

    const auto propose = [this] (const Peak& p)
    {
        agreed = candidate > 0.0f && isNear (p.period, candidate) ? agreed + 1 : 1;
        candidate = p.period;
    };

    // The further a reading is from what was sung a moment ago, the longer it has to hold before it is believed: voices
    // seldom leap an octave, but mistakes usually do, and a leap much wider than that is the mouth ringing
    const auto proof = [this] (float before)
    {
        const float leap = before > 0.0f && candidate > 0.0f ? std::max (candidate / before, before / candidate) : 1.0f;
        return leap > 2.6f ? 40 : leap > 1.7f ? 4 : 2;
    };

    if (followed)
    {
        track = near.period;
        misses = 0;
        now.clarity = near.clarity;

        // A different answer from the whole-range search has to repeat itself before it is believed
        doubt = look && found && ! isNear (wide.period, near.period) && wide.clarity > near.clarity - 0.05f;
        if (doubt) propose (wide);
        else if (look) agreed = 0;

        if (doubt && agreed >= std::max (4, proof (track)))
        {
            track = candidate;
            agreed = 0;
            doubt = false;
        }
    }
    else
    {
        doubt = false;
        if (found) propose (wide);
        else       agreed = 0;

        if (found && agreed >= proof (track > 0.0f ? track : recent))
        {
            track = candidate;
            now.clarity = wide.clarity;
            misses = 0;
        }
        else if (track > 0.0f && ++misses > kHang)
        {
            recent = track;
            track = 0.0f;
            now.clarity = 0.0f;
        }
    }

    if (track > 0.0f) sinceVoiced = 0;
    else if (++sinceVoiced > 250) recent = 0.0f;               // 0.75 s

    float e = 0.0f;
    const int n = (int) (0.012 * rate);
    for (int i = 1; i <= n; ++i)
    {
        const float v = ring[(size_t) ((written - i) & 4095)];
        e += v * v;
    }
    now.level = std::sqrt (e / (float) n);
    now.voiced = track > 0.0f;
    if (now.voiced) now.period = track * (float) factor;
}

} // namespace tw
