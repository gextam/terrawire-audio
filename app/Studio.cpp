#include "Studio.h"

/** Leaves sound below 0.9 exactly as it is and bends what is louder, so that it never reaches 1 and cracks. */
static void soften (float* x, int numSamples) noexcept
{
    for (int i = 0; i < numSamples; ++i)
        if (const float over = std::abs (x[i]) - 0.9f; over > 0.0f) x[i] = std::copysign (0.9f + 0.0999f * over / (0.0999f + over), x[i]);
}

//======================================================================================================================
std::unique_ptr<juce::XmlElement> Port::toXml (const juce::String& tag) const
{
    auto xml = std::make_unique<juce::XmlElement> (tag);
    xml->setAttribute ("name", name);
    if (isAsio()) { xml->setAttribute ("driver", driver); xml->setAttribute ("channel", channel); }
    else xml->setAttribute ("id", id);
    return xml;
}

Port Port::fromXml (const juce::XmlElement* xml)
{
    if (xml == nullptr) return {};
    return { xml->getStringAttribute ("name"), xml->getStringAttribute ("driver"), xml->getStringAttribute ("id"), xml->getIntAttribute ("channel") };
}

//======================================================================================================================
Studio::Studio (TerrawireProcessor& p, const juce::File& folder)
    : processor (p), directory (folder), latest (takes::latest (folder)), length (takes::secondsIn (latest)), levels (32, 0.0f),
      asioDrivers (juce::AudioIODeviceType::createAudioIODeviceType_ASIO()),
      quickWindows (juce::AudioIODeviceType::createAudioIODeviceType_WASAPI (juce::WASAPIDeviceMode::sharedLowLatency)),
      plainWindows (juce::AudioIODeviceType::createAudioIODeviceType_WASAPI (juce::WASAPIDeviceMode::shared))
{
    disk.startThread();
}

Studio::~Studio()
{
    stopTimer();
    stopRecording();
    player.stop();
    mic.reset();
    asio.close();
    speaker.close();
}

//---- What there is ---------------------------------------------------------------------------------------------------
/** What an ASIO channel is called, or a pair of them: "Output 1 + 2". */
static juce::String channelName (const juce::String& driver, const juce::StringArray& channels, int first, bool pair)
{
    auto name = driver + ": " + channels[first].trim();
    if (pair && first + 1 < channels.size()) name << " + " << channels[first + 1].trim().fromLastOccurrenceOf (" ", false, false);
    return name;
}

/** ASIO drivers only tell what channels they have once they are running; until then there is just the driver to choose. */
static void addAsio (std::vector<Port>& list, juce::AudioIODeviceType* drivers, juce::AudioIODevice* running, bool inputs)
{
    if (drivers == nullptr) return;
    drivers->scanForDevices();
    for (const auto& driver : drivers->getDeviceNames())
    {
        juce::StringArray channels;
        if (running != nullptr && running->getName() == driver) channels = inputs ? running->getInputChannelNames() : running->getOutputChannelNames();
        if (channels.isEmpty()) list.push_back ({ driver, driver, {}, 0 });
        for (int k = 0; k < channels.size(); k += inputs ? 1 : 2) list.push_back ({ channelName (driver, channels, k, ! inputs), driver, {}, k });
    }
}

/** Without the number that Windows puts in front of a device it has met before, as in "Speakers (2- Focusrite USB Audio)". */
static juce::String tidy (const juce::String& name)
{
    const auto maker = name.fromFirstOccurrenceOf ("(", false, false), number = maker.upToFirstOccurrenceOf ("- ", false, false);
    return number.isNotEmpty() && number.containsOnly ("0123456789") ? name.replace ("(" + number + "- ", "(") : name;
}

std::vector<Port> Studio::microphones() const
{
    std::vector<Port> list;
    for (const auto& m : Microphone::list()) list.push_back ({ tidy (m.name), {}, m.id, 0 });
    addAsio (list, asioDrivers.get(), asio.device.get(), true);
    return list;
}

std::vector<Port> Studio::loudspeakers() const
{
    std::vector<Port> list;
    plainWindows->scanForDevices();
    for (const auto& name : plainWindows->getDeviceNames (false)) list.push_back ({ tidy (name), {}, name, 0 });
    addAsio (list, asioDrivers.get(), asio.device.get(), false);
    return list;
}

