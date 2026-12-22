// Runs the app's sound, without its window, on this computer's own devices and reports how it went.
//
//   devices                                              what can be connected
//   devices [--in name] [--out name] [--seconds 5] [--hear] [--no-filters] [--take folder] [--play]
#include "Studio.h"

static Port find (const std::vector<Port>& list, const juce::String& wanted)
{
    for (const auto& p : list)
        if (p.name.containsIgnoreCase (wanted)) return p;
    std::printf ("There is no \"%s\"\n", wanted.toRawUTF8());
    return {};
}

static void run (double seconds)
{
    juce::MessageManager::getInstance()->runDispatchLoopUntil ((int) (seconds * 1000.0));
}

int main (int argc, char** argv)
{
    const juce::ScopedJuceInitialiser_GUI gui;
    juce::ArgumentList args (argc, argv);
    const auto option = [&] (const char* name) { return args.containsOption (name) ? args.getValueForOption (name) : juce::String(); };
    TerrawireProcessor processor;
    const auto folder = args.containsOption ("--take") ? juce::File::getCurrentWorkingDirectory().getChildFile (option ("--take")) : juce::File::getSpecialLocation (juce::File::tempDirectory);
    Studio studio (processor, folder);

    if (argc < 2)
    {
        for (const auto& p : studio.microphones())  std::printf ("in   %s\n", p.name.toRawUTF8());
        for (const auto& p : studio.loudspeakers()) std::printf ("out  %s\n", p.name.toRawUTF8());
        return 0;
    }

    const double seconds = args.containsOption ("--seconds") ? option ("--seconds").getDoubleValue() : 5.0;
    const double began = juce::Time::getMillisecondCounterHiRes();
    studio.open (args.containsOption ("--in") ? find (studio.microphones(), option ("--in")) : Port(),
                 args.containsOption ("--out") ? find (studio.loudspeakers(), option ("--out")) : Port());
    std::printf ("%s\nopened in %.0f ms\n", studio.describe().toRawUTF8(), juce::Time::getMillisecondCounterHiRes() - began);
    studio.setNoiseFilter (! args.containsOption ("--no-filters"));
    studio.setFeedbackFilter (! args.containsOption ("--no-filters"));
    studio.setHearing (args.containsOption ("--hear"));
    run (0.5);

    const bool taking = args.containsOption ("--take") && studio.record();
    const auto before = processor.inputSound.count();
    std::vector<float> sound (16384);
    const double from = juce::Time::getMillisecondCounterHiRes();
    for (double t = 0.0; t < seconds; t += 1.0)
    {
        run (juce::jmin (1.0, seconds - t));
        float peak = 0.0f, sum = 0.0f;
        processor.inputSound.copyLatest (sound.data(), (int) sound.size());
        for (const float s : sound)
        {
            peak = juce::jmax (peak, std::abs (s));
            sum += s * s;
        }
        static const char* const states[] = { "off", "waiting", "learning", "working", "idle" };
        std::printf ("%4.0f s   input %6.1f dB, peak %6.1f dB   waiting %5.1f ms   clocks differ by %6.1f ppm   ran dry %d   feedback filter %s, loudspeaker at %.1f dB, turned down %.1f   %s\n", t + 1.0,
                     juce::Decibels::gainToDecibels (std::sqrt (sum / (float) sound.size())), juce::Decibels::gainToDecibels (peak), 1000.0 * studio.link().delay(),
                     1.0e6 * studio.link().drift(), studio.link().dropouts(), states[(int) studio.feedbackFilter().state()], studio.feedbackFilter().loudness(), studio.feedbackFilter().turnedDown(), studio.trouble().toRawUTF8());
    }
    const double real = (juce::Time::getMillisecondCounterHiRes() - from) * 0.001;
    std::printf ("sound that arrived: %.3f of the time that passed\n", (processor.inputSound.count() - before) / studio.sampleRate() / real);

    if (taking)
    {
        studio.stopRecording();
        std::printf ("take: %s, %d holes\n", studio.take().getFullPathName().toRawUTF8(), studio.gapsInTake());
        if (args.containsOption ("--play") && studio.play())
        {
            while (studio.isPlaying()) run (0.05);
            std::printf ("played %.2f s\n", studio.seconds());
        }
    }
    return 0;
}
