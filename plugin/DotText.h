// Letters and figures made of white dots, five across and seven down, as on a small LCD screen.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace dots
{

/** The pixels of the screen under a component. Dots only look alike if each covers the same whole number of them. */
struct Pixels
{
    /** While painting. Without a component, everything is taken to start on a whole pixel. */
    Pixels (juce::Graphics&, const juce::Component*);

    /** Before painting: what the scale is going to be in a component that is on the screen. */
    explicit Pixels (const juce::Component*);

    /** The nearest distance between dots that is a whole number of pixels. */
    float whole (float pitch) const                     { return juce::jmax (1.0f, std::round (pitch * scale)) / scale; }

    /** The nearest edge between two pixels. */
    float snapX (float x) const                         { return (std::round (x * scale + origin.x) - origin.x) / scale; }
    float snapY (float y) const                         { return (std::round (y * scale + origin.y) - origin.y) / scale; }

    float scale = 1.0f;                                 // pixels per unit
    juce::Point<float> origin;                          // where the component starts, in pixels
};

/** The text in letters that there are dots for: "Intel(R)" for the sign, "e" for an e with an accent. */
juce::String plain (const juce::String&);

/** False for scripts such as Chinese, for which five by seven dots are not enough. */
bool canShow (const juce::String& plainText);

inline float widthOf (int characters, float pitch)      { return characters > 0 ? (float) (6 * characters - 1) * pitch : 0.0f; }
inline int charactersIn (float width, float pitch)      { return juce::jmax (0, (int) ((width / pitch + 1.0f) / 6.0f + 0.001f)); }

/** The text itself, or as much of it as goes into so many characters, with three dots at the end. */
juce::String cut (const juce::String& plainText, int characters);

/** One line of text. It gets smaller if it does not fit, and is cut short if it still does not.
    @param pitch  the distance from one dot to the next; it is rounded to whole pixels */
void draw (juce::Graphics&, const juce::Component*, const juce::String&, juce::Rectangle<float>, juce::Justification, float pitch, juce::Colour, float glow = 1.0f);

/** Breaks a text into lines of at most so many characters, between words. */
juce::StringArray wrap (const juce::String&, int charactersPerLine);

} // namespace dots
