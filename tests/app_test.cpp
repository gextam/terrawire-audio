// Checks the parts of the app that carry and keep the sound, with made-up devices whose clocks are known exactly.
#include "Fourier.h"
#include "Room.h"
#include "Studio.h"

#include <cstdio>
#include <functional>

static int passed = 0, failed = 0;

static void check (bool ok, const juce::String& what, const juce::String& detail = {})
{
    (ok ? passed : failed)++;
    std::printf ("%s  %s%s%s\n", ok ? "  ok  " : " FAIL ", what.toRawUTF8(), detail.isEmpty() ? "" : ": ", detail.toRawUTF8());
}

static juce::String num (double v, int digits = 2)      { return juce::String (v, digits); }

//======================================================================================================================
/** A microphone and a loudspeaker that call at their own times, with a tone travelling from one to the other. */
struct TwoDevices
{
    double rateIn = 48000.0, rateOut = 48000.0;
    double fastIn = 0.0;                                // how much faster than it says the microphone's clock runs
    int blockIn = 480, blockOut = 480;
    double lateIn = 0.0005, lateOut = 0.0005;           // calls come up to this many seconds late
    double tone = 997.0;
    std::function<bool (double)> stalled = [] (double) { return false; };       // the loudspeaker does not call at these times

    struct Result { std::vector<float> sound; double longest = 0.0, shortest = 1.0; int dropouts = 0; double drift = 0.0; };

    Result run (double seconds)
    {
        ClockBridge bridge;
        bridge.setInput (rateIn, blockIn);
        bridge.setOutput (rateOut, blockOut);
        juce::Random dice (7);
        Result r;
        std::vector<float> in ((size_t) blockIn), a ((size_t) blockOut), b ((size_t) blockOut);
        const double stepIn = blockIn / (rateIn * (1.0 + fastIn)), stepOut = blockOut / rateOut;
        juce::int64 sent = 0;
        double nextIn = stepIn, nextOut = 0.0013;
        double dueIn = nextIn, dueOut = nextOut;

        while (dueOut < seconds)
        {
            if (dueIn <= dueOut)
            {
                // The tone is steady in real time, which the microphone's clock measures wrongly
                for (auto& s : in) s = 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * tone * (double) sent++ / (rateIn * (1.0 + fastIn)));
                bridge.push (in.data(), in.data(), blockIn, dueIn);
                nextIn += stepIn;
                dueIn = nextIn + lateIn * dice.nextDouble();
            }
            else
            {
                if (! stalled (dueOut))
                {
                    bridge.pull (a.data(), b.data(), blockOut, dueOut);
                    r.sound.insert (r.sound.end(), a.begin(), a.end());
                    if (dueOut > 2.0) { r.longest = juce::jmax (r.longest, bridge.delay()); r.shortest = juce::jmin (r.shortest, bridge.delay()); }
                }
                nextOut += stepOut;
                dueOut = nextOut + lateOut * dice.nextDouble();
            }
        }
        r.dropouts = bridge.dropouts();
        r.drift = bridge.drift();
        return r;
    }

    /** What is left, in dB below the tone, when the tone itself is taken away. Its pitch may move by a few millionths, so
        it is measured afresh every 20 ms. The worst moment counts. */
    double dirt (const std::vector<float>& x, double from, double to) const
    {
        const int piece = (int) (0.02 * rateOut);
        double worst = 0.0;
        for (auto at = (size_t) (from * rateOut); at + (size_t) piece < juce::jmin (x.size(), (size_t) (to * rateOut)); at += (size_t) piece)
        {
            double w = juce::MathConstants<double>::twoPi * tone / rateOut, left = 0.0;
            for (int round = 0; round < 4; ++round)
            {
                // Fit a sine, a cosine, and both growing with time: the last two say how far off the pitch is
                double m[4][5] {}, xx = 0.0;
                for (int i = 0; i < piece; ++i)
                {
                    const double t = i - 0.5 * piece, s = std::sin (w * t), c = std::cos (w * t), v = x[at + (size_t) i], u[] = { s, c, s * t, c * t };
                    for (int a = 0; a < 4; ++a) { for (int b = 0; b < 4; ++b) m[a][b] += u[a] * u[b]; m[a][4] += u[a] * v; }
                    xx += v * v;
                }
                double right[4];
                for (int a = 0; a < 4; ++a) right[a] = m[a][4];
                for (int a = 0; a < 4; ++a)
                    for (int b = 0; b < 4; ++b)
                        if (b != a) { const double f = m[b][a] / m[a][a]; for (int k = a; k < 5; ++k) m[b][k] -= f * m[a][k]; }
                double k[4];
                for (int a = 0; a < 4; ++a) k[a] = m[a][4] / m[a][a];
                left = 1.0;
                for (int a = 0; a < 4; ++a) left -= k[a] * right[a] / juce::jmax (1.0e-12, xx);
                w += (k[0] * k[3] - k[1] * k[2]) / juce::jmax (1.0e-12, k[0] * k[0] + k[1] * k[1]);
            }
            worst = juce::jmax (worst, left);
        }
        return 10.0 * std::log10 (juce::jmax (worst, 1.0e-14));
    }
};

