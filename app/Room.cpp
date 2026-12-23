#include "Room.h"

#include <algorithm>
#include <cmath>

namespace room
{

static constexpr double pi = 3.14159265358979323846;
static double square (double v) noexcept                { return v * v; }

void Spectra::prepare (int count, int numLines)
{
    lines = numLines;
    re.assign ((size_t) (count * lines), 0.0f);
    im.assign ((size_t) (count * lines), 0.0f);
}

void Spectra::clear() noexcept
{
    std::fill (re.begin(), re.end(), 0.0f);
    std::fill (im.begin(), im.end(), 0.0f);
}

/** Turns step by step, which is much quicker than asking for every sine. */
struct Turning
{
    explicit Turning (double angle) : stepC (std::cos (angle)), stepS (std::sin (angle)) {}
    void next() noexcept                                { const double t = c * stepC - s * stepS; s = s * stepC + c * stepS; c = t; }

    const double stepC, stepS;
    double c = 1.0, s = 0.0;
};

//======================================================================================================================
void Survey::prepare (double rate, int blockSize, bool clocksDiffer)
{
    B = blockSize;
    drifts = clocksDiffer;
    const int size = 64 * B, lines = size / 2 + 1;
    fourier = Fourier (size);
    for (auto* v : { &xr, &xi, &ar, &ai, &br, &bi, &noise }) v->assign ((size_t) lines, 0.0f);
    for (int k = 0; k < most; ++k) re[k] = im[k] = ar;
    for (auto* v : { &pattern, &answer, &scratch }) v->assign ((size_t) size, 0.0f);
    unsure.assign ((size_t) (B + 1), 0.0f);
    wide.assign ((size_t) size + 256, 0.0f);
    sinc.design (1.0);
    low = (int) (150.0 / rate * size);
    high = (int) (12000.0 / rate * size);

    // Every frequency once, softer towards the high notes, each starting anywhere
    uint64_t dice = 1;
    double sum = 0.0;
    for (int f = 1; f < lines - 1; ++f)
    {
        const double hz = f * rate / size, edge = std::min (1.0, hz / 90.0) * std::min (1.0, std::max (0.0, (20000.0 - hz) / 3000.0));
        dice = dice * 6364136223846793005ull + 1442695040888963407ull;
        const double turn = 2.0 * pi * (double) (dice >> 32) / 4294967296.0, level = edge * edge / std::sqrt (hz + 60.0);
        xr[(size_t) f] = (float) (level * std::cos (turn));
        xi[(size_t) f] = (float) (level * std::sin (turn));
        sum += 2.0 * level * level;
    }
    const float scale = (float) (size / std::sqrt (sum));
    for (auto* v : { &xr, &xi })
        for (auto& x : *v) x *= scale;
    fourier.backward (xr.data(), xi.data(), pattern.data());
    begin();
}

int Survey::take (const Tape& loudspeaker, const Tape& microphone, const Moves& moves, int64_t from) noexcept
{
    const int size = period();
    if (takes == 0)
    {
        loudspeaker.read (from, scratch.data(), size);
        fourier.forward (scratch.data(), xr.data(), xi.data());
        lateSum = lateWeight = 0.0;
        inLine = 0;
        extra = moves.at (from + size / 2);
    }
    if (! drifts) microphone.read (from, scratch.data(), size);
    else
    {
        // Undo what we did ourselves meanwhile, so that only the clocks' part is left
        constexpr int side = 96;
        microphone.read (from - side, wide.data(), (int) wide.size());
        for (int i = 0; i < size; ++i)
        {
            const double where = side + i + std::min (60.0, std::max (-60.0, moves.at (from + i) - extra)), whole = std::floor (where);
            scratch[(size_t) i] = sinc.at (wide.data() + (std::ptrdiff_t) whole, (float) (where - whole));
        }
    }
    fourier.forward (scratch.data(), re[takes].data(), im[takes].data());
    middle = from + size / 2;
    if (takes > 0) compare (takes);
    return ++takes;
}

/** How much later is this repetition than the one before? And how much do they differ otherwise? */
void Survey::compare (int now) noexcept
{
    const float* const wr = re[now - 1].data();
    const float* const wi = im[now - 1].data();
    const float* const cr = re[now].data();
    const float* const ci = im[now].data();
    const int lines = period() / 2 + 1;
    const double w = pi / (lines - 1);
    double late = 0.0, hold = 1.0;
    std::fill (noise.begin(), noise.end(), 1.0f);
    for (int round = 0; round < 5; ++round)
    {
        if (drifts)
        {
            // Low frequencies first: the high ones could be a whole wave off
            const int top = round < 2 ? lines / 8 : round < 3 ? lines / 4 : lines * 3 / 4;
            double pull = 0.0;
            hold = 1.0e-30;
            Turning turn (w * late);
            for (int f = 1; f < top; ++f)
            {
                turn.next();
                const double r = wr[f] * turn.c + wi[f] * turn.s, i = wi[f] * turn.c - wr[f] * turn.s, each = w * f / noise[(size_t) f];     // the earlier one, as it would be by now
                pull += each * (r * ci[f] - i * cr[f]);
                hold += each * w * f * (r * r + i * i);
            }
            late -= pull / hold;
        }

        // Whatever else is different is noise. Average it over the neighbours.
        constexpr int side = 16;
        double sum = 0.0;
        Turning turn (w * late);
        for (int f = 0; f < lines + side; ++f)
        {
            scratch[(size_t) f] = f >= lines ? 0.0f : 0.5f * (float) (square (cr[f] - (wr[f] * turn.c + wi[f] * turn.s)) + square (ci[f] - (wi[f] * turn.c - wr[f] * turn.s)));
            sum += scratch[(size_t) f] - (f > 2 * side ? scratch[(size_t) (f - 2 * side - 1)] : 0.0f);
            if (f >= side) noise[(size_t) (f - side)] = (float) std::max (0.0, sum / (2 * side + 1)) + 1.0e-9f;
            turn.next();
        }
        if (! drifts) return;
    }
    lateSum += hold * late;
    lateWeight += hold;
}

void Survey::judge (int soonest) noexcept
{
    const int size = period(), lines = size / 2 + 1;
    speed = 0.0;
    speedDoubt = square (60.0e-6);                      // two clocks may well differ by 60 millionths
    if (takes > 1 && drifts)
    {
        const double late = lateSum / lateWeight;
        speed = late / size;
        speedDoubt = 1.0 / lateWeight / square (size) + square (0.3e-6);
        for (int k = 0; k < takes - 1; ++k)             // all of them as they would be by now
        {
            Turning turn (pi / (lines - 1) * late * (takes - 1 - std::max (k, inLine - 1)));
            for (int f = 0; f < lines; ++f, turn.next())
            {
                const auto i = (size_t) f;
                const float r = (float) (re[k][i] * turn.c + im[k][i] * turn.s);
                im[k][i] = (float) (im[k][i] * turn.c - re[k][i] * turn.s);
                re[k][i] = r;
            }
        }
        inLine = takes;
    }

    // The middle one of all repetitions, and how far the others are from it
    if (takes < 2)
    {
        ar = re[0];
        ai = im[0];
        std::fill (noise.begin(), noise.end(), 0.0f);
    }
    else
    {
        float v[most], spread = 0.0f;
        const auto middleOf = [&] (const Numbers (&from)[most], size_t f)
        {
            for (int k = 0; k < takes; ++k) v[k] = from[k][f];
            std::sort (v, v + takes);
            const float m = 0.5f * (v[(takes - 1) / 2] + v[takes / 2]);
            if (takes > 2)
            {
                for (int k = 0; k < takes; ++k) v[k] = std::abs (v[k] - m);
                std::sort (v, v + takes);
                spread += 2.2f * v[takes / 2] * v[takes / 2] * 1.6f / (float) takes;
            }
            return m;
        };
        for (size_t f = 0; f < (size_t) lines; ++f)
        {
            spread = 0.0f;
            ar[f] = middleOf (re, f);
            ai[f] = middleOf (im, f);
            noise[f] = takes > 2 ? spread : 0.5f * noise[f];                    // now of the result, no longer of each
        }
        if (takes > 2)
        {
            double sum = 0.0;
            constexpr int side = 16;
            std::copy (noise.begin(), noise.end(), scratch.begin());
            for (int f = 0; f < lines + side; ++f)
            {
                sum += (f < lines ? scratch[(size_t) f] : 0.0f) - (f > 2 * side ? scratch[(size_t) (f - 2 * side - 1)] : 0.0f);
                if (f >= side) noise[(size_t) (f - side)] = (float) std::max (0.0, sum / (2 * side + 1)) + 1.0e-9f;
            }
        }
    }

    float loudest = 0.0f;
    for (size_t f = 0; f < (size_t) lines; ++f) loudest = std::max (loudest, xr[f] * xr[f] + xi[f] * xi[f]);
    const auto sent = [&] (size_t f) { return xr[f] * xr[f] + xi[f] * xi[f] + 2.0e-5f * loudest + 1.0e-20f; };
    double all = 0.0, error = 0.0, left = 0.0;
    for (size_t f = 0; f < (size_t) lines; ++f)
    {
        // Where the noise wins, it says nothing about the room
        const float x = sent (f), heard = ar[f] * ar[f] + ai[f] * ai[f], sure = std::max (0.0f, heard - noise[f]) / (heard + 1.0e-20f);
        if ((int) f >= low && (int) f < high)
        {
            all += heard / x;
            error += noise[f] / x;
        }
        left += sure * sure * noise[f] / x;
        const float r = sure / x * (ar[f] * xr[f] + ai[f] * xi[f]);
        ai[f] = sure / x * (ai[f] * xr[f] - ar[f] * xi[f]);
        ar[f] = r;
    }
    fourier.backward (ar.data(), ai.data(), answer.data());
    for (int f = 0; f <= B; ++f)
    {
        const auto k = (size_t) (f * ((lines - 1) / B));
        unsure[(size_t) f] = noise[k] / sent (k) * (float) B / (float) size;
    }

    // Part of the answer is chance. The quietest stretch, just before the echo, says how large chance is: its middle value.
    const int stretch = size / 16;
    float chance = 1.0e30f, peak = 0.0f;
    const auto strength = [this] (int i) { return answer[(size_t) i] * answer[(size_t) i]; };
    for (int i = 0; i < size; ++i) scratch[(size_t) i] = strength (i);
    for (auto from = scratch.begin(); from != scratch.end(); from += stretch)
    {
        std::nth_element (from, from + stretch / 2, from + stretch);
        chance = std::min (chance, from[stretch / 2] / 0.455f);
    }
    chance = std::max (chance, (float) (2.0 * left / square (size)));           // unless the noise we know about says more
    for (int i = soonest; i < size; ++i) peak = std::max (peak, strength (i));
    audible = peak > 30.0f * chance;
    arrival = soonest;
    if (audible)
        while (strength (arrival) < std::max (25.0f * chance, 0.03f * peak)) ++arrival;
    arrival = std::max (soonest, arrival - B / 4);      // the filters in the devices ring a little before the sound itself
    clarity = (float) ((all - error) / (error + 1.0e-20));

    const int length = std::min (size / 8, size - arrival);
    std::fill (scratch.begin(), scratch.end(), 0.0f);
    std::copy (answer.begin() + arrival, answer.begin() + arrival + length, scratch.begin());
    fourier.forward (scratch.data(), ar.data(), ai.data());
    loudness = 0.0f;
    for (int f = low; f < high; ++f) loudness = std::max (loudness, ar[(size_t) f] * ar[(size_t) f] + ai[(size_t) f] * ai[(size_t) f]);
    blur = 9.0f * chance * (float) length;              // the largest of thousands of random values is that much above their average
    if (audible) loudness = std::max (0.0f, loudness - chance * (float) length);
}

double Survey::skipped (const Tape& expected, const Tape& microphone, int64_t end) noexcept
{
    const int size = period(), lines = size / 2 + 1, piece = size / 2, reach = size * 5 / 128 - size / 512;
    const auto look = [&] (const Tape& tape, Numbers& r, Numbers& i)
    {
        std::fill (scratch.begin(), scratch.end(), 0.0f);
        tape.read (end - piece, scratch.data(), piece);
        for (int k = 0; k < piece; ++k) scratch[(size_t) k] *= (float) (0.5 - 0.5 * std::cos (2.0 * pi * k / piece));
        fourier.forward (scratch.data(), r.data(), i.data());
    };
    look (expected, br, bi);
    look (microphone, ar, ai);
    for (size_t f = 0; f < (size_t) lines; ++f)
    {
        // Every frequency has nearly the same say, or else the loudest note would decide alone
        const float r = ar[f] * br[f] + ai[f] * bi[f], i = ai[f] * br[f] - ar[f] * bi[f], even = (int) f < low || (int) f > high ? 0.0f : std::pow (r * r + i * i + 1.0e-20f, -0.42f);
        ar[f] = even * r;
        ai[f] = even * i;
    }
    fourier.backward (ar.data(), ai.data(), scratch.data());
    const auto likeness = [&] (int lag) { return scratch[(size_t) (lag + size) & (scratch.size() - 1)]; };
    int best = 0;
    double sum = 0.0;
    for (int lag = -4 * reach; lag <= 4 * reach; ++lag) sum += square (likeness (lag));
    for (int lag = -reach; lag <= reach; ++lag)
        if (std::abs (lag) > 2 && likeness (lag) > likeness (best == 0 ? size / 2 : best)) best = lag;
    if (best == 0 || likeness (best) < 6.0 * std::sqrt (sum / (8 * reach + 1)) || likeness (best) < 1.5f * likeness (0)) return 0.0;
    const double before = likeness (best - 1), at = likeness (best), after = likeness (best + 1);
    return best + 0.5 * (before - after) / (before - 2.0 * at + after);
}

//======================================================================================================================
void Room::prepare (double rate, int blockSize, bool clocksDiffer)
{
    B = blockSize;
    K = B + 1;
    P = (int) std::ceil (0.22 * rate / B);
    drifts = clocksDiffer;
    blocksPerSecond = rate / B;
    fourier = Fourier (2 * B);
    sinc.design (1.0);
    x.prepare (P, K);
    h.prepare (P, K);
    doubt.assign ((size_t) (P * K), 0.0f);
    for (auto* v : { &yr, &yi, &er, &ei, &dr, &di, &others, &wrong }) v->assign ((size_t) K, 0.0f);
    for (auto* v : { &window, &work }) v->assign ((size_t) (2 * B), 0.0f);
    share.assign ((size_t) B, 0.0f);
    scratch.assign ((size_t) B + 2 * Sinc::half + 16, 0.0f);
}

void Room::begin (const Tape& sent, const Moves& moves, int64_t at, const Survey& survey) noexcept
{
    start = survey.arrival;
    speed = drifts ? survey.speed * B : 0.0;
    extraThen = survey.extra;
    float all = 0.0f;
    for (int p = 0; p < P; ++p)
    {
        for (int i = 0; i < B; ++i) work[(size_t) i] = p * B + i < survey.period() - start ? survey.click (start + p * B + i) : 0.0f;
        std::fill (work.begin() + B, work.end(), 0.0f);
        fourier.forward (work.data(), h.r (p), h.i (p));
        for (int f = 0; f < K; ++f) all += (float) (square (h.r (p)[f]) + square (h.i (p)[f]));
    }
    for (int p = 0; p < P; ++p)
        for (int f = 0; f < K; ++f)
            doubt[(size_t) (p * K + f)] = survey.doubt (f) + 0.001f * ((float) (square (h.r (p)[f]) + square (h.i (p)[f])) + 0.05f * all / (float) (P * K));
    std::fill (others.begin(), others.end(), 1.0e-4f);
    unsure[0] = 0.01;
    unsure[1] = 0.0;
    unsure[2] = survey.speedDoubt * square (B);
    levelUnsure = 0.0;

    // What is on its way already
    late = speed * (double) (at - (P + 1) * B - survey.middle) / B;
    lateNow = late + moves.at (at - (P + 1) * B) - extraThen;
    newest = 0;
    for (int p = P + 1; p > 0; --p)
    {
        hear (sent, moves, at - p * B);
        late += speed;
    }
}

/** The loudspeaker's sound that arrives in these B samples. */
void Room::hear (const Tape& sent, const Moves& moves, int64_t at) noexcept
{
    std::copy (window.begin() + B, window.end(), window.begin());
    if (! drifts) sent.read (at - start, window.data() + B, B);
    else
    {
        const double before = lateNow;
        lateNow = late + moves.at (at) - extraThen;
        const double change = std::abs (lateNow - before) > 4.0 ? 0.0 : lateNow - before, step = 1.0 - change / B;      // or it was a jump, not a drift
        double where = (double) (at - start) - lateNow + change;
        const auto from = (int64_t) std::floor (where) + 1 - Sinc::half;
        sent.read (from, scratch.data(), (int) scratch.size());
        for (int i = 0; i < B; ++i, where += step)
        {
            const auto whole = (int64_t) std::floor (where);
            window[(size_t) (B + i)] = sinc.at (scratch.data() + (whole - from), (float) (where - (double) whole));
        }
    }
    newest = (newest + P - 1) % P;
    fourier.forward (window.data(), x.r (newest), x.i (newest));
}

const float* Room::predict (const Tape& sent, const Moves& moves, int64_t at) noexcept
{
    hear (sent, moves, at);
    std::fill (yr.begin(), yr.end(), 0.0f);
    std::fill (yi.begin(), yi.end(), 0.0f);
    for (int p = 0; p < P; ++p)
    {
        const float* __restrict ar = x.r ((newest + p) % P);
        const float* __restrict ai = x.i ((newest + p) % P);
        const float* __restrict hr = h.r (p);
        const float* __restrict hi = h.i (p);
        float* __restrict sr = yr.data();
        float* __restrict si = yi.data();
        for (int f = 0; f < K; ++f)
        {
            sr[f] += ar[f] * hr[f] - ai[f] * hi[f];
            si[f] += ar[f] * hi[f] + ai[f] * hr[f];
        }
    }
    fourier.backward (yr.data(), yi.data(), work.data());
    std::copy (work.begin() + B, work.end(), share.begin());
    return share.data();
}

void Room::learn (const float* rest) noexcept
{
    std::fill (work.begin(), work.begin() + B, 0.0f);
    std::copy (rest, rest + B, work.begin() + B);
    fourier.forward (work.data(), er.data(), ei.data());

    const float* __restrict e = er.data();
    const float* __restrict g = ei.data();
    float* __restrict o = others.data();
    float* __restrict w = wrong.data();
    for (int f = 0; f < K; ++f) o[f] += 0.2f * (e[f] * e[f] + g[f] * g[f] - o[f]);
    std::fill (wrong.begin(), wrong.end(), 0.0f);
    for (int p = 0; p < P; ++p)
    {
        const float* __restrict ar = x.r ((newest + p) % P);
        const float* __restrict ai = x.i ((newest + p) % P);
        const float* __restrict v = doubt.data() + p * K;
        for (int f = 0; f < K; ++f) w[f] += 0.5f * v[f] * (ar[f] * ar[f] + ai[f] * ai[f]);
    }

    constexpr float stay = 0.99994f, lose = 1.0f - stay, care = 50.0f;         // no hurry: nearly all of what is left is the voice
    for (int p = 0; p < P; ++p)
    {
        const float* __restrict ar = x.r ((newest + p) % P);
        const float* __restrict ai = x.i ((newest + p) % P);
        float* __restrict v = doubt.data() + p * K;
        float* __restrict hr = h.r (p);
        float* __restrict hi = h.i (p);
        for (int f = 0; f < K; ++f)
        {
            const float move = v[f] / (w[f] + care * o[f] + 1.0e-9f);
            hr[f] += move * (ar[f] * e[f] + ai[f] * g[f]);
            hi[f] += move * (ar[f] * g[f] - ai[f] * e[f]);
            v[f] = stay * (1.0f - 0.5f * move * (ar[f] * ar[f] + ai[f] * ai[f])) * v[f] + lose * (hr[f] * hr[f] + hi[f] * hi[f]);
        }
        // A piece of the echo is B samples long, not more
        fourier.backward (hr, hi, work.data());
        std::fill (work.begin() + B, work.end(), 0.0f);
        fourier.forward (work.data(), hr, hi);
    }
}

/** How much of dr, di there is in what was left. Each frequency counts for more the less else there is in it. */
Room::Match Room::compare() const noexcept
{
    double both = 0.0, own = 0.0;
    for (size_t f = 1; f < (size_t) K; ++f)
    {
        const float w = 1.0f / (others[f] + 1.0e-9f);
        both += w * (er[f] * dr[f] + ei[f] * di[f]);
        own += w * (dr[f] * dr[f] + di[f] * di[f]);
    }
    return own > 1.0e-6 ? Match { both / own, own } : Match {};
}

void Room::follow() noexcept
{
    constexpr double caution = 20.0;
    std::fill (work.begin(), work.begin() + B, 0.0f);
    std::copy (share.begin(), share.end(), work.begin() + B);
    fourier.forward (work.data(), dr.data(), di.data());
    levelUnsure += 0.0015 / blocksPerSecond;
    if (const auto level = compare(); level.weight > 0.0)
    {
        const double k = levelUnsure / (levelUnsure + caution / level.weight), by = k * level.value;
        levelUnsure *= 1.0 - k;
        if (std::abs (by) > 1.0e-4)
        {
            const float scale = (float) std::min (1.2, std::max (0.8, 1.0 + by));
            for (auto* part : { &h.re, &h.im })
                for (auto& v : *part) v *= scale;
            for (auto& v : doubt) v *= scale * scale;
        }
    }
    if (! drifts) return;

    // What it would add to the sound if the echo came a sample later
    work[(size_t) B] = work[(size_t) (2 * B - 1)] = 0.0f;
    for (int i = 1; i < B - 1; ++i) work[(size_t) (B + i)] = 0.5f * (share[(size_t) (i - 1)] - share[(size_t) (i + 1)]);
    fourier.forward (work.data(), dr.data(), di.data());
    unsure[0] += 2.0 * unsure[1] + unsure[2] + 0.1 / blocksPerSecond;
    unsure[1] += unsure[2];
    unsure[2] += square (5.0e-6 * B) / blocksPerSecond;                         // how fast it gets later may change by 5 millionths in a second
    if (const auto delay = compare(); delay.weight > 0.0)
    {
        const double all = unsure[0] + caution / delay.weight, a = unsure[0] / all, b = unsure[1] / all;
        late += a * delay.value;
        speed += b * delay.value;
        unsure[2] -= b * unsure[1];
        unsure[1] *= 1.0 - a;
        unsure[0] *= 1.0 - a;
    }
    speed = std::min (200.0e-6 * B, std::max (-200.0e-6 * B, speed));
    late += speed;
}

//======================================================================================================================
void Guard::prepare (double rate, int blockSize)
{
    B = blockSize;
    size = 8 * B;
    fourier = Fourier (size);
    ear.assign ((size_t) size, 0.0f);
    view = bell = ear;
    re.assign ((size_t) fourier.lines(), 0.0f);
    im = power = re;
    for (int i = 0; i < size; ++i) bell[(size_t) i] = (float) ((0.5 - 0.5 * std::cos (2.0 * pi * i / size)) * 4.0 / size);
    width = rate / size;
    hop = 2.0 * B / rate;
    reset();
}

void Guard::reset() noexcept
{
    std::fill (ear.begin(), ear.end(), 0.0f);
    down = top = events = lately = 0.0f;
    pure = loudest = {};
    blocks = trial = truce = tries = rest = 0;
    calm = alarm = 1000.0;
    blast = 0.0;
    full = chase = false;
}

void Guard::listen (const float* sound, bool canHearLoudspeaker, float louder) noexcept
{
    echoes = canHearLoudspeaker;
    reach = louder * louder;
    std::copy (ear.begin() + B, ear.end(), ear.begin());
    std::copy (sound, sound + B, ear.end() - B);
    if (++blocks % 2 == 0) look();
}

void Guard::weigh (float strength, double seconds, bool atLimit) noexcept
{
    blast = strength > 0.25f ? blast + seconds : 0.0;
    full = atLimit && strength > 0.001f;
    chase = chase && full;
    if (blast < 0.3 && ! chase) return;
    strike ((float) ((chase ? 40.0 : 60.0) * seconds));
    top = down;
}

int Guard::Tone::see (int where, float strength, float dB) noexcept
{
    if (where == 0)
    {
        if (count > 0 && ++missed > 2) count = 0;
        return 0;
    }
    count = count > 0 && std::abs (where - line) <= 1 ? count + 1 : 1;
    if (count == 1) sure = false;
    missed = 0;
    line = where;
    past[count % 32] = strength;
    level[count % 32] = dB;
    return count;
}

bool Guard::Tone::isMachine (int n) const noexcept
{
    if (count < n) return false;

    // How far from a straight line? A whistle may be growing.
    const auto at = [&] (int k) { return level[(count + 32 - (n - 1 - k)) % 32]; };
    const float middle = 0.5f * (float) (n - 1), spread = (float) (n * (n * n - 1)) / 12.0f;
    float mean = 0.0f, slope = 0.0f, off = 0.0f;
    for (int k = 0; k < n; ++k)
    {
        mean += at (k) / (float) n;
        slope += at (k) * ((float) k - middle) / spread;
    }
    for (int k = 0; k < n; ++k)
    {
        const float d = at (k) - mean - slope * ((float) k - middle);
        off += d * d / (float) n;
    }
    return off < 0.12f * 0.12f && slope > -0.1f;
}

/** A whistle, for sure: turns down. */
void Guard::strike (float step) noexcept
{
    if (calm > 1.0)
    {
        events += 1.0f;
        top = std::min (top, down - 4.0f);              // this was too much
    }
    calm = 0.0;
    down = std::max (-40.0f, down - step);
}

void Guard::look() noexcept
{
    for (int i = 0; i < size; ++i) view[(size_t) i] = bell[(size_t) i] * ear[(size_t) i];
    fourier.forward (view.data(), re.data(), im.data());
    const int lines = fourier.lines(), near = (int) (420.0 / width), low = (int) (150.0 / width), high = std::min (lines - 8, (int) (14000.0 / width));
    for (int f = 0; f < lines; ++f) power[(size_t) f] = re[(size_t) f] * re[(size_t) f] + im[(size_t) f] * im[(size_t) f];

    const auto most = [&] (int from, int to)
    {
        float m = 0.0f;
        for (int f = std::max (1, from); f <= std::min (lines - 1, to); ++f) m = std::max (m, power[(size_t) f]);
        return m;
    };
    int alone = 0, top1 = low;
    float strongest = 1.0e-6f;                          // -60 dB
    for (int f = low; f < high; ++f)
    {
        const float p = power[(size_t) f];
        if (p > power[(size_t) top1]) top1 = f;
        if (p <= strongest || p < power[(size_t) (f - 1)] || p < power[(size_t) (f + 1)]) continue;
        if (160.0f * std::max (most (f - near, f - 4), most (f + 4, f + near)) > p) continue;       // has neighbours: a voice
        if (500.0f * std::max (most (2 * f - 3, 2 * f + 3), most (3 * f - 4, 3 * f + 4)) > p) continue;     // has overtones
        if (160.0f * most (f / 2 - 2, f / 2 + 2) > p) continue;                                     // is an overtone
        alone = f;
        strongest = p;
    }

    // The top of a peak lies between two lines
    const auto level = [this] (int f)
    {
        const auto dB = [this] (int k) { return 10.0f * std::log10 (power[(size_t) k] + 1.0e-20f); };
        const float a = dB (f - 1), b = dB (f), c = dB (f + 1), bend = a - 2.0f * b + c;
        return bend < 0.0f ? b - 0.125f * (a - c) * (a - c) / bend : b;
    };
    float all = 0.0f;
    for (int i = 0; i < size; ++i) all += ear[(size_t) i] * ear[(size_t) i];
    lately += 0.1f * (all - lately);
    const float loud = power[(size_t) top1];            // the loudest tone of all, if it is loud: -20 dB at the loudspeaker
    const int lone = pure.see (alone, strongest, alone > 0 ? level (alone) : 0.0f), same = loudest.see (loud * reach > 0.01f ? top1 : 0, loud, level (top1));

    calm += hop;
    alarm += hop;
    truce = std::max (0, truce - 1);
    rest = std::max (0, rest - 1);
    if (lone >= 12 && pure.isMachine (12)) pure.sure = true;
    if ((echoes ? lone >= 8 : lone > 0 && pure.sure) && strongest > 0.6f * pure.before (7)) strike (2.0f);

    if (trial > 0 && wide)
    {
        // Give it time to come back through the air; every other time more, for loudspeakers without a cable
        const int wait = tries % 2 == 0 ? 19 : 33, count = tries % 2 == 0 ? 14 : 28;
        if (++trial > wait) since += all / (float) count;
        else if (trial < 6) atTrial = std::max (atTrial, lately);               // nothing has come back so soon
        if (trial >= wait + count)
        {
            trial = 0;
            if (since < 0.4f * atTrial)
            {
                // It went away with the loudspeaker. Once may be chance: somebody has stopped shouting.
                if (alarm < 5.0) strike (6.0f);
                else { down -= 6.0f; calm = 0.3; }
                alarm = 0.0;
                chase = full;
                tries = 0;
            }
            else
            {
                down = std::min (top, down + 6.0f);
                rest = 100 << std::min (4, tries++);
            }
        }
    }
    else if (trial == 0 && rest == 0 && full && ! chase)
    {
        trial = 1;
        wide = true;
        atTrial = lately;
        since = 0.0f;
        down -= 6.0f;
    }
    else if (! echoes)
    {
        if (trial > 0) { down = std::min (top, down + 6.0f); trial = 0; }
        if (truce == 0 && loudest.isMachine (20))
        {
            strike (6.0f);
            truce = 18;                                 // time for it to come back through the air
        }
    }
    else if (trial > 0)
    {
        if (++trial <= 18) {}                           // give it time to come back through the air
        else
        {
            const bool softer = loud < 0.5f * atTrial;
            if (softer) strike (6.0f);
            else down = std::min (top, down + 6.0f);
            truce = softer ? 0 : 200;
            trial = 0;
        }
    }
    else if (truce == 0 && same >= 20 && calm > 0.3)    // the same for a fifth of a second
    {
        bool steady = true;
        for (int k = 1; k < 20; ++k) steady = steady && loudest.before (k) < 1.6f * loud && loudest.before (k) > 0.6f * loud;
        if (steady)
        {
            trial = 1;
            wide = false;
            atTrial = loud;
            down -= 6.0f;
        }
    }

    // Come back up after a while, but not as far as before; try that later, and each time later than the last
    if (trial == 0 && calm > 0.3) down = std::min (top, down + (float) (6.0 * hop));
    if (calm > 5.0) top = std::min (0.0f, top + (float) (0.5 * hop) / (1.0f + events));
    if (calm > 60.0) events = 0.0f;
}

} // namespace room
