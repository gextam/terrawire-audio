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
    if (rateIn <= 0.0 || rateOut <= 0.0) return;

    step = rateIn / rateOut;
    if (const double wanted = juce::jmin (1.0, rateOut / rateIn); wanted != cutoff) sinc.design (cutoff = wanted);
    for (auto& s : scratch) s.resize ((size_t) (chunk * step * 1.01) + 2 * Sinc::half + 8);

    // Sound comes in lumps and leaves in lumps, so one of each has to be in hand, plus 3 ms for things running late
    target = blockOut * step + blockIn + Sinc::half + 0.003 * rateIn;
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
        if (microphone - position < target) return;
        position = microphone - target;
        average = target;
        gain = 0.0f;
        running = true;
    }

    // Far behind, because the loudspeaker paused or took its time to start: go to where it should be, blending over
    int blend = 0;
    if (microphone - position > target + 0.05 * rateIn || average > target + 0.008 * rateIn)
    {
        if (microphone - position < size - 4 * chunk)
        {
            blend = juce::jmin (chunk, numSamples);
            render (position, old[0].data(), old[1].data(), blend);
        }
        else gain = 0.0f;
        position = microphone - target;
        average = target;
    }

    // Steer the pace to keep the distance
    const double seconds = numSamples / rateOut;
    average += juce::jmin (1.0, seconds / 0.4) * (microphone - position - average);
    const double error = average - target;
    double steady = learned.load (std::memory_order_relaxed);
    if (std::abs (error) < 0.004 * rateIn) steady = juce::jlimit (-0.001, 0.001, steady + error * seconds * 0.09 / rateIn);
    correction = juce::jlimit (-0.004, 0.004, steady + error * 0.6 / rateIn);
    learned.store (steady, std::memory_order_relaxed);
    waiting.store (average / rateIn, std::memory_order_relaxed);

    // How much of this can be played with what has arrived?
    const double pace = step * (1.0 + correction);
    const int possible = (int) juce::jlimit (0.0, (double) numSamples, std::floor ((newest - position - Sinc::half - 1.0) / pace));

    for (int done = 0; done < possible;)
    {
        const int n = juce::jmin (chunk, possible - done);
        render (position, left + done, right + done, n);
        position += n * pace;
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
        // Ran dry: fade out, collect some sound first, and keep a little more in hand from now on
        const int n = juce::jmin (fade, possible);
        for (int i = 0; i < n; ++i)
        {
            const float out = (float) (n - 1 - i) / (float) n;
            left[possible - n + i] *= out;
            right[possible - n + i] *= out;
        }
        running = false;
        target = juce::jmin (target + 0.004 * rateIn, 0.15 * rateIn + blockIn + blockOut * step);
        ranOut.fetch_add (1, std::memory_order_relaxed);
    }
}