static void testBridge()
{
    std::puts ("\nFrom one device's clock to another's");
    {
        TwoDevices d;
        d.lateIn = d.lateOut = 0.0;
        const auto r = d.run (20.0);
        check (r.dropouts == 0 && d.dirt (r.sound, 4.5, 20.0) < -75.0, "the same speed: the tone arrives clean", num (d.dirt (r.sound, 4.5, 20.0), 1) + " dB of dirt");
    }
    for (const double ppm : { -300.0, 80.0, 300.0 })
        for (const bool focusrite : { false, true })
        {
            TwoDevices d;
            d.fastIn = ppm * 1.0e-6;
            d.rateOut = focusrite ? 44100.0 : 48000.0;
            d.blockOut = focusrite ? 256 : 480;
            const auto r = d.run (60.0);
            const double dirt = d.dirt (r.sound, 4.5, 60.0);
            check (r.dropouts == 0 && dirt < -60.0 && r.longest < 0.030,
                   "a microphone " + num (std::abs (ppm), 0) + " millionths too " + (ppm < 0 ? "slow" : "fast") + " into " + num (d.rateOut, 0) + " Hz, for a minute",
                   juce::String (r.dropouts) + " dropouts, " + num (dirt, 1) + " dB of dirt, " + num (1000.0 * r.shortest, 1) + " to " + num (1000.0 * r.longest, 1) + " ms waiting, clock read as "
                       + num (1.0e6 * r.drift, 0));
        }
    {
        TwoDevices d;
        d.rateIn = 44100.0; d.blockIn = 441; d.rateOut = 96000.0; d.blockOut = 128; d.tone = 5000.0;
        const auto r = d.run (20.0);
        check (r.dropouts == 0 && d.dirt (r.sound, 4.5, 20.0) < -60.0, "44100 into 96000 Hz, a high tone", num (d.dirt (r.sound, 4.5, 20.0), 1) + " dB of dirt");
    }
    {
        TwoDevices d;
        d.lateIn = 0.012;                               // a busy computer: later than the spare 3 ms
        const auto r = d.run (60.0);
        check (r.dropouts <= 4 && r.longest < 0.060, "a microphone that is often 12 ms late: it keeps more in hand and settles", juce::String (r.dropouts) + " dropouts in a minute");
    }
    for (const bool brief : { true, false })
    {
        TwoDevices d;
        d.stalled = [brief] (double t) { return t > 5.0 && t < (brief ? 5.4 : 12.0); };
        const auto r = d.run (30.0);
        float jump = 0.0f;
        const auto from = (size_t) (5.0 * d.rateOut) - 960;
        for (size_t i = from; i < from + 4800; ++i) jump = juce::jmax (jump, std::abs (r.sound[i] - r.sound[i - 1]));
        const double natural = 0.5 * juce::MathConstants<double>::twoPi * d.tone / d.rateOut;
        check (r.dropouts == 0 && r.longest < 0.030 && (! brief || jump < 1.6 * natural),
               juce::String ("a loudspeaker that pauses for ") + (brief ? "a moment: it catches up without a click" : "seconds: no old sound afterwards"),
               "at most " + num (1000.0 * r.longest, 1) + " ms waiting" + (brief ? ", largest step " + num (jump, 3) + ", the tone's own " + num (natural, 3) : juce::String()));
    }
}

