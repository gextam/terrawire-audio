#include "Deck.h"
#include "DotText.h"
#include "DeckData.h"

// Where things are, in window pixels: the same numbers as in skin/deck.py. The camera sees the lenses a little from the side.
static const juce::Point<float> kRecord { 74.9f, 54.0f }, kPlay { 151.1f, 54.0f }, kNoise { 393.8f, 54.0f }, kFeedback { 458.0f, 54.0f }, kHear { 522.2f, 54.0f }, kFiles { 584.4f, 54.0f };
static const juce::Rectangle<int> kDisplay { 192, 19, 162, 76 }, kMicrophone { 628, 27, 234, 26 }, kSpeaker { 628, 76, 234, 26 };
static const juce::Colour kRed { 0xffff3524 }, kGreen { 0xff35e06a }, kAmber { 0xffffb02e }, kBlue { 0xff3aa4ff };

//======================================================================================================================
LampButton::LampButton (const juce::String& name, Sign s, juce::Point<float> middle, float r, juce::Colour l)
    : Button (name), kind (s), radius (r), light (l)
{
    const int reach = juce::roundToInt (r * 2.1f);
    setBounds (juce::roundToInt (middle.x) - reach, juce::roundToInt (middle.y) - reach, 2 * reach, 2 * reach);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    setWantsKeyboardFocus (false);
    setMouseClickGrabsKeyboardFocus (false);
}

void LampButton::setLit (bool shouldBeLit)
{
    if (lit == shouldBeLit) return;
    lit = shouldBeLit;
    repaint();
}

bool LampButton::hitTest (int x, int y)
{
    return getLocalBounds().toFloat().getCentre().getDistanceFrom (juce::Point<int> (x, y).toFloat()) < radius + 8.0f;
}

