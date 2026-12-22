#include "Look.h"
#include "BinaryData.h"
#include "DotText.h"

namespace look
{

Skin::Skin()
    : panel (juce::ImageFileFormat::loadFrom (BinaryData::panel_jpg, BinaryData::panel_jpgSize)),
      boldFace (juce::Typeface::createSystemTypefaceFor (BinaryData::NationalParkBold_ttf, BinaryData::NationalParkBold_ttfSize))
{
}

juce::Font bold (float height, float spacing)
{
    const juce::SharedResourcePointer<Skin> skin;
    return juce::Font (juce::FontOptions (skin->boldFace).withHeight (height).withKerningFactor (spacing));
}

void sheen (juce::Graphics& g, juce::Rectangle<float> r)
{
    juce::Path band;
    const float lean = r.getHeight() * 0.7f;
    band.addQuadrilateral (r.getX(), r.getY(), r.getX() + r.getWidth() * 0.46f + lean, r.getY(), r.getX() + r.getWidth() * 0.46f, r.getBottom(), r.getX(), r.getBottom());
    g.setGradientFill ({ juce::Colours::white.withAlpha (0.075f), r.getX(), r.getY(), juce::Colours::white.withAlpha (0.012f), r.getX() + r.getWidth() * 0.4f, r.getBottom(), false });
    g.fillPath (band);

    // The edge of the pocket keeps light off the top of the glass
    g.setGradientFill ({ juce::Colours::black.withAlpha (0.55f), 0.0f, r.getY(), juce::Colours::transparentBlack, 0.0f, r.getY() + 7.0f, false });
    g.fillRect (r.withHeight (7.0f));
}

void choice (juce::Graphics& g, const juce::Component& where, const juce::String& text, const juce::String& shorter, bool isRelevant)
{
    const auto area = where.getLocalBounds().toFloat();
    const auto colour = glass.interpolatedWith (white, isRelevant ? 1.0f : 0.60f);
    const float pitch = dots::Pixels (g, &where).whole (smallDots);
    sheen (g, area);
    auto space = area.withTrimmedLeft (7.5f).withTrimmedRight (5.5f);
    dots::draw (g, &where, juce::String::charToString (0x25bc), space.removeFromRight (dots::widthOf (1, pitch)), juce::Justification::centredRight, smallDots, colour);
    space.removeFromRight (1.5f * pitch);

    // Rather cut short than smaller, so that all lists look alike
    const int room = dots::charactersIn (space.getWidth(), pitch);
    auto shown = dots::plain (text);
    if (shown.length() > room && dots::canShow (shown)) shown = dots::cut (dots::plain (shorter), room);
    dots::draw (g, &where, shown, space, juce::Justification::centredLeft, smallDots, colour);
}

//======================================================================================================================
void Menus::drawPopupMenuBackgroundWithOptions (juce::Graphics& g, int width, int height, const juce::PopupMenu::Options&)
{
    const auto area = juce::Rectangle<int> (width, height).toFloat();
    g.fillAll (glass);
    g.setColour (juce::Colour (0xff77787a));
    g.drawRect (area, 1.0f);
    g.setColour (juce::Colours::black);
    g.drawRect (area.reduced (1.0f), 1.0f);
}

void Menus::drawPopupMenuItemWithOptions (juce::Graphics& g, const juce::Rectangle<int>& area, bool isHighlighted, const juce::PopupMenu::Item& item,
                                          const juce::PopupMenu::Options&)
{
    auto row = area.toFloat().reduced (1.0f, 0.0f);
    if (item.isSeparator)
    {
        g.setColour (white.withAlpha (0.35f));
        for (float x = row.getX() + 8.0f; x < row.getRight() - 8.0f; x += 4.0f) g.fillRect (x, row.getCentreY() - 0.5f, 2.0f, 1.0f);
        return;
    }
    if (isHighlighted)
    {
        g.setColour (white);
        g.fillRect (row);
    }

    // The line under the mouse is dark on white, as such screens do it
    const auto ink = isHighlighted ? glass : white;
    const float glow = isHighlighted ? 0.0f : 1.0f;
    row.removeFromLeft (7.0f);
    const auto mark = row.removeFromLeft (13.0f);
    if (item.isTicked) dots::draw (g, nullptr, juce::String::charToString (0x25b6), mark, juce::Justification::centredLeft, smallDots, ink, glow);
    dots::draw (g, nullptr, item.text, row, juce::Justification::centredLeft, smallDots, ink, glow);
}

void Menus::getIdealPopupMenuItemSizeWithOptions (const juce::String& text, bool isSeparator, int, int& idealWidth, int& idealHeight, const juce::PopupMenu::Options& options)
{
    idealWidth = (int) std::ceil (dots::widthOf (dots::plain (text).length(), dots::Pixels (options.getTargetComponent()).whole (smallDots))) + 32;
    idealHeight = isSeparator ? 8 : 24;
}

} // namespace look