//---- Connecting ------------------------------------------------------------------------------------------------------
void Studio::open (const Port& wantedIn, const Port& wantedOut)
{
    in = wishIn = wantedIn;
    out = wishOut = wantedOut;
    connect();
    if (faultIn.isNotEmpty()) in = {};                  // not there today: take what Windows prefers
    if (faultOut.isNotEmpty()) out = {};
    connect();
    startTimer (100);
}

void Studio::connect()
{
    // Never start an ASIO driver that nobody asked for
    if (! in.exists())
        if (const auto list = microphones(); ! list.empty() && ! list.front().isAsio()) in = list.front();
    if (! out.exists())
        if (const auto list = loudspeakers(); ! list.empty() && ! list.front().isAsio()) out = list.front();

    if (! in.isAsio() && ! out.isAsio()) asio.close();
    else if (asio.device == nullptr)
    {
        const auto fault = openAsio();
        if (in.isAsio()) faultIn = fault;
        if (out.isAsio()) faultOut = fault;
    }

    if (! in.isAsio() && mic == nullptr) faultIn = in.exists() ? openMicrophone() : "No mic found";
    if (! out.isAsio() && speaker.device == nullptr) faultOut = out.exists() ? openLoudspeaker() : juce::String();
}

juce::String Studio::openAsio()
{
    const auto driver = in.isAsio() ? in.driver : out.driver;
    asio.close();
    asioDrivers->scanForDevices();
    asio.device.reset (asioDrivers->createDevice (driver, driver));
    if (asio.device == nullptr) return "ASIO driver is missing";

    auto& d = *asio.device;
    juce::BigInteger inputs, outputs;
    if (in.isAsio() && in.channel < d.getInputChannelNames().size()) inputs.setBit (in.channel);
    if (out.isAsio()) outputs.setRange (out.channel, juce::jmin (2, d.getOutputChannelNames().size() - out.channel), true);

    // Keep the speed the interface already runs at: other programs may be using it
    const double wanted = d.getCurrentSampleRate() >= 44100.0 ? d.getCurrentSampleRate() : 48000.0;
    if (inputs.isZero() && outputs.isZero() || d.open (inputs, outputs, wanted, d.getDefaultBufferSize()).isNotEmpty())
    {
        asio.close();
        return "ASIO device is missing";
    }

    if (in.isAsio()) in.name = channelName (driver, d.getInputChannelNames(), in.channel, false);
    if (out.isAsio()) out.name = channelName (driver, d.getOutputChannelNames(), out.channel, true);
    d.start (&asio);
    return {};
}

juce::String Studio::openMicrophone()
{
    auto fresh = std::make_unique<Microphone> (in.id, static_cast<Microphone::Client&> (*this));
    if (fresh->error().isNotEmpty()) return fresh->error();
    prepareEffects (fresh->sampleRate(), fresh->blockSize(), false);
    bridge.setInput (fresh->sampleRate(), fresh->blockSize());
    mic = std::move (fresh);
    mic->start();
    return {};
}

juce::String Studio::openLoudspeaker()
{
    // The quick way asks Windows for small portions of sound; not every device can do it
    for (auto* windows : { quickWindows.get(), plainWindows.get() })
    {
        windows->scanForDevices();
        speaker.close();
        speaker.device.reset (windows->createDevice (out.id, {}));
        if (speaker.device == nullptr) continue;

        auto& d = *speaker.device;
        const int usual = d.getDefaultBufferSize();
        int portion = usual;
        for (const int size : d.getAvailableBufferSizes())
            if (size < portion && size >= 0.004 * d.getAvailableSampleRates()[0]) portion = size;
        if (windows == quickWindows.get() && portion == usual) continue;        // no quicker, only less regular

        juce::BigInteger stereo;
        stereo.setRange (0, juce::jmin (2, d.getOutputChannelNames().size()), true);
        if (d.open ({}, stereo, 0.0, portion).isEmpty() && d.isOpen())
        {
            d.start (&speaker);
            feedback.learn();                           // another loudspeaker, another way back
            return {};
        }
    }
    speaker.close();
    return "No sound output";
}

void Studio::setMicrophone (const Port& p)              { change (in, p); }
void Studio::setLoudspeaker (const Port& p)             { change (out, p); }