/** Drawn around (0, 0), about 2 wide. */
juce::Path LampButton::sign() const
{
    juce::Path p;
    if (lit && (kind == Sign::record || kind == Sign::play)) p.addRoundedRectangle (-0.75f, -0.75f, 1.5f, 1.5f, 0.2f);
    else if (kind == Sign::record)              p.addEllipse (-0.8f, -0.8f, 1.6f, 1.6f);
    else if (kind == Sign::play)
    {
        juce::Path corners;
        corners.addTriangle (-0.62f, -0.9f, -0.62f, 0.9f, 0.98f, 0.0f);
        p = corners.createPathWithRoundedCorners (0.18f);
    }
    else if (kind == Sign::noise)
    {
        // A line that shakes at first and then comes to rest
        juce::Path line;
        line.startNewSubPath (-1.05f, 0.0f);
        for (const auto& [x, y] : { std::pair { -0.88f, 0.0f }, { -0.68f, -0.78f }, { -0.42f, 0.74f }, { -0.16f, -0.52f }, { 0.06f, 0.30f }, { 0.22f, 0.0f }, { 1.05f, 0.0f } }) line.lineTo (x, y);
        juce::PathStrokeType (0.24f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (p, line, {}, 10.0f);
    }
    else if (kind == Sign::feedback)
    {
        // Going round in circles, crossed out
        juce::Path way, bar, crossed;
        way.addCentredArc (0.0f, 0.0f, 0.84f, 0.84f, 0.0f, 1.15f, 6.40f, true);
        juce::PathStrokeType (0.22f).createStrokedPath (p, way, {}, 10.0f);
        p.addTriangle (0.04f, -1.26f, 0.04f, -0.42f, 0.68f, -0.84f);
        bar.startNewSubPath (-0.98f, 0.98f);
        bar.lineTo (0.98f, -0.98f);
        juce::PathStrokeType (0.20f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded).createStrokedPath (crossed, bar, {}, 10.0f);
        p.addPath (crossed);
    }
    else if (kind == Sign::hear)
    {
        juce::Path bow;
        bow.addCentredArc (0.0f, 0.12f, 0.86f, 0.90f, 0.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
        juce::PathStrokeType (0.26f).createStrokedPath (p, bow, {}, 10.0f);
        p.addRoundedRectangle (-1.02f, 0.08f, 0.50f, 0.86f, 0.18f);
        p.addRoundedRectangle (0.52f, 0.08f, 0.50f, 0.86f, 0.18f);
    }
    else
    {
        p.addRoundedRectangle (-1.0f, -0.52f, 2.0f, 1.34f, 0.16f);
        p.addRoundedRectangle (-1.0f, -0.82f, 0.92f, 0.60f, 0.16f);
    }
    return p;
}

void LampButton::paintButton (juce::Graphics& g, bool isOver, bool isDown)
{
    const auto middle = getLocalBounds().toFloat().getCentre();
    const auto lens = juce::Rectangle<float> (2.0f * radius, 2.0f * radius).withCentre (middle);

    if (lit)
    {
        // What the lamp throws on the metal around it, and the lamp behind the lens
        const auto all = getLocalBounds().toFloat();
        juce::ColourGradient spill (light.withAlpha (0.75f), middle.x, middle.y, light.withAlpha (0.0f), all.getRight(), middle.y, true);
        spill.addColour (0.55, light.withAlpha (0.38f));
        g.setGradientFill (spill);
        g.fillEllipse (all);

        juce::ColourGradient lamp (light.interpolatedWith (juce::Colours::white, 0.55f), middle.x, middle.y,
                                   light.withMultipliedBrightness (0.72f).withAlpha (0.88f), lens.getRight(), middle.y, true);
        lamp.addColour (0.55, light);
        g.setGradientFill (lamp);
        g.fillEllipse (lens);
    }
    if (isDown || isOver)
    {
        g.setColour (isDown ? juce::Colours::black.withAlpha (0.30f) : juce::Colours::white.withAlpha (0.09f));
        g.fillEllipse (lens);
    }

    const auto place = juce::AffineTransform::scale (radius * 0.40f).translated (middle.x, middle.y + (isDown ? 0.6f : 0.0f));
    const auto shape = sign();
    if (! lit)
    {
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillPath (shape, place.translated (0.0f, -0.8f));
    }
    g.setColour (lit ? juce::Colour (0xff140a06).withAlpha (0.88f) : juce::Colour (0xffe9e4da).withAlpha (isEnabled() ? 0.88f : 0.35f));
    g.fillPath (shape, place);
}

//======================================================================================================================
static juce::String clock (double seconds)
{
    const int tenths = (int) (seconds * 10.0), minutes = tenths / 600;
    const auto rest = juce::String (tenths / 10 % 60).paddedLeft ('0', 2);
    if (minutes < 60) return juce::String (minutes) + ":" + rest + "." + juce::String (tenths % 10);
    return juce::String (minutes / 60) + ":" + juce::String (minutes % 60).paddedLeft ('0', 2) + ":" + rest;
}

Display::Display (Studio& s) : studio (s)
{
    setTitle ("Display");
    setTooltip ("Drag the take from here into a track of your music program, or into a folder");
}

void Display::refresh()
{
    const auto take = studio.take();
    const bool exists = take.existsAsFile();
    const auto trouble = studio.trouble();
    const auto& filter = studio.feedbackFilter();
    const auto doing = filter.state();
    const bool learns = studio.isHearing() && (doing == FeedbackFilter::State::waiting || doing == FeedbackFilter::State::learning);
    const int gaps = studio.gapsInTake();

    if (studio.isRecording() || studio.isPlaying()) justSaved = false;
    else if (wasRecording) justSaved = true;
    wasRecording = studio.isRecording();

    juce::String newState = justSaved ? "SAVED" : "READY", newDetail = exists ? take.getFileNameWithoutExtension() : juce::String ("Press RECORD");
    bool newDot = false;
    if (studio.isRecording())
    {
        newState = "RECORDING";
        newDot = juce::Time::getMillisecondCounter() / 500 % 2 == 0;
        if (studio.isTooLoud()) newDetail = "Mic too loud";
    }
    else if (studio.isPlaying())   newState = "PLAYING";
    else if (trouble.isNotEmpty()) { newState = {}; newDetail = trouble; }
    else if (learns)               newState = "LEARNING";
    else if (studio.isHearing() && filter.turnedDown() < -8.0f) { newState = "WHISTLE"; newDetail = "Turn it down"; }
    if (learns && trouble.isEmpty() && ! studio.isPlaying()) newDetail = "Quiet please";
    if (gaps > 0 && newState.isNotEmpty() && newDetail == take.getFileNameWithoutExtension())
        newDetail = newDetail.fromLastOccurrenceOf (" ", false, false) + ", " + juce::String (gaps) + (gaps == 1 ? " gap" : " gaps");

    const auto newTime = clock (studio.seconds());
    if (newTime == time && newState == state && newDetail == detail && newDot == dot) return;
    time = newTime;
    state = newState;
    detail = newDetail;
    dot = newDot;
    setMouseCursor (exists && ! studio.isRecording() ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
    repaint();
}

void Display::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();

    look::sheen (g, area);
    const auto words = area.withTrimmedLeft (10.0f).withTrimmedRight (4.0f);
    dots::draw (g, this, time, words.withHeight (36.0f), juce::Justification::centredLeft, 3.2f, look::white);
    const auto line = [&] (int k) { return words.withY (36.0f + 17.0f * (float) k).withHeight (14.0f); };
    if (state.isNotEmpty())
    {
        dots::draw (g, this, state, line (0), juce::Justification::centredLeft, look::smallDots, look::white);
        dots::draw (g, this, detail, line (1), juce::Justification::centredLeft, look::smallDots, look::white);
    }
    else
    {
        const auto lines = dots::wrap (detail, dots::charactersIn (words.getWidth(), dots::Pixels (g, this).whole (look::smallDots)));
        for (int k = 0; k < juce::jmin (2, lines.size()); ++k) dots::draw (g, this, lines[k], line (k), juce::Justification::centredLeft, look::smallDots, look::white);
    }
    if (dot)
    {
        g.setColour (kRed);
        g.fillEllipse (juce::Rectangle<float> (8.0f, 8.0f).withCentre ({ area.getRight() - 14.0f, line (0).getCentreY() }));
    }
}

void Display::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging || e.getDistanceFromDragStart() < 6 || studio.isRecording() || ! studio.take().existsAsFile()) return;
    dragged = true;                                     // the mouse ends up elsewhere, so no tooltip until it is back
    dragging = juce::DragAndDropContainer::performExternalDragDropOfFiles ({ studio.take().getFullPathName() }, false, this,
                                                                           [safe = juce::Component::SafePointer<Display> (this)] { if (safe != nullptr) safe->dragging = false; });
}