//======================================================================================================================
static void testTakes()
{
    std::puts ("\nTakes");
    const auto folder = juce::File::createTempFile ("takes");
    juce::TimeSliceThread disk ("disk");
    disk.startThread();
    check (takes::next (folder).getFileName() == "Take 001.wav" && ! takes::latest (folder).existsAsFile(), "the first is called Take 001");

    Recorder recorder (disk);
    check (recorder.start (takes::next (folder), 48000.0), "it starts, and makes the folder");
    juce::Random dice (3);
    std::vector<float> l, r;
    for (int block = 0; block < 1500; ++block)          // 15 seconds, as fast as possible
    {
        std::vector<float> a (480), b (480);
        for (int i = 0; i < 480; ++i) { a[(size_t) i] = dice.nextFloat() - 0.5f; b[(size_t) i] = dice.nextFloat() - 0.5f; }
        recorder.write (a.data(), b.data(), 480);
        l.insert (l.end(), a.begin(), a.end());
        r.insert (r.end(), b.begin(), b.end());
        if (block % 100 == 99) juce::Thread::sleep (30);
    }
    check (std::abs (recorder.seconds() - 15.0) < 1.0e-9, "the counter is right", num (recorder.seconds(), 3) + " s");
    recorder.stop();
    const auto file = takes::latest (folder);
    check (file.getFileName() == "Take 001.wav" && takes::next (folder).getFileName() == "Take 002.wav", "the next is Take 002");

    std::unique_ptr<juce::AudioFormatReader> wav (juce::WavAudioFormat().createReaderFor (file.createInputStream().release(), true));
    check (wav != nullptr && wav->sampleRate == 48000.0 && wav->bitsPerSample == 24 && wav->numChannels == 2 && wav->lengthInSamples == 1500 * 480,
           "a 24-bit stereo WAV with every sample in it", wav == nullptr ? "no file" : juce::String (wav->lengthInSamples) + " samples");
    if (wav != nullptr)
    {
        juce::AudioBuffer<float> back (2, (int) wav->lengthInSamples);
        wav->read (&back, 0, back.getNumSamples(), 0, true, true);
        float worst = 0.0f;
        for (int i = 256; i < back.getNumSamples(); ++i)
            worst = juce::jmax (worst, std::abs (back.getSample (0, i) - l[(size_t) i]), std::abs (back.getSample (1, i) - r[(size_t) i]));
        check (worst < 2.0f / 8388608.0f && recorder.gaps() == 0, "the sound in it is exactly what was recorded", "differs by at most " + num (worst * 8388608.0f, 2) + " of the smallest step");
    }

    // A steady tone, stopped halfway: the end must not click
    recorder.start (takes::next (folder), 44100.0);
    std::atomic<bool> go { true };
    std::thread sound ([&]
    {
        std::vector<float> s (256, 0.5f);
        while (go) { recorder.write (s.data(), s.data(), 256); juce::Thread::sleep (2); }
    });
    juce::Thread::sleep (300);
    recorder.stop();
    go = false;
    sound.join();
    wav.reset (juce::WavAudioFormat().createReaderFor (takes::latest (folder).createInputStream().release(), true));
    juce::AudioBuffer<float> tail (2, (int) wav->lengthInSamples);
    wav->read (&tail, 0, tail.getNumSamples(), 0, true, true);
    float jump = std::abs (tail.getSample (0, 0));
    for (int i = 1; i < tail.getNumSamples(); ++i) jump = juce::jmax (jump, std::abs (tail.getSample (0, i) - tail.getSample (0, i - 1)));
    check (jump < 0.003f && std::abs (tail.getSample (0, tail.getNumSamples() - 1)) < 0.003f, "it starts and ends without a click", "largest step " + num (jump, 4));

    // Playing at another sample rate
    Player player (disk);
    player.setOutputRate (44100.0);
    check (player.start (file), "it plays back");
    std::vector<float> heard, left (300), right (300);
    for (int k = 0; k < 4000 && player.isRunning(); ++k)
    {
        std::fill (left.begin(), left.end(), 0.0f);
        std::fill (right.begin(), right.end(), 0.0f);
        player.add (left.data(), right.data(), 300);
        heard.insert (heard.end(), left.begin(), left.end());
        juce::Thread::sleep (1);
    }
    double energy = 0.0;
    for (const float v : heard) energy += v * v;
    check (std::abs ((double) heard.size() / 44100.0 - 15.0) < 0.02 && energy / (double) heard.size() > 0.06, "all of it, at the right speed", num ((double) heard.size() / 44100.0, 3) + " s at 44100 Hz");
    folder.deleteRecursively();
}

//======================================================================================================================
static juce::AudioBuffer<float> load (const juce::File& file)
{
    std::unique_ptr<juce::AudioFormatReader> wav (juce::WavAudioFormat().createReaderFor (file.createInputStream().release(), true));
    juce::AudioBuffer<float> sound (2, wav == nullptr ? 0 : (int) wav->lengthInSamples);
    if (wav != nullptr) wav->read (&sound, 0, sound.getNumSamples(), 0, true, true);
    return sound;
}