void Studio::change (Port& which, const Port& wanted)
{
    if (isRecording()) return;
    player.stop();
    const auto oldIn = in, oldOut = out;
    which = wanted;

    // Only one ASIO driver can run at a time, so the other side comes along
    auto& other = &which == &in ? out : in;
    if (which.isAsio() && other.isAsio() && which.driver != other.driver) other = { which.driver, which.driver, {}, 0 };

    const auto disconnect = [this] (const Port& nowIn, const Port& nowOut)
    {
        if (in != nowIn) mic.reset();
        if (out != nowOut) speaker.close();
        asio.close();                                   // its channels are chosen when it starts
    };
    disconnect (oldIn, oldOut);

    connect();
    if (const auto fault = &which == &in ? faultIn : faultOut; fault.isNotEmpty())
    {
        const auto triedIn = in, triedOut = out;
        in = oldIn;
        out = oldOut;
        disconnect (triedIn, triedOut);
        connect();
        tell (fault);
        return;
    }
    wishIn = in;
    wishOut = out;
}

void Studio::prepareEffects (double sampleRate, int block, bool sameDevice)
{
    stopRecording();                                    // a file has one sample rate
    rate = sampleRate;
    oneDevice = sameDevice;
    noise.prepare (sampleRate, block);
    feedback.prepare (sampleRate, block, ! sameDevice);
    noteGain();
    heardFrom = in.isAsio() ? in.driver + ", " + juce::String (in.channel + 1) : in.id;
    level.prepare (sampleRate, known.count (heardFrom) > 0 ? known[heardFrom] : -1.0f);
    processor.setPlayConfigDetails (2, 2, sampleRate, Microphone::largestBlock);
    processor.prepareToPlay (sampleRate, Microphone::largestBlock);
    std::fill (levels.begin(), levels.end(), 0.0f);
    listeningTo = previous = 0;
    swing = 1.0f;
    silence = 0;
    hearingNow = 0.0f;
}

//---- How loud the microphones are ------------------------------------------------------------------------------------
void Studio::noteGain()
{
    if (heardFrom.isNotEmpty()) known[heardFrom] = level.worthRemembering();
}

std::unique_ptr<juce::XmlElement> Studio::gains() const
{
    auto xml = std::make_unique<juce::XmlElement> ("GAINS");
    auto all = known;
    if (heardFrom.isNotEmpty()) all[heardFrom] = level.worthRemembering();
    for (const auto& [id, dB] : all)
    {
        if (dB < 0.0f) continue;
        auto* each = xml->createNewChildElement ("MICROPHONE");
        each->setAttribute ("id", id);
        each->setAttribute ("dB", juce::roundToInt (10.0f * dB) / 10.0);
    }
    return xml;
}

void Studio::setGains (const juce::XmlElement* xml)
{
    known.clear();
    if (xml == nullptr) return;
    for (const auto* each : xml->getChildIterator()) known[each->getStringAttribute ("id")] = (float) each->getDoubleAttribute ("dB");
}

//---- Watching over it ------------------------------------------------------------------------------------------------
void Studio::timerCallback()
{
    const auto time = juce::Time::getMillisecondCounter();
    if (mic != nullptr && mic->isLost())
    {
        stopRecording();
        faultIn = mic->error();
        mic.reset();
        retryAt = time + 1000;
    }
    if (asio.isLost())
    {
        if (in.isAsio()) stopRecording();
        asio.close();
        if (in.isAsio()) faultIn = "ASIO device stopped";
        if (out.isAsio()) faultOut = "ASIO device stopped";
        retryAt = time + 1000;
    }
    if (speaker.isLost())
    {
        speaker.close();
        faultOut = "The speaker is unplugged";
        retryAt = time + 1000;
    }

    const bool missing = ((in.isAsio() || out.isAsio()) && asio.device == nullptr) || (! in.isAsio() && mic == nullptr) || (! out.isAsio() && speaker.device == nullptr);
    if (missing && time >= retryAt)
    {
        connect();
        retryAt = juce::Time::getMillisecondCounter() + 2000;
    }
}

void Studio::tell (const juce::String& what)
{
    note = what;
    noteUntil = juce::Time::getMillisecondCounter() + 5000;
}

juce::String Studio::trouble() const
{
    if (note.isNotEmpty() && juce::Time::getMillisecondCounter() < noteUntil) return note;
    if (faultIn.isNotEmpty()) return faultIn;
    if (faultOut.isNotEmpty()) return faultOut;
    if (rate > 0.0 && silence.load() > 5.0 * rate) return "This mic is silent";
    if (isTooLoud()) return "The mic is too loud";
    return {};
}

