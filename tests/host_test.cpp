// Loads the finished plugin the way a DAW does and puts it through its paces.
//
//   host_test "TERRAWIRE AUDIO.dll"      the VST2
//   host_test "TERRAWIRE AUDIO.vst3"     the VST3
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

static int passed = 0, failed = 0;

static void check (bool ok, const juce::String& what, const juce::String& detail = {})
{
    (ok ? passed : failed)++;
    std::printf ("%s  %s%s%s\n", ok ? "  ok  " : " FAIL ", what.toRawUTF8(), detail.isEmpty() ? "" : ": ", detail.toRawUTF8());
}

/** A song playing at 120 beats per minute. */
struct Transport final : juce::AudioPlayHead
{
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setBpm (120.0);
        p.setIsPlaying (true);
        p.setTimeInSamples (at);
        p.setPpqPosition ((double) at / 44100.0 * 2.0);
        return p;
    }
    juce::int64 at = 0;
};

int main (int argc, char** argv)
{
    if (argc < 2) return 2;
    const juce::ScopedJuceInitialiser_GUI gui;
    const juce::String path = juce::File::getCurrentWorkingDirectory().getChildFile (juce::String::fromUTF8 (argv[1])).getFullPathName();

    juce::VSTPluginFormat vst2;
    juce::VST3PluginFormat vst3;
    const bool isVst3 = path.endsWithIgnoreCase (".vst3");
    juce::AudioPluginFormat& format = isVst3 ? static_cast<juce::AudioPluginFormat&> (vst3) : vst2;
    juce::OwnedArray<juce::PluginDescription> found;
    format.findAllTypesForFile (found, path);
    check (found.size() == 1, juce::String ("it is recognised as a ") + (isVst3 ? "VST3" : "VST2") + " plugin");
    if (found.isEmpty()) return 1;
    const auto& d = *found[0];
    check (d.name == "TERRAWIRE AUDIO", "name", d.name);

    juce::String error;
    auto plugin = format.createInstanceFromDescription (d, 44100.0, 256, error);
    check (plugin != nullptr, "it starts", error);
    if (plugin == nullptr) return 1;
    check (! d.isInstrument && plugin->getTotalNumInputChannels() == 2 && plugin->getTotalNumOutputChannels() == 2, "an effect with stereo in and out",
           "maker " + d.manufacturerName + ", version " + d.version);

    const auto& knobs = plugin->getParameters();
    juce::StringArray names, values;
    for (int k = 0; k < juce::jmin (7, knobs.size()); ++k) { names.add (knobs[k]->getName (32)); values.add (knobs[k]->getCurrentValueAsText().trim()); }
    check (names.joinIntoString (", ") == "Autotune, Voice Changer, Robot, Reverb, Glitch, Key, Scale", "its controls", names.joinIntoString (", "));
    check (values.joinIntoString (" ") == "0 0 0 0 0 C Chromatic", "how it starts", values.joinIntoString (" "));
    knobs[1]->setValue (0.0f);
    const auto low = knobs[1]->getCurrentValueAsText();
    knobs[1]->setValue (1.0f);
    const auto high = knobs[1]->getCurrentValueAsText();
    knobs[1]->setValue (0.5f);
    check (low.trim() == "-10" && high.trim() == "+10", "the voice knob runs from", low + " to " + high);

    Transport transport;
    plugin->setPlayHead (&transport);
    plugin->enableAllBuses();
    plugin->prepareToPlay (44100.0, 256);
    check (plugin->getLatencySamples() == 512, "it tells the host its delay", juce::String (plugin->getLatencySamples()) + " samples");

    // A rich buzz, steady enough to compare before and after
    constexpr int length = 44100 * 3;
    juce::AudioBuffer<float> source (2, length);
    juce::Random dice (3);
    double phase = 0.0;
    for (int i = 0; i < length; ++i)
    {
        phase += (150.0 + 4.0 * std::sin (i * 0.0008)) / 44100.0;
        phase -= std::floor (phase);
        const float v = (float) (0.35 * std::exp (-phase * 7.0) * std::sin (phase * 44.0)) + 0.002f * (dice.nextFloat() - 0.5f);
        source.setSample (0, i, v);
        source.setSample (1, i, v);
    }

    const auto run = [&]
    {
        juce::AudioBuffer<float> out (source);
        juce::MidiBuffer midi;
        for (int at = 0; at + 256 <= length; at += 256)
        {
            transport.at = at;
            juce::AudioBuffer<float> part (out.getArrayOfWritePointers(), 2, at, 256);
            plugin->processBlock (part, midi);
        }
        return out;
    };
    const auto differs = [&] (const juce::AudioBuffer<float>& out)
    {
        double e = 0.0, q = 0.0;
        for (int i = 44100; i < length - 512; ++i)
        {
            const double x = source.getSample (0, i - 512), y = out.getSample (0, i);
            e += (y - x) * (y - x);
            q += x * x;
        }
        return std::sqrt (e / q);
    };

    check (differs (run()) == 0.0, "with everything at zero the sound is untouched");
    for (int k = 0; k < 5; ++k)
    {
        knobs[k]->setValue (1.0f);
        const auto out = run();
        const double change = differs (out);
        check (change > 0.15 && out.getMagnitude (0, length) < 1.5f, names[k] + " turned up changes the sound", juce::String (100.0 * change, 0) + "%");
        knobs[k]->setValue (k == 1 ? 0.5f : 0.0f);
        run();
    }

    // 150 Hz lies between D and D#: in C major only the D is allowed, in D# minor only the D#
    knobs[0]->setValue (1.0f);
    const auto noteWith = [&] (float key, float scale)
    {
        knobs[5]->setValue (key);
        knobs[6]->setValue (scale);
        const auto out = run();
        const float* x = out.getReadPointer (0, 2 * 44100);
        double best = 0.0, period = 0.0;
        for (int lag = 200; lag < 400; ++lag)
        {
            double xy = 0.0, xx = 1e-12, yy = 1e-12;
            for (int i = 0; i < 4000; ++i) { xy += x[i] * x[i + lag]; xx += x[i] * x[i]; yy += x[i + lag] * x[i + lag]; }
            if (xy / std::sqrt (xx * yy) > best) { best = xy / std::sqrt (xx * yy); period = lag; }
        }
        return 69.0 + 12.0 * std::log2 (44100.0 / period / 440.0);
    };
    const double inC = noteWith (0.0f, 1.0f / 8.0f), inDSharp = noteWith (3.0f / 11.0f, 2.0f / 8.0f);
    check (std::abs (inC - 50.0) < 0.15 && std::abs (inDSharp - 51.0) < 0.15, "key and scale steer the autotune",
           "the same voice becomes note " + juce::String (inC, 1) + " in C major and " + juce::String (inDSharp, 1) + " in D# minor");

    knobs[0]->setValue (0.8f);
    knobs[1]->setValue (0.25f);
    run();                                              // a VST3 hears about new settings along with the next sound
    juce::MemoryBlock saved;
    plugin->getStateInformation (saved);
    auto second = format.createInstanceFromDescription (d, 48000.0, 512, error);
    second->setStateInformation (saved.getData(), (int) saved.getSize());
    juce::StringArray back;
    for (int k : { 0, 1, 5, 6 }) back.add (second->getParameters()[k]->getCurrentValueAsText().trim());
    check (back.joinIntoString (" ") == "80 -5 D# Minor", "settings come back when a song is reopened", back.joinIntoString (" "));

    // Open and close the window over and over, while sound is running
    int opened = 0;
    for (int k = 0; k < 6; ++k)
    {
        const std::unique_ptr<juce::AudioProcessorEditor> window (plugin->createEditorAndMakeActive());
        if (window == nullptr) break;
        window->setTopLeftPosition (-4000, 100);
        window->addToDesktop (0);
        window->setVisible (true);
        juce::MidiBuffer midi;
        juce::AudioBuffer<float> block (2, 256);
        for (int i = 0; i < 30; ++i)
        {
            block.copyFrom (0, 0, source, 0, i * 256, 256);
            block.copyFrom (1, 0, source, 1, i * 256, 256);
            plugin->processBlock (block, midi);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
        }
        opened += window->getWidth() > 400 && window->getHeight() > 200;
    }
    check (opened == 6, "the window opens and closes cleanly", juce::String (opened) + " times");

    // Several copies at once, as on several tracks
    juce::OwnedArray<juce::AudioPluginInstance> copies;
    for (int k = 0; k < 6; ++k)
        if (auto copy = format.createInstanceFromDescription (d, 44100.0, 256, error)) copies.add (copy.release());
    check (copies.size() == 6, "six copies run side by side");
    copies.clear();
    second = nullptr;
    plugin->releaseResources();
    plugin = nullptr;
    check (true, "it unloads without complaint");

    std::printf ("\n%d passed, %d failed\n", passed, failed);
    return failed == 0 ? 0 : 1;
}