static void testStudio()
{
    std::puts ("\nFrom the microphone to the file");
    const auto folder = juce::File::createTempFile ("studio");
    TerrawireProcessor processor, reference;
    Studio studio (processor, folder);
    for (auto* p : { &processor, &reference })
        for (const auto& [id, value] : { std::pair { "autotune", 60.0f }, { "voice", 5.0f }, { "reverb", 30.0f } })
            p->state.getParameter (id)->setValueNotifyingHost (p->state.getParameter (id)->convertTo0to1 (value));

    // A voice on the right side only, as when the microphone is in the second socket of an interface
    const double rate = 48000.0;
    const int block = 480;
    juce::Random dice (5);
    std::vector<float> hiss ((size_t) block), voice ((size_t) block);
    double phase = 0.0;
    const float* const channels[] = { hiss.data(), voice.data() };
    const auto speak = [&] (int blocks, std::function<void()> each = {})
    {
        for (int k = 0; k < blocks; ++k)
        {
            for (int i = 0; i < block; ++i)
            {
                phase += 170.0 / rate;
                voice[(size_t) i] = 0.3f * (float) (std::exp (-8.0 * (phase - std::floor (phase))) - 0.12);
                hiss[(size_t) i] = 0.0002f * (dice.nextFloat() - 0.5f);
            }
            studio.pretend (channels, 2, block, rate);
            if (each) each();
        }
    };

    speak (50);
    check (studio.record() && studio.isRecording(), "recording starts");
    int sent = 0;
    speak (600, [&] { if (++sent % 50 == 0) juce::Thread::sleep (15); });
    check (std::abs (studio.seconds() - 6.0) < 0.001, "the clock counts what was recorded", num (studio.seconds(), 3) + " s");
    std::atomic<bool> go { true };
    std::thread microphone ([&] { while (go) { speak (1); juce::Thread::sleep (5); } });
    studio.stopRecording();
    go = false;
    microphone.join();
    check (! studio.isRecording() && studio.take().getFileName() == "Take 001.wav" && studio.gapsInTake() == 0, "and stops, without gaps");

    // The same voice through the plugin alone, for comparison
    reference.setPlayConfigDetails (2, 2, rate, block);
    reference.prepareToPlay (rate, block);
    phase = 0.0;
    const auto recorded = load (studio.take());
    juce::AudioBuffer<float> plain (2, 650 * block);
    juce::MidiBuffer none;
    for (int k = 0; k < 650; ++k)
    {
        for (int i = 0; i < block; ++i)
        {
            phase += 170.0 / rate;
            const float v = 0.3f * (float) (std::exp (-8.0 * (phase - std::floor (phase))) - 0.12);
            plain.setSample (0, k * block + i, v);
            plain.setSample (1, k * block + i, v);
        }
        juce::AudioBuffer<float> part (plain.getArrayOfWritePointers(), 2, k * block, block);
        reference.processBlock (part, none);
    }
    const auto levelOf = [] (const juce::AudioBuffer<float>& b, int from, int n) { return b.getRMSLevel (0, from, n); };
    const float level = levelOf (recorded, 48000, 192000), wanted = levelOf (plain, 50 * block + 48000, 192000);
    check (recorded.getNumSamples() > 280000 && std::abs (juce::Decibels::gainToDecibels (level / wanted)) < 0.3f, "the finished voice is in the file, at its full level",
           num (juce::Decibels::gainToDecibels (level), 1) + " dB, the plugin alone " + num (juce::Decibels::gainToDecibels (wanted), 1) + " dB");

    // Far too loud: rounded off, not cut off
    processor.state.getParameter ("autotune")->setValueNotifyingHost (0.0f);
    processor.state.getParameter ("voice")->setValueNotifyingHost (0.5f);
    processor.state.getParameter ("reverb")->setValueNotifyingHost (0.0f);
    std::vector<float> loud ((size_t) block);
    const float* const shout[] = { loud.data() };
    int at = 0;
    const auto call = [&] { for (auto& s : loud) s = 2.0f * (float) std::sin (0.02 * at++); studio.pretend (shout, 1, block, rate); };
    for (int k = 0; k < 50; ++k) call();
    studio.record();
    for (int k = 0; k < 100; ++k) call();
    studio.stopRecording();
    const auto shouted = load (studio.take());
    const float top = shouted.getMagnitude (0, shouted.getNumSamples());
    check (studio.take().getFileName() == "Take 002.wav" && top > 0.95f && top < 1.0f, "a shout stays below the limit", "peak " + num (top, 4));

    // Another sample rate in the middle of a take: the take ends there
    studio.record();
    call();
    studio.pretend (shout, 1, block, 44100.0);
    check (! studio.isRecording() && studio.sampleRate() == 44100.0 && load (studio.take()).getNumSamples() > 0, "another microphone in the middle of a take: the take is kept");
    folder.deleteRecursively();
}

//======================================================================================================================
/** An audio interface with a microphone and headphones on the same clock, as an ASIO driver presents it. */
struct Interface final : juce::AudioIODevice
{
    Interface() : AudioIODevice ("Interface", "ASIO") {}
    juce::StringArray getOutputChannelNames() override          { return { "Output 1", "Output 2" }; }
    juce::StringArray getInputChannelNames() override           { return { "Input 1" }; }
    juce::Array<double> getAvailableSampleRates() override      { return { 44100.0 }; }
    juce::Array<int> getAvailableBufferSizes() override         { return { 256 }; }
    int getDefaultBufferSize() override                         { return 256; }
    juce::String open (const juce::BigInteger&, const juce::BigInteger&, double, int) override { return {}; }
    void close() override                                       {}
    bool isOpen() override                                      { return true; }
    void start (juce::AudioIODeviceCallback*) override          {}
    void stop() override                                        {}
    bool isPlaying() override                                   { return true; }
    juce::String getLastError() override                        { return {}; }
    int getCurrentBufferSizeSamples() override                  { return 256; }
    double getCurrentSampleRate() override                      { return 44100.0; }
    int getCurrentBitDepth() override                           { return 24; }
    juce::BigInteger getActiveOutputChannels() const override   { return 3; }
    juce::BigInteger getActiveInputChannels() const override    { return 1; }
    int getOutputLatencyInSamples() override                    { return 256; }
    int getInputLatencyInSamples() override                     { return 256; }
};

