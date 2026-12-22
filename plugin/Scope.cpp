#include "Look.h"
#include "Scope.h"

Scope::Scope (const WaveLog& l, juce::String n, juce::Colour p, juce::Colour a)
    : log (l), name (std::move (n)), peak (p), average (a)
{
    setTitle (name + " waveform");
    setInterceptsMouseClicks (false, false);
}

void Scope::advance (double seconds)
{
    // Sound arrives in lumps, one per audio buffer. The picture moves at a steady pace behind the newest slice and only
    // jumps if it has fallen half a second behind.
    const double newest = (double) log.count();
    if (! started)
    {
        started = true;
        head = newest;
        last = seconds;
        repaint();
        return;
    }

    // A fast screen refreshes 240 times a second, which would only keep the computer busy
    if (seconds - last < 1.0 / 75.0) return;

    const double before = head, step = juce::jlimit (0.0, 0.25, seconds - last) * WaveLog::slicesPerSecond;
    last = seconds;

    // Run slightly faster or slower to stay about one buffer behind instead of drifting
    const double behind = newest - head;
    head += step * (behind > 40.0 ? 1.05 : behind < 8.0 ? 0.95 : 1.0);
    if (newest - head > 0.5 * WaveLog::slicesPerSecond) head = newest - 0.25 * WaveLog::slicesPerSecond;
    head = juce::jmin (head, newest);

    if (std::abs (head - before) > 0.2) repaint();
}

void Scope::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();
    const float middle = area.getCentreY(), reach = area.getHeight() * 0.5f - 5.0f;

    g.setColour (look::grid);
    for (int k = -2; k <= 2; ++k) g.fillRect (area.getX(), middle + (float) k * 0.5f * reach - 0.5f, area.getWidth(), 1.0f);
    for (float x = area.getRight() - 56.0f; x > area.getX(); x -= 56.0f) g.fillRect (x, area.getY(), 1.0f, area.getHeight());   // half a second

    // One column of pixels per group of slices. Groups are counted from the start of the recording, not from the edge of
    // the window, so that shapes keep their form while they travel.
    const double right = head / slicesPerColumn;
    const auto lastColumn = (juce::int64) std::floor (right);
    const float offset = (float) (right - (double) lastColumn);
    const int columns = getWidth() + 2;

    peakShape.clear();
    averageShape.clear();
    peakShape.preallocateSpace (columns * 6 + 16);
    averageShape.preallocateSpace (columns * 6 + 16);

    std::array<WaveLog::Slice, 1024> strip;
    const int shown = juce::jmin (columns, (int) strip.size());
    for (int k = 0; k < shown; ++k)
    {
        const auto first = (lastColumn - shown + k) * (juce::int64) slicesPerColumn;
        WaveLog::Slice s;
        if (first >= 0 && (juce::int64) log.count() - first < (juce::int64) WaveLog::capacity - 8)
            for (juce::uint32 i = 0; i < slicesPerColumn; ++i)
            {
                const auto v = log.get ((juce::uint32) first + i);
                s.low = juce::jmin (s.low, v.low);
                s.high = juce::jmax (s.high, v.high);
                s.average = juce::jmax (s.average, v.average);
            }
        strip[(size_t) k] = s;
    }

    // Quiet parts are lifted a little, so that ordinary speech fills the window and a whisper still shows
    const auto toHeight = [reach] (float v) { return std::copysign (std::pow (juce::jmin (1.0f, std::abs (v)), 0.7f), v) * reach; };
    const auto xOf = [&] (int k) { return area.getRight() - offset - (float) (shown - 1 - k); };

    const auto outline = [&] (juce::Path& path, auto&& top, auto&& bottom)
    {
        path.startNewSubPath (xOf (0), middle);
        for (int k = 0; k < shown; ++k) path.lineTo (xOf (k), middle - juce::jmax (0.6f, toHeight (top (strip[(size_t) k]))));
        for (int k = shown; --k >= 0;)  path.lineTo (xOf (k), middle + juce::jmax (0.6f, toHeight (bottom (strip[(size_t) k]))));
        path.closeSubPath();
    };
    outline (peakShape, [] (const WaveLog::Slice& s) { return s.high; }, [] (const WaveLog::Slice& s) { return -s.low; });
    outline (averageShape, [] (const WaveLog::Slice& s) { return s.average; }, [] (const WaveLog::Slice& s) { return s.average; });

    for (const float glow : { 5.0f, 2.4f })
    {
        g.setColour (peak.withAlpha (0.13f));
        g.strokePath (peakShape, juce::PathStrokeType (glow));
    }
    g.setColour (peak);
    g.fillPath (peakShape);
    g.setColour (average);
    g.fillPath (averageShape);

    look::sheen (g, area);

    // The name, on its own dark ground so that it stays legible over a loud passage
    const juce::Rectangle<float> plate (6.0f, 6.0f, juce::GlyphArrangement::getStringWidth (look::bold (13.0f, 0.06f), name) + 12.0f, 18.0f);
    g.setColour (look::glass.withAlpha (0.85f));
    g.fillRoundedRectangle (plate, 3.0f);
    g.setFont (look::bold (13.0f, 0.06f));
    g.setColour (average);
    g.drawText (name, plate, juce::Justification::centred, false);
}
