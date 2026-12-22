#include "Look.h"
#include "BinaryData.h"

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

void glowing (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area, juce::Justification where, float height, juce::Colour colour, float strength)
{
    g.setFont (bold (height, 0.02f));
    g.setColour (colour.withAlpha (0.10f * strength));
    for (const auto& [dx, dy] : { std::pair { -1.6f, 0.0f }, { 1.6f, 0.0f }, { 0.0f, -1.6f }, { 0.0f, 1.6f }, { -1.1f, -1.1f }, { 1.1f, 1.1f }, { -1.1f, 1.1f }, { 1.1f, -1.1f } })
        g.drawText (text, area.translated (dx, dy), where, false);
    g.setColour (colour.withMultipliedAlpha (strength));
    g.drawText (text, area, where, false);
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

void choice (juce::Graphics& g, juce::Rectangle<float> area, juce::String text, float height, bool isLit, bool isRelevant)
{
    const auto colour = isLit ? amber.brighter (0.5f) : amber;
    const float strength = isRelevant || isLit ? 1.0f : 0.42f;

    auto space = area.reduced (11.0f, 0.0f);
    const auto arrow = space.removeFromRight (9.0f);
    const auto widthOf = [height] (const juce::String& t) { return juce::GlyphArrangement::getStringWidth (bold (height, 0.02f), t); };
    if (widthOf (text) > space.getWidth())
    {
        while (text.isNotEmpty() && widthOf (text + "...") > space.getWidth() - 4.0f) text = text.dropLastCharacters (1).trimEnd();
        text += "...";
    }
    glowing (g, text, space, juce::Justification::centredLeft, height, colour, strength);

    juce::Path down;
    down.startNewSubPath (arrow.getCentreX() - 4.0f, arrow.getCentreY() - 2.0f);
    down.lineTo (arrow.getCentreX(), arrow.getCentreY() + 2.5f);
    down.lineTo (arrow.getCentreX() + 4.0f, arrow.getCentreY() - 2.0f);
    g.setColour (colour.withMultipliedAlpha (0.8f * strength));
    g.strokePath (down, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    sheen (g, area);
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
        g.setColour (amber.withAlpha (0.25f));
        g.fillRect (row.withSizeKeepingCentre (row.getWidth() - 16.0f, 1.0f));
        return;
    }
    if (isHighlighted)
    {
        g.setColour (amber);
        g.fillRoundedRectangle (row, 3.0f);
    }

    const auto ink = isHighlighted ? glass : amber;
    if (item.isTicked)
    {
        g.setColour (ink);
        g.fillEllipse (juce::Rectangle<float> (6.0f, 6.0f).withCentre ({ row.getX() + 11.0f, row.getCentreY() }));
    }
    row.removeFromLeft (21.0f);
    g.setColour (ink);
    g.setFont (bold (15.5f, 0.02f));
    g.drawText (item.text, row, juce::Justification::centredLeft, false);
}

void Menus::getIdealPopupMenuItemSizeWithOptions (const juce::String& text, bool isSeparator, int, int& idealWidth, int& idealHeight, const juce::PopupMenu::Options&)
{
    idealWidth = juce::roundToInt (juce::GlyphArrangement::getStringWidth (bold (15.5f, 0.02f), text)) + 40;
    idealHeight = isSeparator ? 9 : 23;
}

} // namespace look
