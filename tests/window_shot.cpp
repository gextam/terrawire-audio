// Opens the plugin's own window off screen, plays a WAV through the plugin at normal speed and saves a picture.
//
//   window_shot in.wav out.png [--scale 1.5] [--seconds 4] [autotune=80 voice=-4 robot=0 reverb=30 glitch=10 key=9 scale=2]
#include "PluginEditor.h"
#include "Wav.h"

int main (int argc, char** argv)
{
    if (argc < 3) return 2;
    const juce::ScopedJuceInitialiser_GUI gui;
    Wav w;
    if (! Wav::read (argv[1], w)) { std::puts ("cannot read the WAV file"); return 1; }

    TerrawireProcessor processor;
    float scale = 1.5f;
    double seconds = 4.0;
    for (int i = 3; i < argc; ++i)
    {
        const juce::String a (argv[i]);
        if (a == "--scale" && i + 1 < argc)        scale = (float) std::atof (argv[++i]);
        else if (a == "--seconds" && i + 1 < argc) seconds = std::atof (argv[++i]);
        else if (auto* p = processor.state.getParameter (a.upToFirstOccurrenceOf ("=", false, false)))
            p->setValueNotifyingHost (p->convertTo0to1 (a.fromFirstOccurrenceOf ("=", false, false).getFloatValue()));
    }

    processor.setPlayConfigDetails (2, 2, w.rate, 256);
    processor.prepareToPlay (w.rate, 256);
    const auto editor = std::make_unique<TerrawireEditor> (processor);
    editor->setTopLeftPosition (-4000, 100);
    editor->addToDesktop (0);
    editor->setVisible (true);

    juce::AudioBuffer<float> block (2, 256);
    juce::MidiBuffer midi;
    const double began = juce::Time::getMillisecondCounterHiRes();
    int at = 0;
    while (juce::Time::getMillisecondCounterHiRes() - began < seconds * 1000.0)
    {
        while (at / (double) w.rate < (juce::Time::getMillisecondCounterHiRes() - began) * 0.001)
        {
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < 256; ++i)
                    block.setSample (c, i, w.channels[(size_t) c % w.channels.size()][(size_t) ((at + i) % w.length())]);
            processor.processBlock (block, midi);
            at += 256;
        }
        juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
        editor->advance (juce::Time::getMillisecondCounterHiRes() * 0.001);       // no screen, so no screen refresh
    }

    const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, scale);
    const juce::File file = juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (argv[2]));
    file.deleteFile();
    juce::FileOutputStream out (file);
    return out.openedOk() && juce::PNGImageFormat().writeImageToStream (image, out) ? 0 : 1;
}