static void testInterface()
{
    std::puts ("\nMicrophone and headphones on one audio interface");
    const auto folder = juce::File::createTempFile ("interface");
    TerrawireProcessor processor;
    Studio studio (processor, folder);
    Interface device;
    auto& socket = studio.socket();
    socket.audioDeviceAboutToStart (&device);
    check (studio.sampleRate() == 44100.0, "it runs at the interface's sample rate");

    juce::Random dice (11);
    std::vector<float> said, left, right;
    const auto run = [&] (int blocks)
    {
        std::vector<float> in (256), l (256, 9.0f), r (256, 9.0f);
        const float* const inputs[] = { in.data() };
        float* const outputs[] = { l.data(), r.data() };
        for (int k = 0; k < blocks; ++k)
        {
            for (auto& s : in) s = 0.6f * (dice.nextFloat() - 0.5f);
            socket.audioDeviceIOCallbackWithContext (inputs, 1, outputs, 2, 256, {});
            said.insert (said.end(), in.begin(), in.end());
            left.insert (left.end(), l.begin(), l.end());
            right.insert (right.end(), r.begin(), r.end());
        }
    };
    const auto loudest = [&] (size_t from) { float m = 0.0f; for (size_t i = from; i < left.size(); ++i) m = juce::jmax (m, std::abs (left[i]), std::abs (right[i])); return m; };

    run (100);
    check (loudest (0) == 0.0f, "silent until HEAR MYSELF is pressed");

    studio.setFeedbackFilter (false);
    studio.setHearing (true);
    run (10);
    size_t from = left.size();
    run (200);
    float worst = 0.0f;
    const auto delay = (size_t) processor.getLatencySamples();
    for (size_t i = from; i < left.size(); ++i) worst = juce::jmax (worst, std::abs (left[i] - said[i - delay]), std::abs (right[i] - said[i - delay]));
    check (worst < 1.0e-6f, "then the voice comes straight through, with nothing but the plugin's own delay", num (1000.0 * (double) delay / 44100.0, 1) + " ms");

    // The pretended driver does not count as a connected microphone, so the take is made through the other door
    std::vector<float> tone (441);
    for (size_t i = 0; i < tone.size(); ++i) tone[i] = 0.25f;
    const float* const channel[] = { tone.data() };
    studio.pretend (channel, 1, 441, 44100.0);
    studio.record();
    for (int k = 0; k < 300; ++k) { studio.pretend (channel, 1, 441, 44100.0); if (k % 40 == 0) juce::Thread::sleep (10); }
    studio.stopRecording();
    check (studio.play() && studio.isPlaying(), "a take plays");
    run (10);
    from = left.size();
    run (100);
    float low = 1.0f, high = 0.0f;
    for (size_t i = from; i < left.size(); ++i) { low = juce::jmin (low, left[i]); high = juce::jmax (high, left[i]); }
    check (low > 0.249f && high < 0.251f, "and only the take is heard meanwhile, not the microphone", num (low, 3) + " to " + num (high, 3) + ", recorded at 0.250");
    std::thread driver ([&] { for (int k = 0; k < 20; ++k) { run (1); juce::Thread::sleep (2); } });
    studio.stopPlaying();
    driver.join();
    from = left.size();
    run (50);
    worst = 0.0f;
    for (size_t i = from + 1000; i < left.size(); ++i) worst = juce::jmax (worst, std::abs (left[i] - said[i - delay]));
    check (! studio.isPlaying() && worst < 1.0e-6f, "afterwards the voice is back");
    folder.deleteRecursively();
}

//======================================================================================================================
/** Somebody who speaks, or holds a note. */
static std::vector<float> somebody (double rate, double seconds, bool sings)
{
    std::vector<float> x ((size_t) (seconds * rate));
    tw::Biquad mouth[3];
    const double formants[] = { 640.0, 1250.0, 2700.0 };
    for (int k = 0; k < 3; ++k) mouth[k].bandPass (rate, formants[k], 7.0);
    juce::Random dice (21);
    double phase = 0.0;
    float loud = 0.0f;
    for (size_t i = 0; i < x.size(); ++i)
    {
        const double t = (double) i / rate;
        phase += (sings ? 233.0 * (1.0 + 0.008 * std::sin (33.0 * t)) : 145.0 + 35.0 * std::sin (2.3 * t) + 14.0 * std::sin (5.1 * t)) / rate;
        const bool on = sings ? t > 1.0 && t < seconds - 1.0 : std::fmod (t, 4.0) < 3.0 && std::sin (22.0 * t + 2.0 * std::sin (3.0 * t)) > -0.45;
        loud += ((on ? 1.0f : 0.0f) - loud) * (float) (1.0 / (0.012 * rate));
        const float pulse = (float) std::exp (-14.0 * (phase - std::floor (phase))) - 0.071f + 0.02f * (dice.nextFloat() - 0.5f);
        float y = 0.0f;
        for (int k = 0; k < 3; ++k) y += mouth[k].process (pulse) * (k == 0 ? 1.0f : 0.6f);
        x[i] = 0.55f * loud * y;
    }
    return x;
}

static double powerOf (const std::vector<float>& x, size_t from, size_t to)
{
    double sum = 0.0;
    for (size_t i = from; i < juce::jmin (to, x.size()); ++i) sum += x[i] * x[i];
    return sum / (double) juce::jmax<size_t> (1, to - from) + 1.0e-20;
}
static double dB (double power)                         { return 10.0 * std::log10 (power); }

