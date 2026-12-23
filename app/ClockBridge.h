// Carries sound from the microphone to the loudspeaker when they are two separate devices.
//
// Each device has its own clock, and no two clocks agree: after a minute one of them is a few samples ahead. Programs that
// ignore this drop or repeat a little sound every now and then, which is what makes such recordings choppy. Here the
// microphone sets the pace of everything that matters (the effects and the recording), and only what you hear is stretched
// or squeezed, by a few millionths, to fit the loudspeaker.
//
// The longer it runs, the slower it steers. Windows' devices call up to a millisecond early or late, and that should not move
// the sound to and fro: the feedback filter has to know the way from the loudspeaker back to the microphone exactly.
#pragma once

#include <atomic>
#include <cstdint>
#include <vector>
#include "Sinc.h"

class ClockBridge
{
public:
    ClockBridge();

    /** Call these while the side in question is not running. Block is the number of samples it handles at a time.
        @param jumps  whether it may jump to the exact place during the first seconds, as the feedback filter needs it. Without,
                      it glides there, which nobody can hear. */
    void setInput (double sampleRate, int block);
    void setOutput (double sampleRate, int block, bool jumps = true);

    /** The microphone's side. `now` is the time in seconds, on the same clock as for pull(). */
    void push (const float* left, const float* right, int numSamples, double now) noexcept;

    /** The loudspeaker's side. Silent while there is nothing to play. */
    void pull (float* left, float* right, int numSamples, double now) noexcept;

    /** How long it takes from the microphone to the loudspeaker's hands, in seconds. */
    double delay() const noexcept                       { return waiting.load (std::memory_order_relaxed); }

    /** The least number of the microphone's samples that lie between push() and the air. */
    int least() const noexcept                          { return (int) (wanted.load (std::memory_order_relaxed) - 0.003 * rateIn + blockOut * step); }

    /** How much longer, in the microphone's samples, the sound takes than at some other moment, as far as this bridge can
        tell: it knows its own steering and jumps, but not how the clocks differ. */
    double extra() const noexcept                       { return moved.load (std::memory_order_relaxed); }

    /** Whether both sides are running and it has found its place between them. */
    bool isSteady() const noexcept                      { return steady.load (std::memory_order_relaxed); }

    /** How often the loudspeaker ran out of sound. */
    int dropouts() const noexcept                       { return ranOut.load (std::memory_order_relaxed); }

    /** How much faster than its own sample rate says the microphone's clock runs, seen from the loudspeaker. */
    double drift() const noexcept                       { return learned.load (std::memory_order_relaxed); }

private:
    static constexpr int size = 1 << 16, chunk = 256, fade = 128;

    void configure();
    void render (double from, float* left, float* right, int numSamples) noexcept;

    std::vector<float> ring[2];
    std::atomic<int64_t> written { 0 };
    std::atomic<double> writtenAt { 0.0 };              // when

    std::atomic_flag setup = ATOMIC_FLAG_INIT;          // guards everything below while a device is being changed
    Sinc sinc;
    double rateIn = 0.0, rateOut = 0.0, step = 1.0, cutoff = 0.0;
    int blockIn = 0, blockOut = 0;

    bool running = false;
    double position = 0.0;                              // where the loudspeaker is, counted in the microphone's samples
    double target = 0.0, average = 0.0, nearly = 0.0, correction = 0.0;     // the distance to the microphone: wanted, measured, on the way to that
    double age = 0.0;                                   // seconds since it started
    bool exact = true;
    int centred = 0;                                    // how often it has gone to the exact place since then
    double handed = 0.0;                                // what the loudspeaker has got so far, by the microphone's nominal clock
    float gain = 0.0f;
    std::vector<float> scratch[2], old[2];

    std::atomic<double> waiting { 0.0 }, learned { 0.0 }, wanted { 0.0 }, moved { 0.0 };
    std::atomic<bool> steady { false };
    std::atomic<int> ranOut { 0 };
};
