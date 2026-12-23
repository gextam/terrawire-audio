#include "FeedbackFilter.h"
#include "Room.h"

#include <algorithm>
#include <cmath>

static float decibels (double power) noexcept           { return (float) (10.0 * std::log10 (std::max (power, 1.0e-20))); }
static float gainOf (float db) noexcept                 { return std::pow (10.0f, 0.05f * db); }
static float towards (float value, float goal, float step) noexcept { return value + std::min (step, std::max (-step, goal - value)); }

struct FeedbackFilter::Machine
{
    enum class Phase
    {
        off,
        waiting,
        learning,
        working,
        idle
    };

    static constexpr float softest = 0.0126f, loudest = 0.05f;      // the hiss: -38 and -26 dB
    static constexpr float matters = 0.016f;            // -18 dB: what comes back softer than that cannot howl, whatever the knobs do
    static constexpr float bearable = 4.0f;             // 6 dB: more than that should not come back, however good this filter is
    static constexpr float harmless = 0.25f;            // -6 dB: that much may come back without this filter
    static constexpr float clear = 300.0f;              // the hiss so much above everything else: then the room is known well
    static constexpr double pi = 3.14159265358979323846;

    double rate = 48000.0;
    int B = 256, need = 0, lag = 0, soonest = 0;

    Phase phase = Phase::off;
    int wishesSeen = 0, tries = 0;
    int64_t now = 0, waited = 0, from = 0;              // in the microphone's samples; `from` is where the survey listens next
    double wrong = 0.0, pause = 0.0, sinceLesson = 0.0, sinceSkip = 0.0;        // seconds
    double ear = 0.0, silence = 1.0;                    // the microphone's power: now, and when nobody speaks
    int64_t quiet = 0;                                  // for so many samples nobody has spoken

    room::Tape voice, sent, heard, expected;
    room::Moves moves;
    room::Survey survey;
    room::Room room;
    room::Guard guard;
    Sinc sinc;
    room::Numbers raw, rest;
    const float* share = nullptr;                       // the loudspeaker's, in the current block
    double gained = 0.0, given = 0.0, total = 0.0;      // power that went away with it lately, its own, and all there is

    float direct = 1.0f, level = 0.0f, hissing = 0.0f, hissGoal = 0.0f, turned = 1.0f, modest = 1.0f;       // gains
    float reach = 1.0f, soon = 1.0f, learntFor = 1.0f;  // how much more power the voice has here than in the microphone: now, before long, and in the last lesson
    double angle = 0.0;

    /** From when on the microphone hears nothing but the hiss as it is now: it has settled, and the room is full of it. */
    int64_t settled() const noexcept                    { return now + lag + (int64_t) (0.05 * rate) + survey.period() * 3 / 4; }

    /** The voice as the loudspeaker is to play it. Its delay sways by a third of a millisecond: too little to hear, but
        enough that a long note is not taken for its own echo. */
    float play (int64_t at) noexcept
    {
        angle += 2.0 * pi * 0.9 / rate;
        const double where = (double) at - Sinc::half - 1.0 - 0.00035 * rate * (1.0 + std::sin (angle)), whole = std::floor (where);
        float x[2 * Sinc::half];
        voice.read ((int64_t) whole + 1 - Sinc::half, x, 2 * Sinc::half);
        return sinc.at (x + Sinc::half - 1, (float) (where - whole));
    }
};

//======================================================================================================================
FeedbackFilter::FeedbackFilter() : machine (std::make_unique<Machine>())    { prepare (48000.0, 480, true); }
FeedbackFilter::~FeedbackFilter() = default;