//======================================================================================================================
DeviceList::DeviceList (Studio& s, bool isForMicrophone) : studio (s), microphone (isForMicrophone)
{
    setTitle (microphone ? "Microphone" : "Speaker");
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    setWantsKeyboardFocus (false);
    setMouseClickGrabsKeyboardFocus (false);
}

DeviceList::~DeviceList()
{
    juce::PopupMenu::dismissAllActiveMenus();
}

void DeviceList::refresh()
{
    const auto& port = microphone ? studio.microphone() : studio.loudspeaker();
    const auto name = port.exists() ? port.name : juce::String ("None");
    const bool free = ! studio.isRecording();
    if (name == shown && free == isEnabled()) return;
    shown = name;
    setTooltip (free ? name : "Stop recording first");
    setEnabled (free);
    repaint();
}

void DeviceList::paint (juce::Graphics& g)
{
    // "Focusrite USB ASIO: Output 1 + 2" or, as there is no room for it, "Focusrite 1 + 2"
    const auto channel = shown.fromFirstOccurrenceOf (": ", false, false);
    const auto shorter = channel.isEmpty() ? shown : shown.upToFirstOccurrenceOf (" ", false, false) + " " + channel.replace ("Input ", {}).replace ("Output ", {});
    look::choice (g, *this, shown, shorter, isEnabled());
}

void DeviceList::openList()
{
    if (! isEnabled()) return;
    auto ports = microphone ? studio.microphones() : studio.loudspeakers();
    const auto now = microphone ? studio.microphone() : studio.loudspeaker();
    juce::PopupMenu list;
    list.setLookAndFeel (&menus);
    bool asio = false;
    for (int k = 0; k < (int) ports.size(); ++k)
    {
        const auto& p = ports[(size_t) k];
        if (p.isAsio() && ! asio && k > 0) list.addSeparator();
        asio = p.isAsio();
        list.addItem (k + 1, p.name, true, p == now);
    }

    list.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMinimumWidth (getWidth()).withMaximumNumColumns (1),
                        [safe = juce::Component::SafePointer<DeviceList> (this), ports = std::move (ports)] (int picked)
                        {
                            if (safe == nullptr || picked <= 0) return;
                            const auto& port = ports[(size_t) (picked - 1)];
                            juce::MouseCursor::showWaitCursor();
                            if (safe->microphone) safe->studio.setMicrophone (port);
                            else safe->studio.setLoudspeaker (port);
                            juce::MouseCursor::hideWaitCursor();
                            safe->refresh();
                            if (safe->onChoice) safe->onChoice();
                        });
}

