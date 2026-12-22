// Opens the app's window off screen, plays a WAV into it at normal speed as if it came from the microphone, and saves a
// picture.
//
//   app_shot in.wav out.png [--scale 2] [--seconds 4] [--record] [--play] [--noise] [--hear] [autotune=80 voice=-4 key=9 scale=2 ...]
#include "Front.h"
#include "Wav.h"

int main (int argc, char** argv)
{
    if (argc < 3) return 2;
    const juce::ScopedJuceInitialiser_GUI gui;
    Wav w;
    if (! Wav::read (argv[1], w)) { std::puts ("cannot read the WAV file"); return 1; }

    const auto folder = juce::File::createTempFile ("takes");
    folder.createDirectory();
    float scale = 2.0f;
    double seconds = 4.0;
    int status = 1;
    {
        Front front (folder);
        front.studio.pretend ({ "Microphone (USB Audio)", {}, "1", 0 }, { "Headphones (USB Audio)", {}, "2", 0 });
        bool recording = false, playing = false;
        for (int i = 3; i < argc; ++i)
        {
            const juce::String a (argv[i]);
            if (a == "--scale" && i + 1 < argc)        scale = (float) std::atof (argv[++i]);
            else if (a == "--seconds" && i + 1 < argc) seconds = std::atof (argv[++i]);
            else if (a == "--record")                  recording = true;
            else if (a == "--play")                    playing = true;
            else if (a == "--noise")                   front.studio.setNoiseFilter (true);
            else if (a == "--hear")                    front.studio.setHearing (true);
            else if (auto* p = front.processor.state.getParameter (a.upToFirstOccurrenceOf ("=", false, false)))
                p->setValueNotifyingHost (p->convertTo0to1 (a.fromFirstOccurrenceOf ("=", false, false).getFloatValue()));
        }
        front.setTopLeftPosition (-4000, 100);
        front.addToDesktop (0);
        front.setVisible (true);

        std::vector<float> block (256);
        const float* const channels[] = { block.data() };
        const double began = juce::Time::getMillisecondCounterHiRes();
        const auto passed = [began] { return (juce::Time::getMillisecondCounterHiRes() - began) * 0.001; };
        for (int at = 0; passed() < seconds;)
        {
            for (; at / (double) w.rate < passed(); at += 256)
            {
                for (int i = 0; i < 256; ++i) block[(size_t) i] = w.channels[0][(size_t) ((at + i) % w.length())];
                front.studio.pretend (channels, 1, 256, w.rate);
                if (at == 0 && (recording || playing)) front.studio.record();
            }
            juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
            front.controls.advance (juce::Time::getMillisecondCounterHiRes() * 0.001);      // no screen, so no screen refresh
        }
        if (playing) { front.studio.stopRecording(); front.studio.play(); }
        front.deck.refresh();

        const auto image = front.createComponentSnapshot (front.getLocalBounds(), true, scale);
        const auto file = juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (argv[2]));
        file.deleteFile();
        juce::FileOutputStream out (file);
        if (out.openedOk() && juce::PNGImageFormat().writeImageToStream (image, out)) status = 0;
    }
    folder.deleteRecursively();
    return status;
}