static void testNoiseFilter()
{
    std::puts ("\nThe noise filter");
    for (const bool sings : { false, true })
        for (const auto& [rate, block] : { std::pair { 48000.0, 480 }, { 44100.0, 256 }, { 96000.0, 512 } })
        {
            const auto voice = somebody (rate, 12.0, sings);
            auto sound = voice;
            juce::Random dice (4);
            tw::Biquad dull;
            dull.lowPass (rate, 900.0, 0.7);
            for (auto& s : sound) s += 0.02f * dull.process (dice.nextFloat() - 0.5f) + 0.002f * (dice.nextFloat() - 0.5f);      // a fan
            const auto noisy = sound;

            NoiseFilter filter;
            filter.setActive (true);
            filter.prepare (rate, block);
            const auto late = (size_t) filter.delay();
            for (size_t at = 0; at + (size_t) block <= sound.size(); at += (size_t) block) filter.process (sound.data() + at, block);

            // How loud is the voice, 20 ms at a time, compared with what it was? And how loud is it between the words?
            const auto piece = (size_t) (0.02 * rate);
            std::vector<double> kept;
            double before = 0.0, after = 0.0;
            int pauses = 0;
            for (size_t at = (size_t) rate; at + late + piece < sound.size(); at += piece)
            {
                const double said = powerOf (voice, at, at + piece), heard = powerOf (sound, at + late, at + late + piece);
                if (said > 1.0e-4) kept.push_back (dB (heard / said));
                else if (said < 1.0e-9 && powerOf (voice, at - 10 * piece, at) < 1.0e-9) { before += powerOf (noisy, at, at + piece); after += heard; ++pauses; }
            }
            std::sort (kept.begin(), kept.end());
            check (pauses > 10 && dB (before / after) > 18.0 && kept[kept.size() / 20] > -2.0 && std::abs (kept[kept.size() / 2]) < 1.0 && filter.delay() == (int) late,
                   juce::String (sings ? "a note of ten seconds" : "somebody speaking") + " and a fan, " + num (rate, 0) + " Hz, " + juce::String (block) + " samples at a time",
                   "the fan is " + num (dB (before / after), 1) + " dB softer, the voice changes by " + num (kept[kept.size() / 2], 1) + " dB, at worst " + num (kept[kept.size() / 20], 1) + ", " + num (1000.0 * (double) late / rate, 1) + " ms late");
        }

    NoiseFilter off;
    off.prepare (48000.0, 480);
    const auto voice = somebody (48000.0, 2.0, false);
    auto same = voice;
    for (size_t at = 0; at + 480 <= same.size(); at += 480) off.process (same.data() + at, 480);
    check (same == voice, "switched off, it changes nothing");
}

//======================================================================================================================
/** The studio in a room where the microphone hears the loudspeaker: as two devices with clocks of their own, or as one. */
struct RoomTest
{
    bool oneDevice = false, filter = true;
    double loudness = 6.0;                              // dB: the loudspeaker in the microphone, at its loudest frequency

    struct Result { double level = 0.0, leftover = 0.0, loudness = 0.0; FeedbackFilter::State state {}; float turned = 0.0f; };

    struct Speaker final : juce::AudioIODevice          // the loudspeaker alone
    {
        Speaker() : AudioIODevice ("Speaker", "ASIO") {}
        juce::StringArray getOutputChannelNames() override          { return { "1", "2" }; }
        juce::StringArray getInputChannelNames() override           { return {}; }
        juce::Array<double> getAvailableSampleRates() override      { return { 44100.0 }; }
        juce::Array<int> getAvailableBufferSizes() override         { return { 441 }; }
        int getDefaultBufferSize() override                         { return 441; }
        juce::String open (const juce::BigInteger&, const juce::BigInteger&, double, int) override { return {}; }
        void close() override                                       {}
        bool isOpen() override                                      { return true; }
        void start (juce::AudioIODeviceCallback*) override          {}
        void stop() override                                        {}
        bool isPlaying() override                                   { return true; }
        juce::String getLastError() override                        { return {}; }
        int getCurrentBufferSizeSamples() override                  { return 441; }
        double getCurrentSampleRate() override                      { return 44100.0; }
        int getCurrentBitDepth() override                           { return 24; }
        juce::BigInteger getActiveOutputChannels() const override   { return 3; }
        juce::BigInteger getActiveInputChannels() const override    { return 0; }
        int getOutputLatencyInSamples() override                    { return 0; }
        int getInputLatencyInSamples() override                     { return 0; }
    };

