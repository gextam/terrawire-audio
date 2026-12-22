// Which notes autotune may pull a voice to.
#pragma once

#include "Dsp.h"

namespace tw
{

constexpr int kNumKeys = 12, kNumScales = 9;
constexpr const char* kKeyNames[kNumKeys] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
constexpr const char* kScaleNames[kNumScales] = { "Chromatic", "Major", "Minor", "Harmonic Minor", "Major Pentatonic",
                                                  "Minor Pentatonic", "Blues", "Dorian", "Mixolydian" };

/** The notes of a scale in a key, across the whole keyboard. */
class NoteGrid
{
public:
    void set (int newKey, int newScale) noexcept
    {
        key = limit (newKey, 0, kNumKeys - 1);
        scale = limit (newScale, 0, kNumScales - 1);
    }

    bool has (int note) const noexcept
    {
        // One bit per semitone above the key, the key itself being the lowest bit
        static constexpr int notes[kNumScales] = { 0b111111111111, 0b101010110101, 0b010110101101, 0b100110101101, 0b001010010101,
                                                   0b010010101001, 0b010011101001, 0b011010101101, 0b011010110101 };
        return (notes[scale] >> (((note - key) % 12 + 12) % 12)) & 1;
    }

    /** The nearest note in the scale. */
    int nearest (float pitch) const noexcept
    {
        const int middle = (int) std::lround (pitch);
        int best = middle;
        float distance = 1.0e9f;
        for (int n = middle - 3; n <= middle + 3; ++n)               // no gap in any of the scales is wider than this
            if (has (n) && std::abs (pitch - (float) n) < distance)
            {
                distance = std::abs (pitch - (float) n);
                best = n;
            }
        return best;
    }

private:
    int key = 0, scale = 0;
};

} // namespace tw
