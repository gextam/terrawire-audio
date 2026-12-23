// The parts of the feedback filter: a memory for sound, the first listen, the room itself, and the guard against whistles.
#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>
#include "Fourier.h"
#include "Sinc.h"

namespace room
{

using Numbers = std::vector<float>;

//======================================================================================================================
/** The sound of the last seconds, addressed by sample number. */
class Tape
{
public:
    void clear (int64_t from)                           { data.assign ((size_t) 1 << 17, 0.0f); end = from; }
    void write (int64_t at, float x) noexcept           { data[(size_t) at & (data.size() - 1)] = x; end = at + 1; }

    /** What has not been written yet reads as silence. */
    float operator[] (int64_t at) const noexcept        { return at < end ? data[(size_t) at & (data.size() - 1)] : 0.0f; }
    void read (int64_t from, float* x, int n) const noexcept { for (int i = 0; i < n; ++i) x[i] = (*this)[from + i]; }

private:
    Numbers data;
    int64_t end = 0;
};

/** How much later the echo comes than at some other moment, as far as that was our own doing: noted down every 64 samples. */
class Moves
{
public:
    void clear()                                        { notes.assign ((size_t) 1 << 12, 0.0); }
    void write (int64_t from, int numSamples, double extra) noexcept
    {
        for (last = from / each; last < (from + numSamples) / each; ++last) notes[(size_t) last & (notes.size() - 1)] = extra;
        notes[(size_t) last & (notes.size() - 1)] = extra;
    }
    double at (int64_t sample) const noexcept           { return notes[(size_t) std::min (last, sample / each) & (notes.size() - 1)]; }

private:
    static constexpr int each = 64;
    std::vector<double> notes;
    int64_t last = 0;
};

/** A row of spectra. */
struct Spectra
{
    void prepare (int count, int numLines);
    void clear() noexcept;
    float* r (int k) noexcept                           { return re.data() + k * lines; }
    float* i (int k) noexcept                           { return im.data() + k * lines; }

    int lines = 0;
    Numbers re, im;
};

//======================================================================================================================
/** Measures the room with a hiss that repeats itself every third of a second. Once the room is full of it, what the microphone
    hears repeats itself too, and one repetition divided by the other, frequency by frequency, is the room, with nothing left
    to chance but the noise that was there anyway. With more than two repetitions, a voice in between does no harm: it is never
    at the same frequency for long, and the middle one of all the answers counts. */
class Survey
{
public:
    static constexpr int most = 6;                      // repetitions

    void prepare (double rate, int blockSize, bool clocksDiffer);

    /** The hiss at this sample number, with an average level of 1. */
    float hiss (int64_t at) const noexcept              { return pattern[(size_t) at & (pattern.size() - 1)]; }
    int period() const noexcept                         { return (int) pattern.size(); }

    /** Starts afresh, for instance with a louder hiss. */
    void begin() noexcept                               { takes = 0; }

    /** Listens to one more repetition, from this sample number on. Returns how many there are by now. */
    int take (const Tape& loudspeaker, const Tape& microphone, const Moves&, int64_t from) noexcept;

    /** What all of them say. One gives a rough idea of the room; two or more also tell how fast the echo gets later.
        @param soonest  the echo cannot arrive before this many samples */
    void judge (int soonest) noexcept;

    bool audible = false;                               // the loudspeaker is there for sure
    int arrival = 0;                                    // after so many samples
    float loudness = 0.0f;                              // power of the loudest frequency, 1 being as loud as it was sent
    float blur = 0.0f;                                  // what that could be without being noticed
    float clarity = 0.0f;                               // power of the loudspeaker in the microphone against everything else there
    double speed = 0.0, speedDoubt = 0.0;               // samples the echo gets later per sample by itself, and the variance of that
    int64_t middle = 0;                                 // the moment for which all this is right
    double extra = 0.0;                                 // what we did ourselves, for which it is right

    /** Whether the echo has lately come earlier or later than expected, up to 12 ms, because a device has skipped: by how
        many samples, or 0 if that cannot be told. */
    double skipped (const Tape& expected, const Tape& microphone, int64_t end) noexcept;

    /** The room's answer to a single click, and how unsure that is at each of B + 1 frequencies. */
    float click (int lag) const noexcept                { return answer[(size_t) lag & (answer.size() - 1)]; }
    float doubt (int f) const noexcept                  { return unsure[(size_t) f]; }

private:
    void compare (int now) noexcept;

    int B = 0, takes = 0, inLine = 0, low = 0, high = 0;    // the last two: the frequencies that count, 150 to 12000 Hz
    bool drifts = false;
    double lateSum = 0.0, lateWeight = 0.0;
    Fourier fourier { 512 };
    Sinc sinc;
    Numbers pattern, wide, xr, xi, re[most], im[most], ar, ai, br, bi, noise, answer, scratch, unsure;
};

//======================================================================================================================
/** What the room makes of the loudspeaker's sound, learnt and kept up to date. The echo is cut into pieces of B samples with
    a spectrum each, and every frequency of every piece has its own Kalman filter: it moves far while it knows little, and
    slowly later on, when most of what it hears is the voice. */
class Room
{
public:
    void prepare (double rate, int blockSize, bool clocksDiffer);
    int pieces() const noexcept                         { return P; }

