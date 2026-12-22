// Carries sound from the microphone to the loudspeaker when they are two separate devices.
//
// Each device has its own clock, and no two clocks agree: after a minute one of them is a few samples ahead. Programs that
// ignore this drop or repeat a little sound every now and then, which is what makes such recordings choppy. Here the
// microphone sets the pace of everything that matters (the effects and the recording), and only what you hear is stretched
// or squeezed, by a few millionths, to fit the loudspeaker.
#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include "Sinc.h"

class ClockBridge
{
public:
    ClockBridge();

    /** Call these while the side in question is not running. Block is the number of samples it handles at a time. */
    void setInput (double sampleRate, int block);
    void setOutput (double sampleRate, int block);

    /** The microphone's side. `now` is the time in seconds, on the same clock as for pull(). */
    void push (const float* left, const float* right, int numSamples, double now) noexcept;

    /** The loudspeaker's side. Silent while there is nothing to play. */
    void pull (float* left, float* right, int numSamples, double now) noexcept;

    /** How long it takes from the microphone to the loudspeaker's hands, in seconds. */
    double delay() const noexcept                       { return waiting.load (std::memory_order_relaxed); }

    /** How often the loudspeaker ran out of sound. */
    int dropouts() const noexcept                       { return ranOut.load (std::memory_order_relaxed); }

    /** How much faster than its own sample rate says the microphone's clock runs, seen from the loudspeaker. */
    double drift() const noexcept                       { return learned.load (std::memory_order_relaxed); }

private:
    static constexpr int size = 1 << 16, chunk = 256, fade = 128;

    void configure();
    void render (double from, float* left, float* right, int numSamples) noexcept;

    juce::AudioBuffer<float> ring { 2, size };
    std::atomic<juce::int64> written { 0 };
    std::atomic<double> writtenAt { 0.0 };              // when

    juce::SpinLock setup;                               // guards everything below while a device is being changed
    Sinc sinc;
    double rateIn = 0.0, rateOut = 0.0, step = 1.0, cutoff = 0.0;
    int blockIn = 0, blockOut = 0;

    bool running = false;
    double position = 0.0;                              // where the loudspeaker is, counted in the microphone's samples
    double target = 0.0, average = 0.0, correction = 0.0;       // the distance to the microphone: wanted, measured
    float gain = 0.0f;
    std::vector<float> scratch[2], old[2];

    std::atomic<double> waiting { 0.0 }, learned { 0.0 };
    std::atomic<int> ranOut { 0 };
};
