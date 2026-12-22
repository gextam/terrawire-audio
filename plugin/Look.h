// How TERRAWIRE AUDIO looks: a photograph-like picture of a brushed aluminium panel (see skin/panel.py), with the parts
// that move drawn over it. Behind the black glass are screens like those of measuring instruments: letters of white dots
// (see DotText.h) and spectrum analyzers with green figures (see Analyzer.h).
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace look
{

inline const juce::Colour glass       { 0xff060607 };
inline const juce::Colour white       { 0xffffffff };
inline const juce::Colour green       { 0xff92ffc4 };

/** The distance between the dots of small lettering and of figures, in window pixels. */
inline constexpr float smallDots = 1.6f, largeDots = 2.2f;

/** The picture of the panel and the typeface (National Park, whose even strokes look engraved). Shared by all open
    windows; whoever draws with them holds one of these, so that they are let go before the plugin is unloaded. */
struct Skin
{
    Skin();
    juce::Image panel;
    juce::Typeface::Ptr boldFace;
};

juce::Font bold (float height, float spacing = 0.0f);

/** Light from the window falling across the glass of a display. */
void sheen (juce::Graphics&, juce::Rectangle<float>);

/** The display of a drop-down list: the choice and an arrow.
    @param shorter  what to show instead where there is no room for all of it */
void choice (juce::Graphics&, const juce::Component&, const juce::String& text, const juce::String& shorter, bool isRelevant);

/** The drop-down lists. */
class Menus final : public juce::LookAndFeel_V4
{
public:
    void drawPopupMenuBackgroundWithOptions (juce::Graphics&, int width, int height, const juce::PopupMenu::Options&) override;
    void drawPopupMenuItemWithOptions (juce::Graphics&, const juce::Rectangle<int>&, bool isHighlighted, const juce::PopupMenu::Item&,
                                       const juce::PopupMenu::Options&) override;
    void getIdealPopupMenuItemSizeWithOptions (const juce::String& text, bool isSeparator, int standardHeight, int& idealWidth, int& idealHeight,
                                               const juce::PopupMenu::Options&) override;
    int getPopupMenuBorderSizeWithOptions (const juce::PopupMenu::Options&) override   { return 4; }
};

} // namespace look
