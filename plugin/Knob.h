#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

/** One of the five big knobs: draws the pointer on the turned aluminium and the number on the display below it.

    Drag up or down to turn it, one whole step at a time; hold Shift for tenths. The mouse wheel works too, and a double
    click puts it back to 0. */
class Knob final : public juce::Slider
{
public:
    /** `column` is the knob's place on the panel, from 0 on the left. */
    Knob (juce::AudioProcessorValueTreeState&, const juce::String& parameter, const juce::String& name, int column);

    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    double snapValue (double wanted, DragMode) override;

private:
    juce::Rectangle<float> readout() const;

    const int column;
    juce::AudioProcessorValueTreeState::SliderAttachment attachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Knob)
};
