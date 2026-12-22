#include "ClockBridge.h"

ClockBridge::ClockBridge()
{
    ring.clear();
    for (auto& o : old) o.resize (chunk);
}

void ClockBridge::setInput (double sampleRate, int block)
{
    const juce::SpinLock::ScopedLockType lock (setup);
    rateIn = sampleRate;
    blockIn = block;
    configure();
}

void ClockBridge::setOutput (double sampleRate, int block)
{
    const juce::SpinLock::ScopedLockType lock (setup);
    rateOut = sampleRate;
    blockOut = block;
    configure();
}

void ClockBridge::configure()
{
    running = false;
    position = (double) written.load();                 // what is in the ring belongs to the old arrangement
    correction = 0.0;
    learned = 0.0;
    steady = false;
    if (rateIn <= 0.0 || rateOut <= 0.0) return;

    step = rateIn / rateOut;
    if (const double highest = juce::jmin (1.0, rateOut / rateIn); highest != cutoff) sinc.design (cutoff = highest);
    for (auto& s : scratch) s.resize ((size_t) (chunk * step * 1.01) + 2 * Sinc::half + 8);

    // Sound comes in lumps and leaves in lumps, so one of each has to be in hand, plus 3 ms for things running late
    wanted = target = blockOut * step + blockIn + Sinc::half + 0.003 * rateIn;
}

void ClockBridge::push (const float* left, const float* right, int numSamples, double now) noexcept
{
    auto at = written.load (std::memory_order_relaxed);
    while (numSamples > 0)
    {
        const int place = (int) (at & (size - 1)), n = juce::jmin (numSamples, size - place);
        juce::FloatVectorOperations::copy (ring.getWritePointer (0, place), left, n);
        juce::FloatVectorOperations::copy (ring.getWritePointer (1, place), right, n);
        left += n;
        right += n;
        at += n;
        numSamples -= n;
    }
    writtenAt.store (now, std::memory_order_release);
    written.store (at, std::memory_order_release);
}

/** At most `chunk` samples, starting at the given position in the microphone's sound. */
void ClockBridge::render (double from, float* left, float* right, int numSamples) noexcept
{
    if (numSamples <= 0) return;
    const double pace = step * (1.0 + correction);
    const auto first = (juce::int64) std::floor (from) + 1 - Sinc::half;
    const int count = juce::jmin ((int) scratch[0].size(), (int) ((juce::int64) std::floor (from + (numSamples - 1) * pace) + Sinc::half - first) + 1);

    float* const out[] = { left, right };
    for (int c = 0; c < 2; ++c)
    {
        const auto* source = ring.getReadPointer (c);
        auto* s = scratch[c].data();
        for (int i = 0; i < count; ++i) s[i] = source[(first + i) & (size - 1)];

        for (int i = 0; i < numSamples; ++i)
        {
            const double where = from + i * pace;
            const auto whole = (juce::int64) std::floor (where);
            out[c][i] = sinc.at (s + (whole - first), (float) (where - (double) whole));
        }
    }
}

void ClockBridge::pull (float* left, float* right, int numSamples, double now) noexcept
{
    juce::FloatVectorOperations::clear (left, numSamples);
    juce::FloatVectorOperations::clear (right, numSamples);

    const juce::SpinLock::ScopedTryLockType lock (setup);
    if (! lock.isLocked() || rateIn <= 0.0 || rateOut <= 0.0) return;

    // Sound arrives in lumps. Where the microphone is by now follows from when the last lump came, and it is that distance
    // which has to stay the same: the stock in the ring goes up and down all the time.
    juce::int64 count;
    double when;
    do { count = written.load (std::memory_order_acquire); when = writtenAt.load (std::memory_order_acquire); } while (count != written.load (std::memory_order_acquire));
    const auto newest = (double) count;
    const double microphone = newest + rateIn * juce::jlimit (0.0, 2.0 * blockIn / rateIn, now - when);

    if (! running)
    {
        if (microphone - position < target) { handed += numSamples * step; return; }
        position = microphone - target;
        average = nearly = target;
        age = 0.0;
        centred = 0;
        gain = 0.0f;
        running = true;
    }

    // Go to where it should be, blending over: far behind, because the loudspeaker paused or took its time to start, or a
    // little beside it, because the first calls came early or late. Look at that after one, two and four seconds.
    const double seconds = numSamples / rateOut, each = juce::jmin (1.0, seconds / 0.2);
    int blend = 0;
    const bool behind = microphone - position > target + 0.05 * rateIn || average > target + 0.008 * rateIn;
    if (behind || (centred < 3 && age > (double) (1 << centred)))
    {
        const double by = (behind ? microphone - position : average) - target;
        if (microphone - position < size - 4 * chunk)
        {
            blend = juce::jmin (chunk, numSamples);
            render (position, old[0].data(), old[1].data(), blend);
        }
        else gain = 0.0f;
        position += by;
        average = nearly = target;
        centred = behind ? 0 : centred + 1;
        if (behind) age = 0.0;
    }

    // Steer the pace to keep the distance: quickly at first, then ever more slowly, unless it is really off
    age += seconds;
    nearly += each * (microphone - position - nearly);
    average += each * (nearly - average);
    const double error = average - target, off = std::abs (error) / rateIn;
    const double pull = juce::jmax (0.02, juce::jmin (0.6, 4.0 / age), juce::jmin (0.6, 0.6 * juce::square (off / 0.003)));
    double pace = learned.load (std::memory_order_relaxed);
    if (off < 0.004) pace = juce::jlimit (-0.001, 0.001, pace + error * seconds * 0.375 * pull * pull / rateIn);
    correction = juce::jlimit (-0.004, 0.004, pace + error * pull / rateIn);
    learned.store (pace, std::memory_order_relaxed);
    waiting.store (average / rateIn, std::memory_order_relaxed);
    steady.store (off < 0.002 && centred == 3, std::memory_order_relaxed);
    moved.store (handed - position, std::memory_order_relaxed);
    handed += numSamples * step;

    // How much of this can be played with what has arrived?
    const double advance = step * (1.0 + correction);
    const int possible = (int) juce::jlimit (0.0, (double) numSamples, std::floor ((newest - position - Sinc::half - 1.0) / advance));

    for (int done = 0; done < possible;)
    {
        const int n = juce::jmin (chunk, possible - done);
        render (position, left + done, right + done, n);
        position += n * advance;
        done += n;
    }

    for (int i = 0; i < blend; ++i)
    {
        const float in = (float) (i + 1) / (float) blend;
        left[i]  = old[0][(size_t) i] + in * (left[i] - old[0][(size_t) i]);
        right[i] = old[1][(size_t) i] + in * (right[i] - old[1][(size_t) i]);
    }

    for (int i = 0; i < possible && gain < 1.0f; ++i)
    {
        gain = juce::jmin (1.0f, gain + 1.0f / fade);
        left[i] *= gain;
        right[i] *= gain;
    }

    if (possible < numSamples)
    {
        // Ran dry: fade out and collect some sound first. If that has happened lately as well, keep more in hand from now on.
        const int n = juce::jmin (fade, possible);
        for (int i = 0; i < n; ++i)
        {
            const float out = (float) (n - 1 - i) / (float) n;
            left[possible - n + i] *= out;
            right[possible - n + i] *= out;
        }
        running = false;
        steady = false;
        if (age < 30.0) wanted = target = juce::jmin (target + 0.004 * rateIn, 0.15 * rateIn + blockIn + blockOut * step);
        ranOut.fetch_add (1, std::memory_order_relaxed);
    }
}
