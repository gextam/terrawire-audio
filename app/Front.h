// Everything in the app's window: the plugin's front panel with the recording deck under it.
#pragma once

#include "Deck.h"
#include "DotText.h"
#include "Panel.h"
#include "PluginEditor.h"

/** Tooltips that look like the displays. */
struct Tips final : juce::LookAndFeel_V4
{
    static constexpr int perLine = 32, lineHeight = 16;
    explicit Tips (const juce::Component& c) : where (c) {}

    juce::Rectangle<int> getTooltipBounds (const juce::String& text, juce::Point<int> mouse, juce::Rectangle<int> area) override
    {
        const auto lines = dots::wrap (text, perLine);
        int longest = 0;
        for (const auto& l : lines) longest = juce::jmax (longest, l.length());
        const int w = (int) std::ceil (dots::widthOf (longest, dots::Pixels (&where).whole (look::smallDots))) + 24, h = lines.size() * lineHeight + 12;
        return juce::Rectangle<int> (mouse.x > area.getCentreX() ? mouse.x - w - 12 : mouse.x + 20, mouse.y > area.getCentreY() ? mouse.y - h - 8 : mouse.y + 20, w, h)
                   .constrainedWithin (area.reduced (6));
    }

    void drawTooltip (juce::Graphics& g, const juce::String& text, int w, int h) override
    {
        g.fillAll (look::glass);
        g.setColour (juce::Colour (0xff77787a));
        g.drawRect (0, 0, w, h, 1);
        const auto lines = dots::wrap (text, perLine);
        for (int k = 0; k < lines.size(); ++k)
            dots::draw (g, nullptr, lines[k], juce::Rectangle<int> (12, 8 + k * lineHeight, w - 20, lineHeight - 4).toFloat(), juce::Justification::centredLeft, look::smallDots, look::white);
    }

    const juce::Component& where;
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
    Tips tipStyle { *this };
    juce::TooltipWindow tips { this, 700 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Front)
};
