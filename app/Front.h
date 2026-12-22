// Everything in the app's window: the plugin's front panel with the recording deck under it.
#pragma once

#include "Deck.h"
#include "Panel.h"
#include "PluginEditor.h"

/** Tooltips that look like the displays. */
struct Tips final : juce::LookAndFeel_V4
{
    static juce::TextLayout layOut (const juce::String& text)
    {
        juce::AttributedString words;
        words.setJustification (juce::Justification::centred);
        words.append (text, look::bold (13.5f, 0.02f), look::amber);
        juce::TextLayout layout;
        layout.createLayoutWithBalancedLineLengths (words, 330.0f);
        return layout;
    }

    juce::Rectangle<int> getTooltipBounds (const juce::String& text, juce::Point<int> mouse, juce::Rectangle<int> area) override
    {
        const auto layout = layOut (text);
        const int w = juce::roundToInt (layout.getWidth()) + 22, h = juce::roundToInt (layout.getHeight()) + 12;
        return juce::Rectangle<int> (mouse.x > area.getCentreX() ? mouse.x - w - 12 : mouse.x + 20, mouse.y > area.getCentreY() ? mouse.y - h - 8 : mouse.y + 20, w, h)
                   .constrainedWithin (area.reduced (6));
    }

    void drawTooltip (juce::Graphics& g, const juce::String& text, int w, int h) override
    {
        g.fillAll (look::glass);
        g.setColour (juce::Colour (0xff77787a));
        g.drawRect (0, 0, w, h, 1);
        layOut (text).draw (g, juce::Rectangle<int> (w, h).toFloat());
    }
};

class Front final : public juce::Component
{
public:
    static constexpr int width = panel::width, height = panel::height + Deck::height;

    explicit Front (const juce::File& folderForTakes) : studio (processor, folderForTakes)
    {
        setOpaque (true);
        setSize (width, height);
        addAndMakeVisible (controls);
        addAndMakeVisible (deck);
        controls.setOpaque (false);                     // or else the joint shows as a bright line when the window is scaled
        deck.setOpaque (false);
        controls.setTopLeftPosition (0, 0);
        deck.setTopLeftPosition (0, panel::height);
        setWantsKeyboardFocus (true);
        tips.setLookAndFeel (&tipStyle);
    }

    ~Front() override                                   { tips.setLookAndFeel (nullptr); }

    void paint (juce::Graphics& g) override             { g.fillAll (juce::Colours::black); }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key.getKeyCode() == 'R' && ! key.getModifiers().isAnyModifierKeyDown()) deck.toggleRecording();
        else if (key == juce::KeyPress::spaceKey)                                   deck.togglePlaying();
        else return false;
        return true;
    }

    TerrawireProcessor processor;
    Studio studio;
    TerrawireEditor controls { processor };
    Deck deck { studio };

private:
    Tips tipStyle;
    juce::TooltipWindow tips { this, 700 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Front)
};
