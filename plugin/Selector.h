#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Look.h"

/** A display that shows one choice out of a list, such as the key. Click it for the list, or turn the mouse wheel. */
class Selector final : public juce::Component, public juce::SettableTooltipClient
{
public:
    Selector (juce::AudioProcessorValueTreeState&, const juce::String& parameter);
    ~Selector() override;

    /** Dims the display when the choice makes no difference. */
    void setRelevant (bool);
    int getChoice() const                               { return choice; }
    std::function<void()> onChange;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override  { repaint(); }
    void mouseExit (const juce::MouseEvent&) override   { repaint(); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
    void openList();

    juce::RangedAudioParameter& parameter;
    const juce::StringArray names;
    int choice = 0;
    bool relevant = true;
    look::Menus menus;
    juce::ParameterAttachment attachment;               // last, because it calls back as soon as it is told to start

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Selector)
};
