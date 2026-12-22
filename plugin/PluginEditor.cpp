#include "PluginEditor.h"
#include "Panel.h"

TerrawireEditor::TerrawireEditor (TerrawireProcessor& p)
    : AudioProcessorEditor (p),
      input (p.inputWave, "INPUT", look::copperDark, look::copper),
      output (p.outputWave, "OUTPUT", look::wireGreen, look::wireYellow),
      autotune (p.state, "autotune", "Autotune", 0),
      voice (p.state, "voice", "Voice Changer", 1),
      robot (p.state, "robot", "Robot", 2),
      reverb (p.state, "reverb", "Reverb", 3),
      glitch (p.state, "glitch", "Glitch", 4),
      key (p.state, "key"),
      scale (p.state, "scale"),
      refresh (this, [this] (double seconds) { advance (seconds); })
{
    setOpaque (true);
    input.setBounds (panel::input.reduced (3));
    output.setBounds (panel::output.reduced (3));
    key.setBounds (panel::key);
    scale.setBounds (panel::scale);
    for (auto* c : std::initializer_list<juce::Component*> { &input, &output, &autotune, &voice, &robot, &reverb, &glitch, &key, &scale }) addAndMakeVisible (c);

    // Every note is in the chromatic scale, whatever the key
    scale.onChange = [this] { key.setRelevant (scale.getChoice() != 0); };
    scale.onChange();

    setResizable (false, false);
    setSize (panel::width, panel::height);
}

void TerrawireEditor::advance (double seconds)
{
    input.advance (seconds);
    output.advance (seconds);
}

void TerrawireEditor::paint (juce::Graphics& g)
{
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImage (skin->panel, getLocalBounds().toFloat());
}