    Result run()
    {
        const double rateIn = oneDevice ? 44100.0 : 48000.0, rateOut = 44100.0, begins = 7.0, seconds = begins + 10.0, fast = oneDevice ? 0.0 : 35.0e-6;
        const int blockIn = oneDevice ? 256 : 480, blockOut = oneDevice ? 256 : 441;
        const auto folder = juce::File::createTempFile ("room");
        TerrawireProcessor processor;
        Studio studio (processor, folder);
        double now = 0.0;
        studio.clock = [&now] { return now; };
        studio.setFeedbackFilter (filter);

        // The room: the direct sound, sixty reflections, and a loudspeaker that is no good at very low and very high notes
        juce::Random dice (17);
        std::vector<std::pair<size_t, float>> ways { { 48, 1.0f } };
        for (int k = 0; k < 60; ++k) { const double t = 0.004 + 0.1 * dice.nextDouble(); ways.push_back ({ (size_t) (t * rateIn), (float) (1.2 * (dice.nextDouble() - 0.5) * std::exp (-t / 0.035)) }); }
        tw::Biquad low, high;
        low.highPass (rateIn, 250.0, 0.7);
        high.lowPass (rateIn, 8000.0, 0.7);
        std::vector<float> click (16384, 0.0f), re (8193), im (8193);
        for (const auto& [at, g] : ways) click[at] += g;
        for (auto& c : click) c = high.process (low.process (c));
        Fourier (16384).forward (click.data(), re.data(), im.data());
        float most = 0.0f;
        for (size_t f = 0; f < re.size(); ++f) most = juce::jmax (most, std::hypot (re[f], im[f]));
        const float gain = juce::Decibels::decibelsToGain ((float) loudness) / most;
        low.reset();
        high.reset();

        auto voice = somebody (rateIn, seconds - begins, false);
        voice.insert (voice.begin(), (size_t) (begins * rateIn), 0.0f);         // silence, then the voice for seven seconds, then silence again
        std::fill (voice.begin() + (std::ptrdiff_t) ((begins + 7.0) * rateIn), voice.end(), 0.0f);
        voice.resize (voice.size() + 4096, 0.0f);

        std::vector<float> played (8192, 0.0f), air, heard ((size_t) blockIn), l ((size_t) blockOut), r ((size_t) blockOut);    // `played` starts with what was in the loudspeaker before
        Sinc sinc;
        sinc.design (1.0);
        const auto listen = [&] (size_t m)
        {
            // What the loudspeaker does at the moment of this sample, two blocks after the app has handed it over
            const double where = oneDevice ? (double) m - 2.0 * blockOut : ((double) m / (rateIn * (1.0 + fast)) * rateOut - 2.0 * blockOut), whole = std::floor (where);
            const auto k = (size_t) ((juce::int64) whole + 8192);
            air.push_back (where < -8000.0 ? 0.0f : oneDevice ? played[k] : sinc.at (&played[k], (float) (where - whole)));
            float y = 0.0f;
            for (const auto& [at, g] : ways) if (air.size() > at) y += g * air[air.size() - 1 - at];
            return juce::jlimit (-1.0f, 1.0f, voice[m] + gain * high.process (low.process (y)) + 0.0005f * (dice.nextFloat() - 0.5f));
        };

        Interface both;
        Speaker speaker;
        auto& socket = studio.socket();
        socket.audioDeviceAboutToStart (oneDevice ? static_cast<juce::AudioIODevice*> (&both) : &speaker);
        studio.setHearing (true);
        const float* const in[] = { heard.data() };
        float* const out[] = { l.data(), r.data() };
        size_t m = 0;
        double nextIn = blockIn / (rateIn * (1.0 + fast)), nextOut = 0.0013, dueIn = nextIn, dueOut = nextOut;
        const auto play = [&] (int numIn)
        {
            socket.audioDeviceIOCallbackWithContext (numIn > 0 ? in : nullptr, numIn, out, 2, blockOut, {});
            played.insert (played.end(), l.begin(), l.end());
        };
        int calls = 0;
        while (now < seconds)
        {
            if (! studio.isRecording() && now > begins && now < begins + 0.1) studio.record();
            if (++calls % 60 == 0 && studio.isRecording()) juce::Thread::sleep (2);     // the disk must keep up
            if (oneDevice)
            {
                now += blockIn / rateIn;
                for (auto& h : heard) h = listen (m++);
                play (1);
            }
            else if (dueIn <= dueOut)
            {
                now = dueIn;
                for (auto& h : heard) h = listen (m++);
                studio.pretend (in, 1, blockIn, rateIn);
                nextIn += blockIn / (rateIn * (1.0 + fast));
                dueIn = nextIn + 0.0004 * dice.nextDouble();
            }
            else
            {
                now = dueOut;
                play (0);
                nextOut += blockOut / rateOut;
                dueOut = nextOut + 0.0004 * dice.nextDouble();
            }
        }

        // With all knobs at 0 the take is the voice itself, as late as the plugin always is. Whatever else is in it came from the loudspeaker.
        Result result;
        std::atomic<bool> go { true };
        std::thread last ([&] { while (go) { if (oneDevice) play (1); else studio.pretend (in, 1, blockIn, rateIn); juce::Thread::sleep (5); } });
        studio.stopRecording();
        go = false;
        last.join();
        const auto take = load (studio.take());
        double said = 0.0, other = 1.0e-20, best = 1.0e9;
        for (int shift = -blockIn; shift <= 2 * blockIn; ++shift)               // where exactly it began, to a block
        {
            const auto from = (int) (begins * rateIn) + shift - processor.getLatencySamples();
            double difference = 0.0;
            for (int i = (int) rateIn; i < (int) rateIn + 2000; ++i) difference += std::abs (take.getSample (0, i) - voice[(size_t) (from + i)]);
            if (difference > best) continue;
            best = difference;
            said = other = 1.0e-20;
            for (int i = (int) (0.5 * rateIn); i < (int) (6.5 * rateIn); ++i) { said += juce::square (voice[(size_t) (from + i)]); other += juce::square (take.getSample (0, i) - voice[(size_t) (from + i)]); }
        }
        result.leftover = dB (said / other);
        const auto n = played.size() - 8192;
        const std::vector<float> end (played.begin() + 8192 + (std::ptrdiff_t) (n * (begins + 9.0) / seconds), played.end());
        result.level = dB (powerOf (end, 0, end.size()));
        result.state = studio.feedbackFilter().state();
        result.loudness = studio.feedbackFilter().loudness();
        result.turned = studio.feedbackFilter().turnedDown();
        folder.deleteRecursively();
        return result;
    }
};

