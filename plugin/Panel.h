// Where everything sits on the front panel, in window pixels. The picture in assets/panel.jpg is rendered by
// skin/panel.py from the same numbers: change them there too.
#pragma once

#include <juce_graphics/juce_graphics.h>

namespace panel
{

inline constexpr int width = 900, height = 474;

inline const juce::Rectangle<int> input  { 40, 88, 402, 120 };
inline const juce::Rectangle<int> output { 458, 88, 402, 120 };
inline const juce::Rectangle<int> key    { 584, 36, 68, 28 };
inline const juce::Rectangle<int> scale  { 676, 36, 176, 28 };

inline constexpr int knobX[] = { 112, 281, 450, 619, 788 }, knobY = 317;
inline constexpr float knobRadius = 51.0f, capRadius = 41.0f;
inline constexpr int readoutWidth = 56, readoutHeight = 25, readoutDrop = 73;

/** The camera sees the outer knobs a little from the side: this is where the top of a knob appears. */
inline juce::Point<float> capCentre (int x) noexcept
{
    constexpr float grow = 0.0094f;
    return { (float) x + grow * ((float) x - width * 0.5f), (float) knobY + grow * ((float) knobY - height * 0.5f) };
}

} // namespace panel