std::unique_ptr<juce::AccessibilityHandler> DeviceList::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::comboBox,
                                                         juce::AccessibilityActions().addAction (juce::AccessibilityActionType::press, [this] { openList(); }));
}

//======================================================================================================================
Deck::Deck (Studio& s)
    : studio (s),
      picture (juce::ImageFileFormat::loadFrom (DeckData::deck_jpg, DeckData::deck_jpgSize)),
      record ("Record", LampButton::Sign::record, kRecord, 24.0f, kRed),
      play ("Play", LampButton::Sign::play, kPlay, 17.0f, kGreen),
      noise ("Noise filter", LampButton::Sign::noise, kNoise, 17.0f, kBlue),
      feedback ("Feedback filter", LampButton::Sign::feedback, kFeedback, 17.0f, kBlue),
      hear ("Hear myself", LampButton::Sign::hear, kHear, 17.0f, kAmber),
      files ("Files", LampButton::Sign::files, kFiles, 17.0f, kAmber),
      display (s), microphone (s, true), speaker (s, false)
{
    setOpaque (true);
    setSize (width, height);
    display.setBounds (kDisplay.reduced (3));
    microphone.setBounds (kMicrophone);
    speaker.setBounds (kSpeaker);
    for (auto* c : std::initializer_list<juce::Component*> { &record, &play, &noise, &feedback, &hear, &files, &display, &microphone, &speaker }) addAndMakeVisible (c);

    record.setTooltip ("Record your finished voice (R)");
    play.setTooltip ("Play the latest take (space bar)");
    noise.setTooltip ("Takes out fans, hiss, hum and typing. With it you hear yourself a little later");
    feedback.setTooltip ("Keeps the speakers from howling while you hear yourself. A short hiss tells it what your room sounds like");
    files.setTooltip ("Show the takes in their folder");

    record.onClick = [this] { toggleRecording(); };
    play.onClick = [this] { togglePlaying(); };
    files.onClick = [this] { showFiles(); };
    noise.onClick = [this]
    {
        studio.setNoiseFilter (! studio.hasNoiseFilter());
        refresh();
        if (onChange) onChange();
    };
    feedback.onClick = [this]
    {
        studio.setFeedbackFilter (! studio.hasFeedbackFilter());
        refresh();
        if (onChange) onChange();
    };
    hear.onClick = [this]
    {
        studio.setHearing (! studio.isHearing());
        refresh();
        if (onChange) onChange();
    };
    microphone.onChoice = speaker.onChoice = [this] { if (onChange) onChange(); };

    refresh();
    startTimerHz (30);
}

void Deck::toggleRecording()
{
    if (studio.isRecording()) studio.stopRecording();
    else studio.record();
    refresh();
}

void Deck::togglePlaying()
{
    if (studio.isRecording()) return;
    if (studio.isPlaying()) studio.stopPlaying();
    else studio.play();
    refresh();
}

void Deck::showFiles()
{
    if (const auto take = studio.take(); take.existsAsFile()) take.revealToUser();
    else if (studio.folder().createDirectory().wasOk()) studio.folder().startAsProcess();
}

void Deck::refresh()
{
    record.setLit (studio.isRecording());
    play.setLit (studio.isPlaying());
    play.setEnabled (! studio.isRecording());
    noise.setLit (studio.hasNoiseFilter());
    feedback.setLit (studio.hasFeedbackFilter());
    hear.setLit (studio.isHearing());
    hear.setTooltip (studio.hasFeedbackFilter() ? "Hear yourself while you speak or sing. After moving the mic or turning up the speakers, press it off and on again"
                                                : "Hear yourself while you speak or sing. Wear headphones, or the speakers will howl");
    display.refresh();
    microphone.refresh();
    speaker.refresh();
}

void Deck::paint (juce::Graphics& g)
{
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImage (picture, getLocalBounds().toFloat());
}
