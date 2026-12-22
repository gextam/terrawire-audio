// How TERRAWIRE AUDIO looks: a photograph-like picture of a brushed aluminium panel (see skin/panel.py), with the parts
// that move drawn over it. Readouts glow amber behind black glass; the input is copper, the output green and yellow like
// an earth wire, the "terra wire" of the name.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace look
{

inline const juce::Colour glass       { 0xff0b0b0a };
inline const juce::Colour grid        { 0xff23231f };
inline const juce::Colour amber       { 0xffffb84d };
inline const juce::Colour wireGreen   { 0xff2f9b50 };
inline const juce::Colour wireYellow  { 0xfff0cf33 };
inline const juce::Colour copper      { 0xffe2a06d };
inline const juce::Colour copperDark  { 0xff9a5a33 };

/** The picture of the panel and the typeface (National Park, whose even strokes look engraved). Shared by all open
    windows; whoever draws with them holds one of these, so that they are let go before the plugin is unloaded. */
struct Skin
{
    Skin();
    juce::Image panel;
    juce::Typeface::Ptr boldFace;
};

juce::Font bold (float height, float spacing = 0.0f);

/** Lettering on a display: the glass around it lights up a little. */
void glowing (juce::Graphics&, const juce::String&, juce::Rectangle<float>, juce::Justification, float height, juce::Colour, float strength = 1.0f);

/** Light from the window falling across the glass of a display. */
void sheen (juce::Graphics&, juce::Rectangle<float>);

/** The display of a drop-down list: the choice, cut short if it is too long, and an arrow. */
void choice (juce::Graphics&, juce::Rectangle<float>, juce::String, float height, bool isLit, bool isRelevant);

/** The drop-down lists. */
class Menus final : public juce::LookAndFeel_V4
{
public:
    void drawPopupMenuBackgroundWithOptions (juce::Graphics&, int width, int height, const juce::PopupMenu::Options&) override;
    void drawPopupMenuItemWithOptions (juce::Graphics&, const juce::Rectangle<int>&, bool isHighlighted, const juce::PopupMenu::Item&,
                                       const juce::PopupMenu::Options&) override;
    void getIdealPopupMenuItemSizeWithOptions (const juce::String& text, bool isSeparator, int standardHeight, int& idealWidth, int& idealHeight,
                                               const juce::PopupMenu::Options&) override;
    int getPopupMenuBorderSizeWithOptions (const juce::PopupMenu::Options&) override   { return 5; }
};

} // namespace look
