#include "Selector.h"

Selector::Selector (juce::AudioProcessorValueTreeState& state, const juce::String& id)
    : parameter (*state.getParameter (id)),
      names (parameter.getAllValueStrings()),
      attachment (parameter, [this] (float value)
      {
          choice = juce::jlimit (0, names.size() - 1, juce::roundToInt (value));
          repaint();
          if (onChange) onChange();
      })
{
    setTitle (parameter.getName (32));
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    setWantsKeyboardFocus (false);
    attachment.sendInitialUpdate();
}

Selector::~Selector()
{
    juce::PopupMenu::dismissAllActiveMenus();
}

void Selector::setRelevant (bool b)
{
    if (relevant == b) return;
    relevant = b;
    repaint();
}

void Selector::paint (juce::Graphics& g)
{
    look::choice (g, *this, names[choice], names[choice].replace ("Pentatonic", "Penta.").replace ("Harmonic", "Harm."), relevant || isMouseOver());
}

void Selector::openList()
{
    juce::PopupMenu list;
    list.setLookAndFeel (&menus);
    for (int k = 0; k < names.size(); ++k) list.addItem (k + 1, names[k], true, k == choice);

    // The list opens inside the plugin's own window, which every host copes with
    list.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withParentComponent (getTopLevelComponent())
                            .withMinimumWidth (getWidth()).withMaximumNumColumns (1)
                            .withPreferredPopupDirection (juce::PopupMenu::Options::PopupDirection::downwards),
                        [safe = juce::Component::SafePointer<Selector> (this)] (int picked)
                        {
                            if (safe != nullptr && picked > 0) safe->attachment.setValueAsCompleteGesture ((float) (picked - 1));
                        });
}

void Selector::mouseDown (const juce::MouseEvent&)
{
    openList();
}

void Selector::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    const float turn = wheel.isReversed ? -wheel.deltaY : wheel.deltaY;
    if (juce::approximatelyEqual (turn, 0.0f)) return;
    const int next = juce::jlimit (0, names.size() - 1, choice + (turn > 0.0f ? -1 : 1));
    if (next != choice) attachment.setValueAsCompleteGesture ((float) next);
}

std::unique_ptr<juce::AccessibilityHandler> Selector::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::comboBox,
                                                         juce::AccessibilityActions().addAction (juce::AccessibilityActionType::press, [this] { openList(); }));
}
