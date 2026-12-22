#include "VoiceEngine.h"

namespace tw
{

namespace
{
    constexpr float kSemitonesPerStep = 1.0f;    // of the voice knob: whole steps keep a singer in tune with the song
    constexpr float kSizePerStep = 0.40f;        // semitones the resonances move per step of the voice knob
    constexpr float kStickiness = 0.36f;         // semitones another note must be closer by before autotune lets go of this one
}

void VoiceEngine::prepare (double sampleRate)
{
    rate = sampleRate;
    tracker.prepare (sampleRate);
    shifter.prepare (sampleRate);
    robot.prepare (sampleRate);
    reverb.prepare (sampleRate);
    glitch.prepare (sampleRate);

    const double updates = sampleRate / kStep;
    for (auto* g : { &autotuneGlide, &voiceGlide, &robotGlide, &reverbGlide, &glitchGlide }) g->prepare (updates, 20.0);
    engage.prepare (updates, 4.0);
    reset();
}

void VoiceEngine::reset()
{
    tracker.reset();
    shifter.reset();
    robot.reset();
    reverb.reset();
    glitch.reset();
    for (int c = 0; c < 2; ++c) { body[c].reset(); air[c].reset(); }
    bodyShift = 0.0f;
    phase = 0;
    first = true;
    correction = sungOut = 0.0f;
    noteNow = -1000;
    quiet = 0;
    machineNote = settled = usual = 0.0f;
    evenness = 1.0f;
    singing = true;
    heard = trailLength = 0;
}

void VoiceEngine::updateKnobs (const Settings& s) noexcept
{
    const float goals[] = { limit (s.autotune, 0.0f, 100.0f) * 0.01f, limit (s.voice, -10.0f, 10.0f) * 0.1f,
                            limit (s.robot, 0.0f, 100.0f) * 0.01f, limit (s.reverb, 0.0f, 100.0f) * 0.01f,
                            limit (s.glitch, 0.0f, 100.0f) * 0.01f };

    if (first)
    {
        first = false;
        autotuneGlide.snap (goals[0]);
        voiceGlide.snap (goals[1]);
        robotGlide.snap (goals[2]);
        reverbGlide.snap (goals[3]);
        glitchGlide.snap (goals[4]);
        const bool on = goals[0] != 0.0f || goals[1] != 0.0f || goals[2] != 0.0f;
        engage.snap (on ? 1.0f : 0.0f);
        wet.snap (engage.get());
        machine.snap (goals[2]);
        room.snap (goals[3]);
        broken.snap (goals[4]);
    }

    tune = autotuneGlide.next (goals[0]);
    shift = voiceGlide.next (goals[1]);
    machine.aim (robotGlide.next (goals[2]));
    room.aim (reverbGlide.next (goals[3]));
    broken.aim (glitchGlide.next (goals[4]));

    // With the first three knobs at zero the voice bypasses the pitch engine and comes out bit for bit as it went in
    wet.aim (engage.next (tune != 0.0f || shift != 0.0f || ! machine.off() ? 1.0f : 0.0f));

    if (shift != bodyShift)
    {
        // A bigger throat also has more chest and less air, a smaller one the reverse
        const float low = std::max (0.0f, -shift), high = std::max (0.0f, shift);
        for (int c = 0; c < 2; ++c)
        {
            if (bodyShift == 0.0f) { body[c].reset(); air[c].reset(); }
            body[c].lowShelf (rate, 190.0, 5.0 * low - 4.0 * high);
            air[c].highShelf (rate, 4200.0, 2.0 * high - 2.5 * low);
        }
        trim = dbToGain (1.6f * high - 1.3f * low);              // so that turning the knob does not change the loudness
        bodyShift = shift;
    }
}

/** Picks the note the robot sings.

    A speaking voice glides all the time; a singing one holds still, or swings around a point that holds still. While
    someone is speaking the robot keeps to a single note, which is what makes it sound like a machine; while someone is
    singing it steps from note to note with them. (A reading arrives every 3 ms.) */
float VoiceEngine::robotNote (float pitch) noexcept
{
    const float hop = (float) tracker.hopSeconds();
    trail[trailLength++ & (kTrail - 1)] = pitch;
    ++heard;
    usual = usual == 0.0f ? pitch : usual + (hop / 1.0f) * (pitch - usual);

    // Is it singing? Look at the change over 45 ms, and at the change over 90 ms once vibrato has been averaged out
    if (trailLength > 15)
    {
        bool even = std::abs (pitch - past (15)) < 0.5f;
        if (! even && trailLength >= 90)
        {
            float late = 0.0f, early = 0.0f;
            for (int k = 0; k < 30; ++k) { late += past (k); early += past (k + 60); }
            even = std::abs (late - early) < 0.3f * 60.0f;
        }
        evenness += even ? (hop / 0.60f) * (1.0f - evenness) : -(hop / 0.25f) * evenness;
        if (evenness > 0.62f) singing = true;
        if (evenness < 0.50f) singing = false;
    }

    const float away = std::abs (pitch - machineNote);
    bool move = false;

    if (heard <= 5) move = singing || machineNote == 0.0f;                  // the first note of a phrase
    else if (away > 0.65f && singing)
    {
        settled = std::abs (pitch - past (std::min (5, trailLength - 1))) < 0.3f ? settled + hop : 0.0f;
        move = settled >= (away > 1.5f ? 0.014f : 0.055f);                  // a near miss may only be vibrato
    }
    else if (away > 0.65f && trailLength >= 120)                            // a speaker who really holds a note
    {
        float low = pitch, high = pitch;
        for (int k = 1; k < 120; ++k) { low = std::min (low, past (k)); high = std::max (high, past (k)); }
        move = high - low < 1.2f;
    }
    else settled = 0.0f;
    if (! grid.has ((int) machineNote)) move = true;                        // the key or scale has just been changed

    if (move)
    {
        machineNote = (float) grid.nearest (pitch);
        settled = 0.0f;
    }
    else if (heard == 6 && ! singing && std::abs (usual - machineNote) > 1.2f)
        machineNote = (float) grid.nearest (usual);                                 // drift back to where this person speaks

    return machineNote;
}

/** Runs each time the pitch has been read (every 3 ms) and tells the shifter where to go. */
void VoiceEngine::steer() noexcept
{
    const auto& now = tracker.reading();
    auto& c = shifter.control;

    const float size = std::exp2 (shift * 10.0f * kSizePerStep / 12.0f);
    c.formant = size;
    c.breath = 1.0f + 0.35f * (size - 1.0f);                     // hiss and s-sounds change much less between voices
    c.voiced = now.voiced;

    const float asMachine = smoothstep (0.0f, 0.4f, machine.goal);

    if (now.voiced)
    {
        const float sung = hzToMidi ((float) rate / now.period);
        const float moved = sung + shift * 10.0f * kSemitonesPerStep;

        // Autotune pulls the final pitch to the nearest note of the scale: the higher the knob, the more and the faster
        const int nearest = grid.nearest (moved);
        if (noteNow == -1000 || ! grid.has (noteNow)
            || std::abs (moved - (float) noteNow) > std::abs (moved - (float) nearest) + kStickiness) noteNow = nearest;
        const float depth = 1.0f - std::pow (1.0f - tune, 2.5f);
        const float seconds = 0.2f * (1.0f - tune) * (1.0f - tune);
        const float follow = seconds < 0.001f ? 1.0f : 1.0f - std::exp (-(float) tracker.hopSeconds() / seconds);
        correction += follow * (depth * ((float) noteNow - moved) - correction);
        if (tune == 0.0f) correction = 0.0f;
        const float tuned = moved + correction;

        sungOut = mix (tuned, robotNote (tuned), asMachine);
        c.period = now.period;
        c.outPeriod = rate / midiToHz (sungOut);
        quiet = 0;
    }
    else
    {
        ++quiet;
        const double silence = quiet * tracker.hopSeconds();
        if (silence > 0.04) trailLength = 0;
        if (silence > 0.10) { correction = 0.0f; noteNow = -1000; }
        if (silence > 0.25) heard = 0;
    }

    c.idle = asMachine > 0.0f && machineNote > 0.0f ? limit (rate / midiToHz (machineNote), 0.002 * rate, 0.014 * rate)
                                                     : 0.005 * rate;
}

void VoiceEngine::process (float* left, float* right, int numSamples, const Settings& s) noexcept
{
    glitch.setClock (s.bpm, s.beat, s.playing);
    grid.set (s.key, s.scale);
    bool broke = false;

    for (int i = 0; i < numSamples; ++i)
    {
        if (phase == 0) updateKnobs (s);
        phase = (phase + 1) & (kStep - 1);

        float l = left[i], r = right[i];
        if (isBad (l)) l = 0.0f;
        if (isBad (r)) r = 0.0f;

        if (tracker.push (0.5f * (l + r))) steer();
        shifter.process (l, r);

        const float w = wet.next();
        if (wet.off())
        {
            l = shifter.dryLeft();
            r = shifter.dryRight();
        }
        else if (w < 1.0f)
        {
            l = mix (shifter.dryLeft(), l, w);
            r = mix (shifter.dryRight(), r, w);
        }

        if (bodyShift != 0.0f)
        {
            l = trim * air[0].process (body[0].process (l));
            r = trim * air[1].process (body[1].process (r));
        }

        const float m = machine.next();
        if (! machine.off()) robot.process (l, r, std::max (0.0f, m), shifter.pulse(), shifter.voicing());

        const float roomNow = room.next();
        reverb.process (l, r, room.off() ? 0.0f : std::max (1.0e-6f, roomNow));

        const float brokenNow = broken.next();
        glitch.process (l, r, broken.off() ? 0.0f : std::max (0.0f, brokenNow));

        if (isBad (l) || isBad (r)) { broke = true; l = r = 0.0f; }
        left[i] = l;
        right[i] = r;
    }

    if (broke) reset();
}

} // namespace tw
