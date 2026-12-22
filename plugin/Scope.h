#pragma once

#include "PluginProcessor.h"

/** A strip of recent sound, newest on the right. The dark shape is the peak level, the bright one the average. */
class Scope final : public juce::Component
{
public:
    Scope (const WaveLog&, juce::String name, juce::Colour peak, juce::Colour average);

    /** Call once per screen refresh with the time in seconds. */
    void advance (double seconds);

    void paint (juce::Graphics&) override;

private:
    static constexpr juce::uint32 slicesPerColumn = 3;  // about 9 ms per pixel, 3.5 s across

    const WaveLog& log;
    const juce::String name;
    const juce::Colour peak, average;
    double head = 0.0, last = 0.0;                      // slice at the right-hand edge, time of the last refresh
    bool started = false;
    juce::Path peakShape, averageShape;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Scope)
};
