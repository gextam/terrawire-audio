#include "Analyzer.h"
#include "DotText.h"
#include "Look.h"

static constexpr const char* kLabels[] { "", "57", "", "134", "", "400", "", "1K", "", "2K2", "", "6K3", "", "16K", "" };

Analyzer::Analyzer (const SoundLog& l, juce::String n) : log (l), name (std::move (n))
{
    std::fill (std::begin (level), std::end (level), softest);
    setTitle (name + " spectrum");
    setInterceptsMouseClicks (false, false);
}

void Analyzer::advance (double seconds)
{
    // A fast screen refreshes 240 times a second, which would only keep the computer busy
    if (seconds - last < 1.0 / 62.0) return;
    const auto passed = (float) juce::jlimit (0.0, 0.25, seconds - last);
    last = seconds;

    if (const double now = log.sampleRate(); now != rate && now > 0.0)
    {
        rate = now;
        spectrum.prepare (rate);
        latest.assign ((size_t) spectrum.samples(), 0.0f);
    }
    if (const auto count = log.count(); count != seen && rate > 0.0)
    {
        seen = count;
        lastSound = seconds;
        log.copyLatest (latest.data(), (int) latest.size());
        spectrum.measure (latest.data(), measured);
    }
    else if (seconds - lastSound > 0.1) std::fill (std::begin (measured), std::end (measured), -200.0f);     // the music program has stopped

    for (int b = 0; b < bars; ++b)
    {
        // Up at once, down at a steady pace: from top to bottom in half a second. Garbage in the sound (NaN) changes nothing.
        level[b] = juce::jmax (level[b] - passed * (float) rows * perRow / 0.5f, juce::jlimit (softest, 0.0f, measured[b]));
        const int now = juce::jlimit (0, rows, (int) ((level[b] - softest) / perRow));
        if (now == lit[b]) continue;
        const auto changed = segments (b, juce::jmin (now, lit[b]), juce::jmax (now, lit[b]));
        lit[b] = now;
        if (drawnFor > 0.0f) repaint ((changed.toFloat() / drawnFor).getSmallestIntegerContainer().expanded (1));
        else repaint();
    }
}

juce::Rectangle<int> Analyzer::segments (int which, int from, int to) const
{
    return { left + which * column, bottom - to * row, bar, (to - from) * row };
}

void Analyzer::drawPictures (float scale)
{
    drawnFor = scale;
    const int width = juce::roundToInt ((float) getWidth() * scale), height = juce::roundToInt ((float) getHeight() * scale);
    const float pitch = juce::jmax (1.0f, std::round (look::smallDots * scale));        // of the lettering, in pixels
    const int writing = (int) (7.0f * pitch), space = juce::roundToInt (3.0f * scale);

    column = (width - space) / bars;
    bar = juce::roundToInt (0.85f * (float) column);
    left = (width - bars * column + column - bar) / 2;
    row = (height - writing - 4 * space) / rows;
    segment = juce::jmax (2, juce::roundToInt (0.70f * (float) row));
    const int spare = height - writing - rows * row, gap = juce::roundToInt (0.38f * (float) spare);       // above, between and below
    bottom = height - writing - gap - (spare - gap) / 2;

    dark = juce::Image (juce::Image::ARGB, width, height, true);
    bright = juce::Image (juce::Image::ARGB, width, height, true);
    juce::Graphics off (dark), on (bright);
    look::sheen (off, dark.getBounds().toFloat());

    // The name covers the tops of the lowest notes, which no voice reaches
    const auto text = juce::Rectangle<float> ((float) left, (float) (bottom - rows * row + row - segment), (float) width, (float) writing);
    const int covered = left + (int) dots::widthOf (name.length(), pitch) + space, under = (int) text.getBottom() + space / 2;

    const int dot = juce::jmax (2, juce::roundToInt (1.6f * scale)), speck = (dot + 1) / 2;
    for (int b = 0; b < bars; ++b)
    {
        for (int r = 0; r < rows; ++r)
        {
            const auto cell = segments (b, r, r + 1).withTrimmedTop (row - segment);
            if (cell.getX() < covered && cell.getY() < under) continue;

            // Unlit, two lines of specks can just be made out
            off.setColour (juce::Colour (0xff63656f));
            for (const int y : { cell.getY() + segment / 4, cell.getY() + segment * 3 / 4 })
                for (int x = cell.getX() + (dot - speck) / 2; x + speck <= cell.getRight(); x += dot) off.fillRect (x, juce::jmin (y, cell.getBottom() - 1), speck, juce::jmax (1, segment / 4));

            // Lit, they nearly melt together, and shine a little on the glass around them
            on.setColour (juce::Colours::white.withAlpha (0.13f));
            on.fillRect (cell.withTop (cell.getY() - (row - segment)));
            on.setColour (juce::Colours::white);
            on.fillRect (cell);
            on.setColour (juce::Colour (0xff2c3350).withAlpha (0.20f));
            for (int x = cell.getX() + dot - 1; x < cell.getRight() - 1; x += dot) on.fillRect (x, cell.getY(), 1, segment);
            if (segment > 5) on.fillRect (cell.getX(), cell.getY() + segment / 2, bar, 1);
        }

        const auto below = juce::Rectangle<int> (left + b * column - column, bottom + gap, bar + 2 * column, writing).toFloat();
        if (kLabels[b][0] != 0) dots::draw (off, nullptr, kLabels[b], below, juce::Justification::centred, pitch, look::green, 3.0f);
        else
        {
            const float room = (float) (2 * column) - dots::widthOf (3, pitch) - 5.0f * pitch;      // between two labels
            const auto line = below.withSizeKeepingCentre (std::round (juce::jmin (0.62f * (float) bar, room)), pitch);
            const auto dash = line.withPosition (std::round (line.getX()), std::round (line.getY()));
            off.setColour (look::green.withMultipliedSaturation (2.2f).withAlpha (0.13f));
            for (const float reach : { 0.5f, 1.0f, 1.5f }) off.fillRect (dash.expanded (std::round (reach * pitch)));
            off.setColour (look::green);
            off.fillRect (dash);
        }
    }
    dots::draw (off, nullptr, name, text, juce::Justification::topLeft, pitch, look::white);
}

void Analyzer::paint (juce::Graphics& g)
{
    const dots::Pixels pixels (g, this);
    if (std::abs (pixels.scale - drawnFor) > 0.001f) drawPictures (pixels.scale);

    // Pixel for pixel, whatever the size of the window
    const auto place = juce::AffineTransform::scale (1.0f / pixels.scale).translated (pixels.snapX (0.0f), pixels.snapY (0.0f));
    g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
    g.drawImageTransformed (dark, place);
    for (int b = 0; b < bars; ++b)
        if (lit[b] > 0)
        {
            const auto part = segments (b, 0, lit[b]);
            g.drawImageTransformed (bright.getClippedImage (part), juce::AffineTransform::translation (part.getPosition().toFloat()).followedBy (place));
        }
}
