#pragma once

#include "Knob.h"
#include "Look.h"
#include "PluginProcessor.h"
#include "Scope.h"
#include "Selector.h"

class TerrawireEditor final : public juce::AudioProcessorEditor
{
public:
    explicit TerrawireEditor (TerrawireProcessor&);

    void paint (juce::Graphics&) override;

    /** Moves the two displays on. Called once per screen refresh, with the time in seconds. */
    void advance (double seconds);

private:
    juce::SharedResourcePointer<look::Skin> skin;
    Scope input, output;
    Knob autotune, voice, robot, reverb, glitch;
    Selector key, scale;
    juce::VBlankAttachment refresh;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TerrawireEditor)
};
