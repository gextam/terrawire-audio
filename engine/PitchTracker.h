// Finds the pitch of a voice as it arrives.
//
// The voice is reduced to about 22 kHz and compared with delayed copies of itself (McLeod's normalised square
// difference): the delay at which it matches best is the length of one vibration of the vocal cords. Once a note has
// been found it is followed in a short window, which keeps the reading fresh while the pitch is moving; now and then the
// whole range is searched again in case the note being followed is an octave out.
#pragma once

#include "Dsp.h"

namespace tw
{

class PitchTracker
{
public:
    struct Reading
    {
        bool voiced = false;       // a pitched sound: a vowel, a hum, a sung note
        float period = 0.0f;       // samples at the full rate
        float clarity = 0.0f;      // 0..1
        float level = 0.0f;        // RMS
    };

    void prepare (double sampleRate);
    void reset();

    /** Feed one sample. Returns true when the reading has just been renewed (about every 3 ms). */
    bool push (float x) noexcept;

    const Reading& reading() const noexcept          { return now; }
    double hopSeconds() const noexcept               { return hop / rate; }

private:
    struct Peak { bool ok = false; float period = 0.0f, clarity = 0.0f; };

    void analyse() noexcept;
    bool follow (float around, float minClarity, Peak&) noexcept;
    bool searchAll (Peak&) noexcept;
    void compare (int window, int from, int to) noexcept;
    Peak refine (int lag, int window) const noexcept;
    float fetch (int window) noexcept;
    static bool isNear (float a, float b) noexcept   { return a > 0.8f * b && a < 1.25f * b; }

    double rate = 22050.0;         // of the reduced signal
    int factor = 2, hop = 66, window = 662, minLag = 20, maxLag = 340;

    std::vector<float> taps, line; // reduction filter
    int linePos = 0, phase = 0;
    float dcX = 0.0f, dcY = 0.0f, dcR = 0.987f;

    std::vector<float> ring, frame, match;
    int64_t written = 0;
    int sinceHop = 0;

    Reading now;
    float track = 0.0f, recent = 0.0f, candidate = 0.0f;       // periods in reduced samples, 0 for none
    int agreed = 0, misses = 0, sinceWide = 0, sinceVoiced = 0;
    bool doubt = false;
};

} // namespace tw