void FeedbackFilter::prepare (double sampleRate, int block, bool drifts)
{
    auto& m = *machine;
    m.rate = sampleRate;
    m.B = sampleRate > 140000.0 ? 1024 : sampleRate > 70000.0 ? 512 : 256;

    // To know the loudspeaker's share in a block before that block has come in, all that can arrive in it must have been
    // sent already, so many samples before
    m.need = (block % m.B == 0 ? block : block + m.B) + (drifts ? Sinc::half + 8 : 0);

    m.survey.prepare (sampleRate, m.B, drifts);
    m.room.prepare (sampleRate, m.B, drifts);
    m.guard.prepare (sampleRate, m.B);
    m.sinc.design (1.0);
    m.raw.assign ((size_t) m.B, 0.0f);
    m.rest = m.raw;
    for (auto* t : { &m.voice, &m.sent, &m.heard, &m.expected }) t->clear (0);
    m.moves.clear();
    m.now = 0;
    m.lag = 0;
    m.soonest = m.need;
    m.phase = Machine::Phase::off;
    m.share = nullptr;
    m.direct = m.turned = m.modest = m.reach = m.soon = m.learntFor = 1.0f;
    m.level = m.hissing = m.hissGoal = 0.0f;
    m.pause = m.wrong = m.sinceLesson = m.sinceSkip = m.ear = 0.0;
    m.silence = 1.0;
    m.quiet = 0;
    m.wishesSeen = wishes.load() - (active.load() ? 1 : 0);                     // whatever was known is no longer true
    shown = State::off;
    turn = 0.0f;
}

bool FeedbackFilter::isSuspicious() const noexcept
{
    return machine->phase != Machine::Phase::off && machine->guard.isSuspicious();
}

void FeedbackFilter::clean (float* sound, int numSamples) noexcept
{
    using Phase = Machine::Phase;
    auto& m = *machine;
    if (m.phase == Phase::off) return;

    double power = 0.0;
    for (int i = 0; i < numSamples; ++i) power += sound[i] * sound[i];
    m.ear += std::min (1.0, numSamples / (0.03 * m.rate)) * (power / numSamples - m.ear);
    m.silence = std::min (m.silence * (1.0 + 0.3 * numSamples / m.rate) + 1.0e-10, m.ear);
    m.quiet = m.ear < 16.0 * m.silence || m.ear * m.reach < 3.0e-6 ? m.quiet + numSamples : 0;

    for (int i = 0; i < numSamples;)
    {
        const auto at = m.now + i;
        const int place = (int) (at & (m.B - 1)), n = std::min (m.B - place, numSamples - i);
        if (place == 0) m.share = m.phase == Phase::working ? m.room.predict (m.sent, m.moves, at) : nullptr;
        for (int k = 0; k < n; ++k)
        {
            const float y = sound[i + k];
            m.heard.write (at + k, y);
            m.expected.write (at + k, m.share != nullptr ? m.share[place + k] : 0.0f);
            m.raw[(size_t) (place + k)] = y;
            m.rest[(size_t) (place + k)] = sound[i + k] = m.share != nullptr ? y - m.share[place + k] : y;
        }
        i += n;
        if (place + n < m.B) continue;

        //---- A block is complete -------------------------------------------------------------------------------------
        if (m.share != nullptr)
        {
            double before = 0.0, after = 0.0, taken = 0.0;
            for (int k = 0; k < m.B; ++k)
            {
                before += m.raw[(size_t) k] * m.raw[(size_t) k];
                after += m.rest[(size_t) k] * m.rest[(size_t) k];
                taken += m.share[k] * m.share[k];
            }
            m.room.learn (m.rest.data());
            m.room.follow();
            drifting = (float) m.room.millionths();

            // Taking the echo away should leave less, by just as much as was taken. If not, the room is not what we think.
            const double fade = m.B / m.rate;
            m.gained += fade * (before - after - m.gained);
            m.given += fade * (taken - m.given);
            m.total += fade * (before - m.total);
            useful = (float) (m.gained / (m.given + 1.0e-12));
            m.wrong = m.gained < -0.5 * m.given && m.given > 0.05 * m.total + 1.0e-8 ? m.wrong + m.B / m.rate : 0.0;
        }
        if (m.phase == Phase::working || m.phase == Phase::idle)
        {
            m.guard.listen (m.rest.data(), m.phase == Phase::working, m.modest * std::sqrt (m.reach));
            turn = m.guard.turn();

            // Perhaps the sound has skipped somewhere on its way, and the room is still right, only not in time
            m.sinceSkip += m.B / m.rate;
            if (m.wrong > 0.2 && m.sinceSkip > 0.5)
            {
                m.sinceSkip = 0.0;
                if (const double by = m.survey.skipped (m.expected, m.heard, at - place + m.B); by != 0.0)
                {
                    m.room.jump (by);
                    m.wrong = m.gained = m.given = m.total = 0.0;
                }
            }

            // The room is too noisy to know it better, and it does not take this filter: leave it to the guard
            const float back = m.survey.audible ? m.survey.loudness * m.reach : 0.0f;
            if (m.wrong > 0.4 && back < 1.0f && m.survey.clarity < Machine::clear)
            {
                m.phase = Phase::idle;
                m.wrong = 0.0;
                shown = State::idle;
            }

            // It is more than that, or the headphones are off: learn the room again. Or the voice is by now made so much louder
            // that the loudspeaker matters, but that can wait for a pause. If it happens all the time, it is better to leave it
            // to the guard than to hiss all the time.
            m.sinceLesson += m.B / m.rate;
            const bool matters = m.reach > 8.0f * m.learntFor && back > Machine::harmless && m.quiet > (int64_t) (0.4 * m.rate);
            if ((m.wrong > 0.4 || (m.phase == Phase::idle && (matters || m.guard.whistling()))) && m.sinceLesson > m.pause)
            {
                m.pause = m.sinceLesson < 60.0 ? std::min (60.0, 2.0 * m.pause + 5.0) : 5.0;
                m.sinceLesson = 0.0;
                learn();
            }
        }
    }
}

