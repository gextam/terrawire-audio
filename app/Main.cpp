// TERRAWIRE AUDIO as a program of its own: the window and what it remembers.
#include "Front.h"

#include <juce_data_structures/juce_data_structures.h>

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dwmapi.h>
#pragma comment (lib, "dwmapi.lib")

/** Fits the front to the size of the window, without ever stretching it. */
struct Frame final : juce::Component
{
    explicit Frame (const juce::File& folder) : front (folder)
    {
        setOpaque (true);
        addAndMakeVisible (front);
        setSize (Front::width, Front::height);
    }

    void paint (juce::Graphics& g) override             { g.fillAll (juce::Colours::black); }
    void resized() override
    {
        const float scale = juce::jmin ((float) getWidth() / (float) Front::width, (float) getHeight() / (float) Front::height);
        front.setTransform (juce::AffineTransform::scale (scale).translated (0.5f * ((float) getWidth() - scale * (float) Front::width),
                                                                             0.5f * ((float) getHeight() - scale * (float) Front::height)));
    }

    Front front;
};

/** Keeps the front's proportions while the window is resized. The title bar and the borders do not count. */
struct Shape final : juce::ComponentBoundsConstrainer
{
    explicit Shape (juce::Component& w) : window (w)
    {
        setFixedAspectRatio ((double) Front::width / Front::height);
        setMinimumSize (Front::width / 2, Front::height / 2);
        setMaximumSize (Front::width * 3, Front::height * 3);
    }

    void checkBounds (juce::Rectangle<int>& bounds, const juce::Rectangle<int>& before, const juce::Rectangle<int>& limits, bool top, bool left, bool bottom, bool right) override
    {
        juce::BorderSize<int> edges;
        if (auto* peer = window.getPeer())
            if (const auto size = peer->getFrameSizeIfPresent()) edges = *size;
        auto content = edges.subtractedFrom (bounds);
        ComponentBoundsConstrainer::checkBounds (content, edges.subtractedFrom (before), limits, top, left, bottom, right);
        bounds = edges.addedTo (content);
    }

    juce::Component& window;
};

//======================================================================================================================
class Window final : public juce::DocumentWindow
{
public:
    Window() : DocumentWindow ("TERRAWIRE AUDIO", juce::Colours::black, minimiseButton | closeButton)
    {
        juce::PropertiesFile::Options where;
        where.applicationName = where.folderName = "TERRAWIRE AUDIO";
        where.filenameSuffix = ".settings";
        settings = std::make_unique<juce::PropertiesFile> (where);

        auto content = std::make_unique<Frame> (juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("TERRAWIRE AUDIO"));
        front = &content->front;
        setUsingNativeTitleBar (true);
        setContentOwned (content.release(), true);
        setResizable (true, false);
        setConstrainer (&shape);

        juce::MemoryBlock knobs;
        if (knobs.fromBase64Encoding (settings->getValue ("knobs"))) front->processor.setStateInformation (knobs.getData(), (int) knobs.getSize());
        front->studio.setNoiseFilter (settings->getBoolValue ("noise filter", true));
        front->studio.setFeedbackFilter (settings->getBoolValue ("feedback filter", true));
        front->studio.setHearing (settings->getBoolValue ("hearing", false));
        front->studio.setGains (settings->getXmlValue ("gains").get());
        front->deck.onChange = [this] { save(); };

        if (! restoreWindowStateFromString (settings->getValue ("window")))
        {
            const auto screen = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userBounds.toNearestInt();
            const double fit = juce::jmin (1.0, screen.getHeight() * 0.92 / Front::height, screen.getWidth() * 0.96 / Front::width);
            centreWithSize (juce::roundToInt (Front::width * fit), juce::roundToInt (Front::height * fit));
        }
        setVisible (true);
        const BOOL dark = TRUE;
        DwmSetWindowAttribute ((HWND) getWindowHandle(), 20, &dark, sizeof (dark));     // a dark title bar, where Windows knows how
        front->grabKeyboardFocus();

        // Devices can take a second to start, so show the window first
        juce::Timer::callAfterDelay (60, [safe = SafePointer<Window> (this)]
        {
            if (safe != nullptr)
                safe->front->studio.open (Port::fromXml (safe->settings->getXmlValue ("microphone").get()), Port::fromXml (safe->settings->getXmlValue ("speaker").get()));
        });
    }

    ~Window() override
    {
        front->studio.stopRecording();
        save();
    }

    void closeButtonPressed() override                  { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }

private:
    void save()
    {
        juce::MemoryBlock knobs;
        front->processor.getStateInformation (knobs);
        settings->setValue ("knobs", knobs.toBase64Encoding());
        settings->setValue ("noise filter", front->studio.hasNoiseFilter());
        settings->setValue ("feedback filter", front->studio.hasFeedbackFilter());
        settings->setValue ("hearing", front->studio.isHearing());
        settings->setValue ("gains", front->studio.gains().get());
        settings->setValue ("window", getWindowStateAsString());
        if (const auto& p = front->studio.wantedMicrophone(); p.exists()) settings->setValue ("microphone", p.toXml ("PORT").get());
        if (const auto& p = front->studio.wantedLoudspeaker(); p.exists()) settings->setValue ("speaker", p.toXml ("PORT").get());
        settings->saveIfNeeded();
    }

    std::unique_ptr<juce::PropertiesFile> settings;
    Shape shape { *this };
    Front* front = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Window)
};

//======================================================================================================================
class TerrawireApp final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return JUCE_APPLICATION_NAME_STRING; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override          { return false; }

    void initialise (const juce::String&) override      { window = std::make_unique<Window>(); }
    void anotherInstanceStarted (const juce::String&) override
    {
        if (window == nullptr) return;
        window->setMinimised (false);
        window->toFront (true);
    }
    void systemRequestedQuit() override                 { quit(); }
    void shutdown() override                            { window.reset(); }

private:
    std::unique_ptr<Window> window;
};

START_JUCE_APPLICATION (TerrawireApp)
