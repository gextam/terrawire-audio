#include "PitchShifter.h"

namespace tw
{

void PitchShifter::prepare (double sampleRate)
{
    rate = sampleRate;
    Sinc::get();

    // 512 samples at 44.1 and 48 kHz, 1024 at twice that: long enough for a 71 Hz voice
    delay = 512 * std::max (1, (int) std::lround (sampleRate / 46000.0));
    stride = std::max (1, (int) std::lround (sampleRate / 46000.0));

    const int length = (int) (0.35 * sampleRate);
    left.prepare (length);
    right.prepare (length);
    guide.prepare (length);
    guideFilter.lowPass (sampleRate, 3500.0, 0.6);

    pulseMask = nextPowerOfTwo ((int) (0.2 * sampleRate)) - 1;
    pulses.assign ((size_t) pulseMask + 1, 0.0f);
    reset();
}

void PitchShifter::reset()
{
    left.reset();
    right.reset();
    guide.reset();
    guideFilter.reset();
    std::fill (pulses.begin(), pulses.end(), 0.0f);
    for (auto& g : grains) g.active = false;
    count = played = 0;
    newest = -1;
    centre = lastCentre = (double) -delay;
    lastVoiced = false;
    numMarks = 0;
    pulseNow = voicingNow = 0.0f;
    control = {};
    control.idle = 0.005 * rate;
}

//======================================================================================================================
// Marks: one per vibration, always at the same point of the waveform

double PitchShifter::loudestNear (double from, double to) const noexcept
{
    int64_t best = (int64_t) from;
    float top = -1.0f;
    for (int64_t i = (int64_t) from; i <= (int64_t) to; ++i)
    {
        const float v = std::abs (guide[i]);
        if (v > top) { top = v; best = i; }
    }
    return (double) best;
}

/** The point near `guess` where the waveform looks most like it did around `mark`. */
double PitchShifter::alignTo (double mark, double guess, double period) const noexcept
{
    const int half = (int) (0.5 * period), range = std::max (3, (int) (0.12 * period));
    const int64_t a = (int64_t) std::llround (mark), b = (int64_t) std::llround (guess);

    const auto likeness = [&] (int offset)
    {
        float xy = 0.0f, yy = 1.0e-12f, xx = 1.0e-12f;
        for (int k = -half; k <= half; k += stride)
        {
            const float x = guide[a + k], y = guide[b + offset + k];
            xy += x * y;
            xx += x * x;
            yy += y * y;
        }
        return xy / std::sqrt (xx * yy);
    };

    // Coarse steps first, then every sample around the winner
    const int step = std::max (1, (int) (period / 60.0));
    int best = 0;
    float top = likeness (0);
    for (int o = step; o <= range; o += step)
        for (int s : { -o, o })
        {
            const float v = likeness (s);
            if (v > top) { top = v; best = s; }
        }
    if (step > 1)
        for (int o = best - step + 1; o < best + step; ++o)
        {
            const float v = likeness (o);
            if (v > top) { top = v; best = o; }
        }
    if (top < 0.35f || std::abs (best) >= range) return guess;

    const float p = likeness (best - 1), q = likeness (best + 1), den = p - 2.0f * top + q;
    const float d = den < -1.0e-9f ? limit (0.5f * (p - q) / den, -0.5f, 0.5f) : 0.0f;
    return (double) (b + best) + (double) d + (mark - (double) a);
}

void PitchShifter::placeMarks() noexcept
{
    if (! control.voiced)
    {
        numMarks = 0;
        return;
    }

    const double T = control.period, end = (double) count;

    if (numMarks == 0)
        marks[numMarks++ % kMarks] = loudestNear (end - 1.7 * T, end - 0.7 * T);

    for (int guard = 0; guard < 8; ++guard)
    {
        const double last = marks[(numMarks - 1) % kMarks], guess = last + T;
        if (guess + 0.64 * T + 4.0 >= end) break;
        double m = alignTo (last, guess, T);

        // Ease the marks towards the loudest point of the vibration, too slowly to be heard as pitch
        const double peak = loudestNear (m - 0.3 * T, m + 0.3 * T);
        m += limit (0.03 * (peak - m), -0.0015 * T, 0.0015 * T);
        marks[numMarks++ % kMarks] = m;
    }
}

double PitchShifter::nearestMark (double t) const noexcept
{
    const double T = control.period, last = marks[(numMarks - 1) % kMarks];
    if (t >= last) return last + T * std::floor ((t - last) / T + 0.5);

    const int64_t oldest = std::max<int64_t> (0, numMarks - kMarks);
    double best = last;
    for (int64_t k = numMarks - 2; k >= oldest; --k)
    {
        const double m = marks[k % kMarks];
        if (std::abs (m - t) > std::abs (best - t)) return best;
        best = m;
    }
    return t < best - 0.5 * T ? best - T * std::floor ((best - t) / T + 0.5) : best;
}

//======================================================================================================================
// Grains

double PitchShifter::fadeIn() const noexcept
{
    return control.voiced && numMarks > 0 && lastVoiced ? control.period / control.formant : centre - lastCentre;
}

void PitchShifter::addPulse (double at, double spacing) noexcept
{
    const double fl = std::floor (at);
    float w[Sinc::taps];
    Sinc::get().weights ((float) (at - fl), w);
    const float g = (float) std::sqrt (spacing);
    for (int k = 0; k < Sinc::taps; ++k)
    {
        const int64_t i = (int64_t) fl - Sinc::before + k;
        if (i > played) pulses[(size_t) (i & pulseMask)] += g * w[k];
    }
}

void PitchShifter::startGrain (double now) noexcept
{
    const double room = delay - (Sinc::taps - Sinc::before);       // how far ahead of the output the input is known
    const bool voiced = control.voiced && numMarks > 0;

    Grain g;
    g.active = true;
    g.voiced = voiced;

    double spacing, up, down;

    if (voiced)
    {
        const double T = control.period;
        g.rate = control.formant;
        spacing = limit (control.outPeriod, 0.25 * T, 4.0 * T);

        if (! lastVoiced)
        {
            // Start of a note: begin exactly on a vibration, so that nothing jumps
            double m = nearestMark (centre);
            while (m < now + 0.45 * T) m += T;
            while (m - T > now + 0.45 * T) m -= T;
            centre = m;
        }

        g.in = nearestMark (centre);
        while (g.in - centre > 0.95 * room) g.in -= T;
        up = down = T / g.rate;
        g.gain = (float) std::sqrt (g.rate * spacing / T);
    }
    else
    {
        g.rate = control.breath;
        g.in = centre;
        spacing = control.idle;
        up = centre - lastCentre;
        down = spacing;
    }

    // The grain before this one fades out while this one fades in
    if ((! voiced || ! lastVoiced) && newest >= 0)
    {
        Grain& before = grains[newest];
        if (before.active && now - before.out < 2.0) before.fall = (float) (1.0 / std::max (8.0, centre - before.out));
    }

    // Never read what has not arrived yet: with extreme settings on a very deep voice the grain is shortened instead
    if (g.rate < 1.0f)      up = std::min (up, (centre - g.in + room) / (1.0 - g.rate));
    else if (g.rate > 1.0f) down = std::min (down, (centre - g.in + room) / (g.rate - 1.0));

    up = limit (up, 1.0, std::max (1.0, centre - now));
    g.out = centre;
    g.rise = (float) (1.0 / up);
    g.fall = (float) (1.0 / std::max (8.0, down));

    if (g.rate == 1.0f)
    {
        const double apart = g.in - g.out, whole = std::floor (apart);
        g.offset = (int64_t) whole;
        Sinc::get().weights ((float) (apart - whole), g.w);
    }

    int slot = 0;
    for (int k = 0; k < kGrains; ++k)
        if (! grains[k].active) { slot = k; break; }
    grains[slot] = g;
    newest = slot;

    addPulse (centre, spacing);
    lastCentre = centre;
    lastVoiced = voiced;
    centre += spacing;
}

void PitchShifter::process (float& l, float& r) noexcept
{
    const int64_t i = count++;
    left.write (i, l);
    right.write (i, r);
    guide.write (i, guideFilter.process (0.5f * (l + r)));
    played = i - delay;
    if ((i & 15) == 0) placeMarks();

    const double now = (double) played;
    for (int guard = 0; guard < 8 && now >= centre - fadeIn(); ++guard) startGrain (now);

    float yl = 0.0f, yr = 0.0f, total = 0.0f, pitched = 0.0f;

    for (auto& g : grains)
    {
        if (! g.active) continue;

        const double u = now - g.out;
        const float x = 1.0f + (float) (u < 0.0 ? u * g.rise : -u * g.fall);
        if (x <= 0.0f)
        {
            if (u >= 0.0) g.active = false;
            continue;
        }

        const float window = x * x * (3.0f - 2.0f * x);            // two of these, overlapping, add up to exactly 1
        int64_t from = played + g.offset - Sinc::before;
        float w[Sinc::taps];
        const float* weights = g.w;
        if (g.rate != 1.0f)
        {
            const double t = g.in + g.rate * u, whole = std::floor (t);
            from = (int64_t) whole - Sinc::before;
            Sinc::get().weights ((float) (t - whole), w);
            weights = w;
        }

        const float* a = left.run (from);
        const float* b = right.run (from);
        float sl = 0.0f, sr = 0.0f;
        for (int k = 0; k < Sinc::taps; ++k)
        {
            sl += weights[k] * a[k];
            sr += weights[k] * b[k];
        }

        const float amp = window * g.gain;
        yl += amp * sl;
        yr += amp * sr;
        total += window;
        if (g.voiced) pitched += window;
    }

    const size_t p = (size_t) (played & pulseMask);
    pulseNow = pulses[p];
    pulses[p] = 0.0f;
    if (total > 0.05f) voicingNow = pitched / total;

    l = yl;
    r = yr;
}

} // namespace tw
