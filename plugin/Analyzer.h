#pragma once

#include "PluginProcessor.h"
#include "Spectrum.h"

/** A spectrum analyzer as in a hi-fi rack: fifteen bars of white segments, low notes on the left, and the frequencies in
    green below them. */
class Analyzer final : public juce::Component
{
public:
    Analyzer (const SoundLog&, juce::String name);

    /** Call once per screen refresh with the time in seconds. */
    void advance (double seconds);

    void paint (juce::Graphics&) override;
    void resized() override                             { drawnFor = 0.0f; }

private:
    static constexpr int bars = tw::Spectrum::bands, rows = 13;
    static constexpr float softest = -62.0f, perRow = 4.0f;     // dB

    void drawPictures (float scale);
    juce::Rectangle<int> segments (int bar, int from, int to) const;     // rows from..to-1 of a bar, in pixels

    const SoundLog& log;
    const juce::String name;
    tw::Spectrum spectrum;
    double rate = 0.0, last = 0.0, lastSound = 0.0;
    juce::uint32 seen = 0;
    std::vector<float> latest;
    float level[bars], measured[bars];
    int lit[bars] {};

    // Everything dark, and everything lit: the bars are cut out of the second one. Both are made for the screen's own pixels.
    juce::Image dark, bright;
    float drawnFor = 0.0f;                              // pixels per unit
    int left = 0, bottom = 0, column = 1, bar = 1, row = 1, segment = 1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Analyzer)
};
