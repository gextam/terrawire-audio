// The lower unit of the app: record, play, the filters, hear yourself, and which microphone and speaker to use. Like the front
// panel it is a picture (assets/deck.jpg, made by skin/deck.py) with everything that changes drawn on top.
#pragma once

#include "Look.h"
#include "Studio.h"

/** A push button with a lens that lights up. */
class LampButton final : public juce::Button
{
public:
    enum class Sign { record, play, noise, feedback, hear, files };

    LampButton (const juce::String& name, Sign, juce::Point<float> middle, float radius, juce::Colour light);

    /** A lit record or play button shows a stop sign. */
    void setLit (bool);
    bool isLit() const noexcept                         { return lit; }

    bool hitTest (int x, int y) override;
    void paintButton (juce::Graphics&, bool isOver, bool isDown) override;

private:
    juce::Path sign() const;

    const Sign kind;
    const float radius;
    const juce::Colour light;
    bool lit = false;
};

//======================================================================================================================
/** Shows the time and what is going on. The latest take can be dragged out of it, into a track or a folder. */
class Display final : public juce::Component,
                      public juce::SettableTooltipClient
{
public:
    explicit Display (Studio&);

    void refresh();
    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override   { dragged = false; }
    juce::String getTooltip() override                  { return dragged ? juce::String() : SettableTooltipClient::getTooltip(); }

private:
    Studio& studio;
    juce::String time, state, detail;                   // without a state, the detail is a warning
    bool dot = false, dragging = false, dragged = false, wasRecording = false, justSaved = false;
};

//======================================================================================================================
/** Shows the microphone or the speaker in use. Click it to choose another. */
class DeviceList final : public juce::Component,
                         public juce::SettableTooltipClient
{
public:
    DeviceList (Studio&, bool isForMicrophone);
    ~DeviceList() override;

    std::function<void()> onChoice;

    void refresh();
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override   { openList(); }
    void mouseEnter (const juce::MouseEvent&) override  { repaint(); }
    void mouseExit (const juce::MouseEvent&) override   { repaint(); }
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
    void openList();

    Studio& studio;
    const bool microphone;
    juce::String shown;
    look::Menus menus;
};

//======================================================================================================================
class Deck final : public juce::Component,
                   private juce::Timer
{
public:
    static constexpr int width = 900, height = 126;

    explicit Deck (Studio&);

    /** The user has chosen something that should be remembered. */
    std::function<void()> onChange;

    void toggleRecording();
    void togglePlaying();

    void refresh();
    void paint (juce::Graphics&) override;

private:
    void timerCallback() override                       { refresh(); }
    void showFiles();

    Studio& studio;
    const juce::Image picture;
    LampButton record, play, noise, feedback, hear, files;
    Display display;
    DeviceList microphone, speaker;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Deck)
};
