#include "Knob.h"
#include "DotText.h"
#include "Look.h"
#include "Panel.h"

static constexpr float kFrom = juce::degreesToRadians (-135.0f), kTo = juce::degreesToRadians (135.0f);

Knob::Knob (juce::AudioProcessorValueTreeState& state, const juce::String& parameter, const juce::String& name, int place)
    : Slider (RotaryVerticalDrag, NoTextBox), column (place), attachment (state, parameter, *this)
{
    setTitle (name);
    setRotaryParameters (kFrom, kTo, true);
    setMouseDragSensitivity (230);
    setDoubleClickReturnValue (true, 0.0);
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    setWantsKeyboardFocus (false);

    constexpr int reach = (int) panel::knobRadius + 6;
    setBounds (panel::knobX[column] - reach, panel::knobY - reach, 2 * reach, reach + panel::readoutDrop + panel::readoutHeight);
}

juce::Rectangle<float> Knob::readout() const
{
    return juce::Rectangle<int> (panel::readoutWidth, panel::readoutHeight)
               .withCentre ({ panel::knobX[column], panel::knobY + panel::readoutDrop }).translated (-getX(), -getY()).toFloat();
}

bool Knob::hitTest (int x, int y)
{
    const auto p = juce::Point<int> (x, y).toFloat();
    const juce::Point<float> middle ((float) (panel::knobX[column] - getX()), (float) (panel::knobY - getY()));
    return middle.getDistanceFrom (p) < panel::knobRadius || readout().contains (p);
}

void Knob::mouseEnter (const juce::MouseEvent& e)       { Slider::mouseEnter (e); repaint(); }
void Knob::mouseExit (const juce::MouseEvent& e)        { Slider::mouseExit (e); repaint(); }

double Knob::snapValue (double wanted, DragMode mode)
{
    if (mode == notDragging || juce::ModifierKeys::currentModifiers.isShiftDown()) return wanted;
    return std::round (wanted);
}

void Knob::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    const float turn = wheel.isReversed ? -wheel.deltaY : wheel.deltaY;
    if (! isEnabled() || juce::approximatelyEqual (turn, 0.0f)) return;

    const double range = getMaximum() - getMinimum();
    const double step = juce::ModifierKeys::currentModifiers.isShiftDown() ? 0.1 : range > 50.0 ? 2.0 : 1.0;
    const ScopedDragNotification gesture (*this);
    setValue (getValue() + (turn > 0.0f ? step : -step), juce::sendNotificationSync);
}

void Knob::paint (juce::Graphics& g)
{
    // The pointer: a slot milled into the cap and filled with black. Light comes from the upper left, so the lower right
    // wall of the slot catches it.
    const auto centre = panel::capCentre (panel::knobX[column]) - getPosition().toFloat();
    const float angle = kFrom + (float) valueToProportionOfLength (getValue()) * (kTo - kFrom);
    juce::Path slot;
    slot.startNewSubPath (centre.getPointOnCircumference (14.0f, angle));
    slot.lineTo (centre.getPointOnCircumference (31.5f, angle));
    const auto cut = [&] (juce::Colour colour, float width, float shift)
    {
        g.setColour (colour);
        g.strokePath (slot, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
                      juce::AffineTransform::translation (shift, shift));
    };
    cut (juce::Colours::white.withAlpha (0.80f), 5.6f, 0.65f);
    cut (juce::Colours::black.withAlpha (0.35f), 5.8f, -0.45f);
    cut (juce::Colour (0xff060607), 5.0f, 0.0f);
    cut (juce::Colour (0xff1d1d1f), 2.6f, 0.45f);

    const auto window = readout();
    look::sheen (g, window);
    dots::draw (g, this, getTextFromValue (getValue()), window.reduced (4.0f, 0.0f), juce::Justification::centred, look::largeDots, look::white,
                isMouseOverOrDragging() ? 2.0f : 1.0f);
}
