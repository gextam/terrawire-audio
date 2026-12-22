#pragma once

#include "Analyzer.h"
#include "Knob.h"
#include "Look.h"
#include "PluginProcessor.h"
#include "Selector.h"

class TerrawireEditor final : public juce::AudioProcessorEditor
{
public:
    explicit TerrawireEditor (TerrawireProcessor&);

    void paint (juce::Graphics&) override;

    /** Moves the two analyzers on. Called once per screen refresh, with the time in seconds. */
    void advance (double seconds);

private:
    juce::SharedResourcePointer<look::Skin> skin;
    Analyzer input, output;
    Knob autotune, voice, robot, reverb, glitch;
    Selector key, scale;
    juce::VBlankAttachment refresh;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TerrawireEditor)
};