static void testFeedbackFilter()
{
    std::puts ("\nThe loudspeaker in the same room");
    for (const bool one : { true, false })
    {
        const juce::String how = one ? "one interface" : "two devices, two clocks";
        RoomTest t;
        t.oneDevice = one;
        t.filter = false;
        auto r = t.run();
        check (r.level > -15.0, how + ": without the filter it howls", num (r.level, 1) + " dB, two seconds after the voice has stopped");
        t.filter = true;
        r = t.run();
        check (r.level < -60.0 && r.state == FeedbackFilter::State::working && std::abs (r.loudness - t.loudness) < 3.0, "with it, it does not", num (r.level, 1) + " dB; the loudspeaker was measured at " + num (r.loudness, 1) + " dB, it is " + num (t.loudness, 1));
        check (r.leftover > 18.0, "and hardly any of the loudspeaker gets into the take", "it is " + num (r.leftover, 1) + " dB softer than the voice");
        t.loudness = -50.0;
        r = t.run();
        check (r.state == FeedbackFilter::State::idle && r.level < -60.0, "with headphones it notices that there is nothing to do");
    }
}

/** What the guard does about a sound it hears while nobody knows whether the microphone hears the loudspeaker. */
static void testGuard()
{
    std::puts ("\nThe guard against whistles, with headphones on");
    constexpr double rate = 48000.0;
    constexpr int B = 256;
    const auto turned = [&] (const std::vector<float>& x, double until)
    {
        room::Guard guard;
        guard.prepare (rate, B);
        for (int at = 0; at + B <= juce::jmin ((int) x.size(), (int) (until * rate)); at += B)
        {
            double power = 0.0;
            for (int i = 0; i < B; ++i) power += x[(size_t) (at + i)] * x[(size_t) (at + i)];
            guard.listen (x.data() + at, false);
            guard.weigh ((float) (power / B), B / rate);
        }
        return -guard.turn();
    };

    for (const float loud : { 1.0f, 2.5f })
    {
        auto voice = somebody (rate, 12.0, true);
        for (auto& v : voice) v *= loud;
        check (turned (voice, 12.0) == 0.0f, "a note sung for ten seconds is left alone" + juce::String (loud > 1.0f ? ", very loud as well" : ""));
    }

    std::vector<float> whistle ((size_t) (2.0 * rate)), howl = whistle, blast = whistle;
    juce::Random dice (9);
    for (size_t i = 0; i < whistle.size(); ++i)
    {
        const double t = (double) i / rate, wave = std::sin (juce::MathConstants<double>::twoPi * 1730.0 * t);
        whistle[i] = (float) (juce::jmin (0.1, 1.0e-4 * std::exp (12.0 * t)) * wave) + 0.002f * (dice.nextFloat() - 0.5f);
        howl[i] = (float) juce::jlimit (-0.3, 0.3, wave) + 0.002f * (dice.nextFloat() - 0.5f);
        blast[i] = juce::jlimit (-1.0f, 1.0f, 3.0f * (dice.nextFloat() - 0.5f));
    }
    check (turned (whistle, 0.7) > 10.0f, "a whistle that grows is turned down before it is loud", num (turned (whistle, 0.7), 0) + " dB after 0.7 s");
    check (turned (howl, 0.5) >= 6.0f && turned (howl, 1.5) > 20.0f, "so is one with overtones", num (turned (howl, 0.5), 0) + " dB after 0.5 s, " + num (turned (howl, 1.5), 0) + " dB after 1.5 s");
    check (turned (blast, 0.29) == 0.0f && turned (blast, 0.8) > 25.0f, "and a howl without any pitch that drowns everything", num (turned (blast, 0.8), 0) + " dB after 0.8 s");
}

int main()
{
    const juce::ScopedJuceInitialiser_GUI gui;
    testBridge();
    testTakes();
    testStudio();
    testInterface();
    testNoiseFilter();
    testFeedbackFilter();
    testGuard();
    std::printf ("\n%d passed, %d failed\n", passed, failed);
    return failed == 0 ? 0 : 1;
}