    /** Starts at this sample number with what the survey has found out. */
    void begin (const Tape& sent, const Moves&, int64_t at, const Survey&) noexcept;

    /** The echo comes so many samples later from now on. */
    void jump (double samples) noexcept                 { late += samples; }

    /** The loudspeaker's share in the microphone's next B samples. */
    const float* predict (const Tape& sent, const Moves&, int64_t at) noexcept;

    /** Takes what was left of those B samples: where the room was not what we thought, and the voice. */
    void learn (const float* rest) noexcept;

    /** Two things change for the whole echo at once: its delay, because two clocks never agree, and its level, when somebody
        turns the volume knob. Both show in what is left long before every single frequency has noticed. */
    void follow() noexcept;

    /** How fast the echo gets later. */
    double millionths() const noexcept                  { return 1.0e6 * speed / B; }

private:
    struct Match { double value = 0.0, weight = 0.0; };
    Match compare() const noexcept;
    void hear (const Tape& sent, const Moves&, int64_t at) noexcept;

    int B = 0, K = 0, P = 0, start = 0, newest = 0;
    bool drifts = false;
    double late = 0.0, speed = 0.0;                     // how much later the echo comes by itself, in samples, and samples per block
    double lateNow = 0.0, extraThen = 0.0;              // with what we did ourselves, and what that was during the survey
    double unsure[3] {}, levelUnsure = 0.0, blocksPerSecond = 187.5;
    Fourier fourier { 512 };
    Sinc sinc;
    Spectra x, h;                                       // the loudspeaker's last P blocks, and the room
    Numbers doubt, yr, yi, er, ei, dr, di, others, wrong, window, work, share, scratch;
};

//======================================================================================================================
/** Listens for a whistle and says how far to turn the loudspeaker down.

    Where the microphone hears the loudspeaker, a whistle is one frequency that stays, stands alone, has no overtones and does
    not die away. When it is so loud that something overdrives, it does have overtones, and could be a long note as well. Then
    the guard turns down a little to see: a whistle gets softer with the loudspeaker, a voice does not.

    With headphones, or when nobody knows, long notes are most likely sung. Then a whistle must be as steady as only a machine
    is: its loudness stays within a tenth of a dB of a straight line, while singers waver by about one dB.

    And a howl that drowns everything has no pitch any more. But no voice is as loud as can be for a third of a second. Where
    an automatic level keeps the howl from getting that loud, it stays at the limit of that. Voices hardly ever do, so then
    the guard turns down to see as well. */
class Guard
{
public:
    void prepare (double rate, int blockSize);
    void reset() noexcept;

    /** B samples of the microphone, after the loudspeaker was taken out.
        @param echoes  whether the microphone is known to hear the loudspeaker
        @param louder  how many times louder it will be made on its way to the loudspeaker */
    void listen (const float* sound, bool echoes, float louder = 1.0f) noexcept;

    /** How loud the voice for the loudspeaker is, before it was turned down: the mean square over so many seconds.
        @param atLimit  whether it has been about as loud as the automatic level lets it get for a while */
    void weigh (float power, double seconds, bool atLimit = false) noexcept;

    /** How far to turn down, in dB: 0 or less. */
    float turn() const noexcept                         { return down; }

    /** Whether there is a whistle, for sure. */
    bool whistling() const noexcept                     { return calm < 0.1; }

    /** Whether there may be one: what is heard now says nothing about the voice. */
    bool isSuspicious() const noexcept                  { return calm < 1.0 || trial > 0 || (full && tries < 2); }

private:
    void look() noexcept;
    void strike (float step) noexcept;

    int B = 0, size = 0, blocks = 0;
    double width = 0.0, hop = 0.0, calm = 0.0;          // Hz, seconds, seconds since the last whistle
    double blast = 0.0;                                 // for how many seconds it has been as loud as can be
    bool echoes = false;
    float down = 0.0f, top = 0.0f, events = 0.0f, reach = 1.0f;

    struct Tone
    {
        /** Another look at it: how loud, and where. Returns for how many looks it has been the same. */
        int see (int where, float power, float dB) noexcept;
        float before (int looks) const noexcept         { return past[(count + 32 - looks) % 32]; }

        /** Whether it has been as steady as a machine for the last n looks, at most 32, and is not dying away. */
        bool isMachine (int n) const noexcept;

        int line = 0, count = 0, missed = 0;
        bool sure = false;                              // that this one is a whistle
        float past[32] {}, level[32] {};                // power, and the same at the very top of the peak in dB
    };
    Tone pure, loudest;
    int trial = 0, truce = 0;                           // looks since turning down to see, looks before doing that again
    float atTrial = 0.0f;

    bool full = false, chase = false;                   // at the limit of the level; still there although it was turned down
    bool wide = false;                                  // the trial is about all there is, not about a tone
    int tries = 0, rest = 0;                            // how often such a trial has found nothing; looks before the next one
    float lately = 0.0f, since = 0.0f;                  // how loud it all was in the last moments, and is since the loudspeaker was turned down
    double alarm = 1000.0;                              // seconds since such a trial has found something

    Fourier fourier { 2048 };
    Numbers ear, view, bell, re, im, power;
};

} // namespace room