int Studio::countGaps() const noexcept
{
    return (mic != nullptr ? mic->gaps() : 0) + (in.isAsio() && asio.device != nullptr ? juce::jmax (0, asio.device->getXRunCount()) : 0) + recorder.gaps();
}

juce::String Studio::describe() const
{
    const auto of = [] (juce::AudioIODevice* d)
    {
        return d == nullptr ? juce::String ("none") : d->getTypeName() + ", " + juce::String (d->getCurrentSampleRate(), 0) + " Hz, "
                                                          + juce::String (d->getCurrentBufferSizeSamples()) + " samples at a time";
    };
    return "in: " + in.name + " (" + (mic != nullptr ? juce::String (mic->sampleRate(), 0) + " Hz, " + juce::String (mic->blockSize()) + " samples at a time" : of (asio.device.get()))
         + ")\nout: " + out.name + " (" + of (out.isAsio() ? asio.device.get() : speaker.device.get()) + ")";
}

//---- Takes -----------------------------------------------------------------------------------------------------------
bool Studio::record()
{
    if (isRecording()) return true;
    player.stop();
    if (mic == nullptr && ! (in.isAsio() && asio.device != nullptr) && ! pretending) return false;

    const auto file = takes::next (directory);
    if (! recorder.start (file, rate))
    {
        tell ("Cannot write to the disk");
        return false;
    }
    latest = file;
    gapsBefore = countGaps();
    return true;
}

void Studio::stopRecording()
{
    if (! isRecording()) return;
    recorder.stop();
    length = recorder.seconds();
    gapsAfter = countGaps() - gapsBefore;
}

bool Studio::play()
{
    if (isRecording()) return false;
    if (! latest.existsAsFile())
    {
        latest = takes::latest (directory);             // the file has been moved or deleted meanwhile
        length = takes::secondsIn (latest);
    }
    if (! player.start (latest))
    {
        tell ("No take to play");
        return false;
    }
    return true;
}

//======================================================================================================================
// The microphone's thread
void Studio::microphoneHeard (const float* const* channels, int numChannels, int numSamples)
{
    work (channels, numChannels, numSamples);
    bridge.push (monitor.getReadPointer (0), monitor.getReadPointer (1), numSamples, clock());
}

void Studio::pretend (const float* const* channels, int numChannels, int numSamples, double sampleRate)
{
    if (rate != sampleRate)
    {
        prepareEffects (sampleRate, numSamples, false);
        bridge.setInput (sampleRate, numSamples);
    }
    pretending = true;
    microphoneHeard (channels, numChannels, numSamples);
}

/** Turns what the microphone delivers into the finished voice, in `voice`, records it, and gets it ready for the loudspeaker,
    in `monitor`. */
void Studio::work (const float* const* channels, int numChannels, int numSamples) noexcept
{
    // A microphone may be on either side of a stereo input: listen to the side that has something to say
    numChannels = juce::jmin (numChannels, (int) levels.size());
    const float keep = std::exp (-(float) numSamples / (0.2f * (float) rate));
    if (listeningTo >= numChannels) { listeningTo = 0; swing = 1.0f; }
    int best = listeningTo;
    bool alive = false;
    for (int c = 0; c < numChannels; ++c)
    {
        float energy = 0.0f;
        for (int i = 0; i < numSamples; ++i) energy += channels[c][i] * channels[c][i];
        alive = alive || energy > 0.0f;
        levels[(size_t) c] = keep * levels[(size_t) c] + (1.0f - keep) * energy / (float) numSamples;
        if (levels[(size_t) c] > levels[(size_t) best]) best = c;
    }
    silence = alive ? 0 : juce::jmin (silence.load() + numSamples, 1 << 29);
    if (swing >= 1.0f && best != listeningTo && levels[(size_t) best] > 1.0e-6f && levels[(size_t) best] > 16.0f * levels[(size_t) listeningTo])
    {
        previous = listeningTo;
        listeningTo = best;
        swing = 0.0f;
    }

    auto* left = voice.getWritePointer (0);
    auto* right = voice.getWritePointer (1);
    juce::FloatVectorOperations::copy (left, channels[listeningTo], numSamples);
    for (int i = 0; i < numSamples && swing < 1.0f; ++i)
    {
        swing = juce::jmin (1.0f, swing + 1.0f / 480.0f);
        left[i] = channels[previous][i] + swing * (left[i] - channels[previous][i]);
    }
    int atLimit = 0;
    for (int i = 0; i < numSamples; ++i) atLimit += std::abs (left[i]) > 0.998f ? 1 : 0;
    if (atLimit > 3) tooLoudUntil = juce::Time::getMillisecondCounter() + 2500;

    feedback.clean (left, numSamples);
    noise.process (left, numSamples);
    level.process (left, numSamples, feedback.isSuspicious() ? 0.0f : noise.voice());
    juce::FloatVectorOperations::copy (right, left, numSamples);

    juce::AudioBuffer<float> block (voice.getArrayOfWritePointers(), 2, numSamples);
    processor.processBlock (block, noNotes);
    soften (left, numSamples);
    soften (right, numSamples);
    recorder.write (left, right, numSamples);

    // From here to the air nothing may happen to the sound that the feedback filter does not know about
    auto* toLeft = monitor.getWritePointer (0);
    auto* toRight = monitor.getWritePointer (1);
    const float goal = hearing.load() && ! player.isRunning() ? 1.0f : 0.0f, step = 1.0f / (0.01f * (float) rate);
    for (int i = 0; i < numSamples; ++i)
    {
        hearingNow += juce::jlimit (-step, step, goal - hearingNow);
        toLeft[i] = hearingNow * left[i];
        toRight[i] = hearingNow * right[i];
    }
    const bool ready = (oneDevice || bridge.isSteady()) && ! player.isRunning();
    feedback.send (toLeft, toRight, numSamples, { ready ? (oneDevice ? numSamples : bridge.least()) : 0, oneDevice ? 0.0 : bridge.extra(),
                                                  tw::dbToGain (level.gain()), tw::dbToGain (level.likely()), level.isFull() });
}

