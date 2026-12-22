#include "Glitch.h"

namespace tw
{

void Glitch::prepare (double sampleRate)
{
    rate = sampleRate;
    beatsPerSample = 2.0 / sampleRate;
    left.prepare ((int) (4.0 * sampleRate));
    right.prepare ((int) (4.0 * sampleRate));
    slideStep = (float) (1.0 / (0.0016 * sampleRate));
    reset();
}

void Glitch::reset()
{
    left.reset();
    right.reset();
    count = 0;
    lastStep = -1;
    position = 0.0;
    kind = Kind::none;
    outL = outR = fromL = fromR = slide = 0.0f;
    jumped = false;
}

void Glitch::setClock (double bpm, double beat, bool playing) noexcept
{
    beatsPerSample = limit (bpm > 0.0 ? bpm : 120.0, 40.0, 300.0) / 60.0 / rate;

    // Follow the song, but do not let rounding in the host's clock move the grid to and fro by a sample
    if (playing && std::abs (beat - position) > 0.001 * rate * beatsPerSample) position = std::max (0.0, beat);
}

/** The accident that covers a given sixteenth. Bars are laid out whole, so it does not matter where playback starts. */
Glitch::Step Glitch::lookUp (int64_t step, float amount) const noexcept
{
    const int64_t bar = step >> 4;
    const int wanted = (int) (step & 15);
    const float likely = amount > 0.0f ? 0.03f + 0.95f * std::pow (amount, 1.3f) : 0.0f;
    Random dice (Random ((uint64_t) bar * 0xd1342543de82ef95ull + 0x7e44a317ull).bits());

    for (int at = 0; at < 16;)
    {
        // Always throw the same dice for every step, so that turning the knob adds accidents without reshuffling them
        const uint64_t seed = dice.bits();
        Random r (seed);
        const float chance = r.unit(), size = r.unit(), which = r.unit();

        int length = 1;
        if (chance < likely)
        {
            const float longer = 0.15f + 0.55f * amount;
            if (size < longer * 0.35f && at % 4 == 0) length = 4;
            else if (size < longer && at % 2 == 0)    length = 2;

            if (wanted < at + length)
            {
                Step s;
                s.offset = wanted - at;
                s.length = length;
                s.seed = seed;
                s.kind = which < 0.42f ? Kind::stutter
                       : which < 0.54f ? Kind::chop
                       : which < 0.66f ? Kind::reverse
                       : which < 0.76f ? (length > 1 ? Kind::tapeStop : Kind::stutter)
                       : which < 0.88f ? Kind::crush
                       : which < 0.94f ? Kind::octaveUp : Kind::octaveDown;
                return s;
            }
        }
        else if (wanted == at) return {};

        for (int skipped = 1; skipped < length; ++skipped) dice.bits();
        at += length;
    }
    return {};
}

void Glitch::begin (const Step& s, float amount) noexcept
{
    const double step = 0.25 / beatsPerSample;                   // samples in a sixteenth
    Random r (s.seed ^ 0x5bd1e995u);

    kind = s.kind;
    start = count;
    age = 0;
    span = (int64_t) (step * s.length);
    head = (double) count;
    speed = bend = 1.0;
    holdCount = 0;
    gate = 1.0f;

    switch (kind)
    {
        case Kind::stutter:
        {
            static constexpr int parts[] = { 2, 3, 4, 6, 8, 12 };
            const int hardest = 2 + (int) std::lround (3.0f * amount);
            loop = std::max (step / parts[r.pick (hardest + 1)], 0.004 * rate);
            if (r.unit() < 0.35f * amount) bend = r.unit() < 0.5f ? 1.059463 : 0.943874;      // each repeat a semitone on
            break;
        }
        case Kind::chop:       loop = step / (2 + r.pick (3)); break;
        case Kind::reverse:    loop = (double) span; break;
        case Kind::octaveUp:   loop = step; head = (double) count - step; speed = 2.0; break;
        case Kind::octaveDown: speed = 0.5; break;
        case Kind::crush:
            hold = std::max (2, (int) std::lround (rate / 44100.0 * (6 + r.pick (8 + (int) (22.0f * amount)))));
            levels = std::exp2 (5.0f - 2.5f * amount * r.unit());
            break;
        default: break;
    }
}

float Glitch::readAt (const History& h, double t) const noexcept
{
    const double fl = std::floor (t);
    const float f = (float) (t - fl);
    const int64_t i = (int64_t) fl;
    const float a = h[i - 1], b = h[i], c = h[i + 1], d = h[i + 2];
    return b + 0.5f * f * (c - a + f * (2.0f * a - 5.0f * b + 4.0f * c - d + f * (3.0f * (b - c) + d - a)));
}

void Glitch::render (float liveL, float liveR, float& l, float& r) noexcept
{
    const double t = (double) age;
    const double newest = (double) count - 3.0;                  // reading needs two samples beyond the position

    switch (kind)
    {
        case Kind::stutter:
        {
            // The first pass is live; after that the same slice comes round again
            const double turn = std::floor (t / loop), phase = t - turn * loop;
            if (turn > 0.0 && phase < 1.0) jumped = true;
            const double pitch = bend == 1.0 ? 1.0 : std::pow (bend, turn);
            const double at = (double) start + std::fmod (phase * pitch, loop);
            if (turn == 0.0) { l = liveL; r = liveR; }
            else             { l = readAt (left, std::min (at, newest)); r = readAt (right, std::min (at, newest)); }
            break;
        }
        case Kind::chop:
        {
            const double phase = std::fmod (t, loop) / loop;
            const float open = phase < 0.5 ? 1.0f : 0.0f;
            gate += (open - gate) * (float) std::min (1.0, 700.0 / rate);
            l = liveL * gate;
            r = liveR * gate;
            break;
        }
        case Kind::reverse:
            l = readAt (left, (double) start - 3.0 - t);
            r = readAt (right, (double) start - 3.0 - t);
            break;

        case Kind::tapeStop:
        {
            const double left01 = std::max (0.0, 1.0 - t / (double) span);
            head += std::pow (left01, 1.4);
            const float fade = smoothstep (0.0f, 0.12f, (float) left01);
            l = fade * readAt (left, std::min (head, newest));
            r = fade * readAt (right, std::min (head, newest));
            break;
        }
        case Kind::crush:
            if (--holdCount <= 0)
            {
                holdCount = hold;
                // Rounding in steps that shrink with the level keeps quiet words from vanishing
                const float size = std::max (0.02f, std::max (std::abs (liveL), std::abs (liveR)));
                const float scale = levels / std::exp2 (std::ceil (std::log2 (size)));
                crushL = std::round (liveL * scale) / scale;
                crushR = std::round (liveR * scale) / scale;
            }
            l = crushL;
            r = crushR;
            break;

        case Kind::octaveUp:
        case Kind::octaveDown:
        {
            if (kind == Kind::octaveUp && head > newest) { head -= loop; jumped = true; }
            l = readAt (left, std::min (head, newest));
            r = readAt (right, std::min (head, newest));
            head += speed;
            break;
        }
        default:
            l = liveL;
            r = liveR;
            break;
    }
}

void Glitch::process (float& l, float& r, float amount) noexcept
{
    left.write (count, l);
    right.write (count, r);
    ++count;

    const int64_t step = (int64_t) std::floor (position * 4.0);
    position += beatsPerSample;

    if (step != lastStep)
    {
        lastStep = step;
        const Kind before = kind;
        const Step s = amount > 0.0f ? lookUp (step, amount) : Step{};

        if (s.kind == Kind::none)       { if (before != Kind::none) { stop(); jumped = true; } }
        else if (s.offset == 0)         { begin (s, amount); jumped = true; }
        else if (before != s.kind)      { stop(); jumped = true; }          // joined half way through: wait for the next one
    }

    if (amount <= 0.0f && kind != Kind::none) { stop(); jumped = true; }

    if (kind == Kind::none && slide <= 0.0f && ! jumped)
    {
        outL = l;
        outR = r;
        return;
    }

    float yl = l, yr = r;
    if (kind != Kind::none)
    {
        render (l, r, yl, yr);
        ++age;
    }

    if (jumped)
    {
        jumped = false;
        fromL = outL;
        fromR = outR;
        slide = 1.0f;
    }

    if (slide > 0.0f)
    {
        const float share = slide * slide * (3.0f - 2.0f * slide);
        yl += share * (fromL - yl);
        yr += share * (fromR - yr);
        slide -= slideStep;
    }

    l = outL = yl;
    r = outR = yr;
}

} // namespace tw
