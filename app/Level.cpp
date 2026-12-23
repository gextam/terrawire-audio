#include "Level.h"

static constexpr float typical = 0.6f;                  // a voice is as loud as it is for all but the loudest four tenths of the time
static constexpr float wanted = -15.0f;                 // LUFS: that of a voice which comes to -16 as a whole, like most speech online
static constexpr float most = 40.0f;                    // dB
static constexpr float loudest = 0.1f;                  // -10 dB: the power that a voice may reach for longer than a moment, as the ear weighs it
static constexpr float highest = 0.89f;                 // -1 dB: what a single wave may reach

void Level::prepare (double sampleRate, float startWith)
{
    rate = sampleRate;

    // The two filters of ITU-R BS.1770, the usual way to measure loudness
    shelf.highShelf (rate, 1499.2, 3.99984);
    cut.highPass (rate, 38.135, 0.50033);
    shelf.reset();
    cut.reset();

    piece = (int) (0.1 * rate);
    hold = (int) (0.01 * rate);
    quick = (float) (1.0 - std::exp (-1.0 / (0.05 * rate)));
    slow = (float) (1.0 - std::exp (-1.0 / (0.25 * rate)));
    ease = (float) std::pow (10.0, -1.5 / rate);        // 15 dB a second
    fall = (float) std::exp (-1.0 / (0.1 * rate));
    power = spoken = mean = lasting = peak = peakBefore = top = pressure = 0.0f;
    filled = ticks = 0;
    moving = false;

    // What was right the last time counts like two seconds of voice
    const bool known = startWith >= 0.0f;
    const float start = tw::limit (startWith, 0.0f, most);
    louder = goal = start > 0.0f ? tw::dbToGain (start) : 1.0f;
    step = 1.0f;
    count = known ? latest : 0;
    unsure = known ? 0 : 30;
    usual = own = known ? wanted - start : -100.0f;
    std::fill (past, past + count, usual);
    shown = start;
    learnt = known ? start : -1.0f;
}

void Level::process (float* sound, int numSamples, float voice) noexcept
{
    for (int i = 0; i < numSamples; ++i)
    {
        const float x = sound[i], heard = cut.process (shelf.process (x + 1.0e-12f)), p = heard * heard;       // never quite zero: that is slow
        power += p;
        spoken += voice;
        if (++filled == piece)
        {
            // Both sides of the headphones get the same, hence the 2
            const float loudness = 10.0f * std::log10 (2.0f * power / (float) piece + 1.0e-12f) - 0.691f;
            moving = spoken > 0.5f * (float) piece && loudness > -70.0f;
            if (moving) judge (loudness);
            power = spoken = 0.0f;
            filled = 0;
        }
        if (moving && louder != goal) louder = step > 1.0f ? std::min (goal, louder * step) : std::max (goal, louder * step);

        mean += quick * (p - mean);
        lasting = std::max (mean, ease * lasting);
        peak = std::max (peak, std::abs (x));
        top = std::max (std::max (peak, peakBefore), fall * top + 1.0e-20f);
        if (++ticks == hold) { peakBefore = peak; peak = 0.0f; ticks = 0; }

        float g = louder;
        if (g * g * lasting > loudest) g = std::sqrt (loudest / lasting);
        if (g * top > highest) g = highest / top;
        sound[i] = std::max (1.0f, g) * x;
        pressure += slow * (std::min (1.2f, g * g * mean / loudest) - pressure);
    }
    shown = 20.0f * std::log10 (louder);
}

/** Another tenth of a second of voice. */
void Level::judge (float loudness) noexcept
{
    if (count == memory) std::copy (past + 1, past + count--, past);
    past[count++] = loudness;
    if (unsure > 0) --unsure;
    if (count < 4) return;

    // How loud are the last n, for all but the loudest of them?
    const auto among = [this] (int n, float share)
    {
        float sorted[memory];
        std::copy (past + count - n, past + count, sorted);
        const int place = std::min (n - 1, (int) (share * (float) n));
        std::nth_element (sorted, sorted + place, sorted + n);
        return sorted[place];
    };
    usual = among (count, typical);
    float down = 5.0f;                                  // dB a second
    if (own > usual + 9.0f && among (4, 0.5f) > own - 3.0f)
    {
        // The voice from before is back, so what was right for it is right again
        count = latest;
        std::fill (past, past + count, own);
        usual = own;
        down = 60.0f;
    }
    else if (count > latest && among (latest, 0.35f) > usual + 6.0f)
    {
        // Something much louder that lasts: somebody else, or closer. What was before does not count any more.
        std::copy (past + count - latest, past + count, past);
        count = latest;
        usual = among (count, typical);
    }

    const float needed = tw::limit (wanted - usual, 0.0f, most), off = needed - 20.0f * std::log10 (louder);
    if (unsure > 0) go (needed, 20.0f);
    else if (louder != goal || std::abs (off) > 2.5f) go (needed, (off > 0.0f ? 2.0f : down) + 0.4f * std::abs (off));

    own = unsure > 0 ? usual : std::max (usual, own - 1.0f / 150.0f);
    if (unsure == 0) learnt = tw::limit (wanted - own, 0.0f, most);
}

/** Sets out for another gain, by so many dB a second. */
void Level::go (float dB, float speed) noexcept
{
    goal = dB > 0.0f ? tw::dbToGain (dB) : 1.0f;
    step = tw::dbToGain ((goal > louder ? speed : -speed) / (float) rate);
}