// The loudspeaker's thread
void Studio::speak (float* const* channels, int numChannels, int numSamples) noexcept
{
    auto* left = heard.getWritePointer (0);
    auto* right = heard.getWritePointer (1);
    if (player.isRunning())
    {
        player.add (left, right, numSamples);
        soften (left, numSamples);
        soften (right, numSamples);
    }

    if (numChannels == 1)
        for (int i = 0; i < numSamples; ++i) channels[0][i] = 0.5f * (left[i] + right[i]);
    else
    {
        juce::FloatVectorOperations::copy (channels[0], left, numSamples);
        juce::FloatVectorOperations::copy (channels[1], right, numSamples);
    }
}

//======================================================================================================================
void Studio::Device::close()
{
    device.reset();
    quietChecks = 0;
}

bool Studio::Device::isLost()
{
    const auto n = calls.load();
    quietChecks = device != nullptr && n == callsSeen ? quietChecks + 1 : 0;
    callsSeen = n;
    return quietChecks > 15;
}

void Studio::Device::audioDeviceAboutToStart (juce::AudioIODevice* d)
{
    const double newRate = d->getCurrentSampleRate();
    const int block = d->getCurrentBufferSizeSamples();
    if (! d->getActiveInputChannels().isZero())
    {
        studio.prepareEffects (newRate, block, ! d->getActiveOutputChannels().isZero());
        studio.bridge.setInput (newRate, block);
    }
    if (! d->getActiveOutputChannels().isZero())
    {
        studio.speakerRate = newRate;
        studio.player.setOutputRate (newRate);
        studio.bridge.setOutput (newRate, block);
    }
}

void Studio::Device::audioDeviceIOCallbackWithContext (const float* const* inputs, int numIn, float* const* outputs, int numOut, int numSamples,
                                                       const juce::AudioIODeviceCallbackContext&)
{
    ++calls;
    for (int done = 0; done < numSamples;)
    {
        const int n = juce::jmin (numSamples - done, Microphone::largestBlock);
        if (numIn > 0)
        {
            const float* const part[] = { inputs[0] + done };
            studio.work (part, 1, n);
            if (numOut == 0) studio.bridge.push (studio.monitor.getReadPointer (0), studio.monitor.getReadPointer (1), n, studio.clock());
            else for (int c = 0; c < 2; ++c) studio.heard.copyFrom (c, 0, studio.monitor, c, 0, n);
        }
        else studio.bridge.pull (studio.heard.getWritePointer (0), studio.heard.getWritePointer (1), n, studio.clock());

        if (numOut > 0)
        {
            float* const part[] = { outputs[0] + done, outputs[numOut > 1 ? 1 : 0] + done };
            studio.speak (part, juce::jmin (2, numOut), n);
        }
        done += n;
    }
}
