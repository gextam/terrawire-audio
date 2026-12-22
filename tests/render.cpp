// Runs a WAV file through the engine, exactly as a DAW would, and writes the result.
//
//   render in.wav out.wav [--autotune 0..100] [--voice -10..10] [--robot 0..100] [--reverb 0..100] [--glitch 0..100]
//                         [--block 256] [--bpm 120] [--playing] [--tail seconds] [--trace pitch.csv]
#include "VoiceEngine.h"
#include "Wav.h"

#include <chrono>
#include <cstdlib>

int main (int argc, char** argv)
{
    if (argc < 3) { std::puts ("render in.wav out.wav [options]"); return 2; }

    tw::Settings s;
    int block = 256;
    double tail = 0.0;
    std::string trace;
    for (int i = 3; i < argc; ++i)
    {
        const std::string a = argv[i];
        const auto value = [&] { return i + 1 < argc ? std::atof (argv[++i]) : 0.0; };
        if (a == "--autotune")     s.autotune = (float) value();
        else if (a == "--voice")   s.voice = (float) value();
        else if (a == "--robot")   s.robot = (float) value();
        else if (a == "--reverb")  s.reverb = (float) value();
        else if (a == "--glitch")  s.glitch = (float) value();
        else if (a == "--block")   block = std::max (1, (int) value());
        else if (a == "--bpm")     s.bpm = value();
        else if (a == "--tail")    tail = value();
        else if (a == "--playing") s.playing = true;
        else if (a == "--trace" && i + 1 < argc) trace = argv[++i];
        else { std::printf ("unknown option %s\n", a.c_str()); return 2; }
    }

    Wav w;
    if (! Wav::read (argv[1], w)) { std::printf ("cannot read %s\n", argv[1]); return 1; }
    if (w.channels.size() == 1) w.channels.push_back (w.channels[0]);
    w.channels.resize (2);
    for (auto& c : w.channels) c.resize (c.size() + (size_t) (tail * w.rate), 0.0f);

    tw::VoiceEngine engine;
    engine.prepare (w.rate);
    FILE* t = trace.empty() ? nullptr : std::fopen (trace.c_str(), "w");
    if (t != nullptr) std::fputs ("time,voiced,hz,clarity,level,outnote\n", t);

    const auto began = std::chrono::steady_clock::now();
    for (int at = 0; at < w.length(); at += block)
    {
        const int n = std::min (block, w.length() - at);
        s.beat = (double) at / w.rate * s.bpm / 60.0;
        engine.process (w.channels[0].data() + at, w.channels[1].data() + at, n, s);
        if (t != nullptr)
        {
            const auto& p = engine.pitch();
            std::fprintf (t, "%.5f,%d,%.3f,%.3f,%.5f,%.3f\n", (double) (at + n) / w.rate, p.voiced ? 1 : 0,
                          p.voiced ? w.rate / p.period : 0.0, p.clarity, p.level, p.voiced ? engine.outputNote() : 0.0f);
        }
    }
    const double took = std::chrono::duration<double> (std::chrono::steady_clock::now() - began).count();
    if (t != nullptr) std::fclose (t);

    if (! w.write (argv[2])) { std::printf ("cannot write %s\n", argv[2]); return 1; }
    std::printf ("%.2f s of audio in %.3f s: %.2f %% of one core, delay %d samples (%.1f ms)\n", (double) w.length() / w.rate, took,
                 100.0 * took * w.rate / w.length(), engine.latency(), 1000.0 * engine.latency() / w.rate);
    return 0;
}