void FeedbackFilter::send (float* left, float* right, int numSamples, const Way& way) noexcept
{
    using Phase = Machine::Phase;
    auto& m = *machine;
    if (const int w = wishes.load(); w != m.wishesSeen)
    {
        m.wishesSeen = w;
        if (active.load() && m.phase == Phase::off)
            for (auto* t : { &m.voice, &m.sent, &m.heard, &m.expected }) t->clear (m.now);
        m.phase = active.load() ? Phase::waiting : Phase::off;
        m.waited = 0;
        m.tries = 0;
        m.wrong = 0.0;
        m.hissGoal = 0.0f;
        m.guard.reset();
        turn = 0.0f;
        shown = active.load() ? State::waiting : State::off;
    }
    if (m.phase == Phase::off && m.direct >= 1.0f)
    {
        m.now += numSamples;
        return;
    }
    m.moves.write (m.now, numSamples, way.extra);
    m.reach = way.louder * way.louder;
    m.soon = std::max (m.reach, way.soon * way.soon);

    float strength = 0.0f;
    for (int i = 0; i < numSamples; ++i) strength += 0.25f * (left[i] + right[i]) * (left[i] + right[i]);
    m.guard.weigh (strength / (float) numSamples, numSamples / m.rate, way.full);

    // Wait for a moment of silence, but not for ever
    const auto time = [&m] (double seconds) { return (int64_t) (seconds * m.rate); };
    if (m.phase == Phase::waiting && (m.waited += numSamples) > time (0.12) && way.least > 0 && (m.quiet > time (0.15) || m.waited > time (5.0)))
    {
        m.lag = std::max (0, m.need + m.B / 8 - way.least);     // if the way is shorter than that, the loudspeaker has to wait a little
        m.soonest = m.need - m.lag;
        m.phase = Phase::learning;
        m.hissGoal = Machine::softest;
        m.survey.begin();
        m.from = m.settled();
        m.learntFor = m.soon;
        shown = State::learning;
    }

    const bool through = m.phase == Phase::off || m.phase == Phase::idle;
    const float quick = (float) (1.0 / (0.005 * m.rate)), gentle = (float) (1.0 / (0.03 * m.rate)), glide = (float) (1.0 - std::exp (-1.0 / (0.004 * m.rate)));
    const float turnGoal = gainOf (m.guard.turn());

    // The louder the voice is made, the more of it comes back. So the loudspeaker is only made as loud as it may be.
    const float most = m.phase == Phase::working ? Machine::bearable : m.phase == Phase::idle && m.survey.audible ? Machine::harmless : 1.0e9f;
    const float modestGoal = std::min (1.0f, std::max (1.0f / way.louder, std::sqrt (most / (m.reach * m.survey.loudness + 1.0e-9f))));
    for (int i = 0; i < numSamples; ++i)
    {
        const auto at = m.now + i;
        m.direct = towards (m.direct, through ? 1.0f : 0.0f, quick);
        m.level = towards (m.level, m.phase == Phase::working ? 1.0f : 0.0f, gentle);
        m.hissing = towards (m.hissing, m.hissGoal, 0.05f * gentle);
        m.turned += glide * (turnGoal - m.turned);
        m.modest += glide * (modestGoal - m.modest);

        // One and the same sound on both sides, so that there is only one room to learn
        m.voice.write (at, 0.5f * (left[i] + right[i]));
        float y = m.level > 0.0f ? m.level * m.turned * m.modest * m.play (at) : 0.0f;
        if (m.hissing > 0.0f) y += m.hissing * m.survey.hiss (at + m.lag);
        m.sent.write (at + m.lag, std::min (1.0f, std::max (-1.0f, y)));

        const float g = m.direct * m.turned * m.modest;
        left[i] = g * left[i] + m.sent[at];
        right[i] = g * right[i] + m.sent[at];
    }

    m.now += numSamples;
    if (m.phase != Phase::learning) return;
    if (m.now < m.from + m.survey.period()) return;

    //---- One more repetition of the hiss has been heard --------------------------------------------------------------
    auto& survey = m.survey;
    const int takes = survey.take (m.sent, m.heard, m.moves, m.from);
    m.from += survey.period();
    if (takes < 2) return;
    survey.judge (m.soonest);
    const bool there = survey.audible && survey.loudness * m.soon > Machine::matters;
    if (! there && survey.blur * m.soon < Machine::matters)
    {
        m.phase = Phase::idle;                          // it is certainly not there: headphones
        m.hissGoal = 0.0f;
        loud = decibels (survey.audible ? survey.loudness : 1.0e-10);
        shown = State::idle;
        return;
    }

    // The louder the voice comes back, the better we must know the room: the hiss should be up to 39 dB above everything else
    // there. The longer it takes, the less we ask for.
    const float wanted = there ? std::min (8000.0f, std::max (30.0f, 2000.0f * survey.loudness * std::max (1.0f, std::min (m.soon, Machine::bearable / survey.loudness)))) : 30.0f;
    const bool last = takes == room::Survey::most, soft = there && survey.loudness * m.soon < 1.0f;
    if (there && survey.clarity > (! last ? wanted / (float) (takes - 1) : soft ? Machine::clear : m.tries < 1 ? 30.0f : 10.0f))
    {
        m.room.begin (m.sent, m.moves, (m.now + m.B - 1) / m.B * m.B, survey);
        m.phase = Phase::working;
        m.hissGoal = 0.0f;
        m.gained = m.given = m.total = 0.0;
        loud = decibels (survey.loudness);
        shown = State::working;
        return;
    }
    const float louder = std::min (Machine::loudest, m.hissGoal * std::sqrt (2.0f * wanted / std::max (0.1f, survey.clarity)));
    if (louder > 1.4f * m.hissGoal)
    {
        m.hissGoal = louder;
        survey.begin();
        m.from = m.settled();
    }
    else if (last)
    {
        // Somebody has been speaking all the time, so we know nothing. Wait for silence once more, or leave it to the guard.
        // What is soft does not take this filter: it is enough to turn the loudspeaker down a little.
        m.hissGoal = 0.0f;
        m.waited = 0;
        m.phase = ++m.tries < 2 && ! soft ? Phase::waiting : Phase::idle;
        shown = m.phase == Phase::idle ? State::idle : State::waiting;
    }
}
