// Takes background noise out of a voice: a fan, hiss, hum, typing.
//
// RNNoise, a small neural network, has learnt from many hours of speech what is voice and what is noise. It has never heard
// anybody sing, though, and takes a long note for noise after a second. So there is a second opinion: a sound that stands
// clear of the steady noise, has a pitch, lasts and is not much softer than the voice has been is left alone, whatever the
// network says.
#pragma once

#include <atomic>
#include <memory>
#include <vector>

class NoiseFilter
{
public:
    NoiseFilter();
    ~NoiseFilter();

    /** Call this while no sound is running. Block is the number of samples that usually come at a time. */
    void prepare (double sampleRate, int block);

    /** Works in place. While it is off, the sound passes unchanged and without delay. */
    void process (float* sound, int numSamples) noexcept;

    void setActive (bool shouldWork) noexcept           { active = shouldWork; }
    bool isActive() const noexcept                      { return active.load(); }

    /** How sure it is that somebody speaks or sings right now, 0 to 1. It knows that while it is off as well. */
    float voice() const noexcept                        { return somebody; }

    /** How much later the sound comes out while it is on, in samples. */
    int delay() const noexcept                          { return late.load(); }

private:
    static constexpr int frame = 480;                   // what the network looks at: 10 ms

    struct Network;
    void work() noexcept;

    std::unique_ptr<Network> network;
    std::atomic<bool> active { false };
    std::atomic<int> late { 0 };
    float mix = 0.0f, step = 0.0f;                      // 0: off, 1: on
    float somebody = 0.0f;

    // The network wants 44100 or 48000 Hz. Twice or four times that is brought down and up again.
    int times = 1;
    std::vector<float> taps, before, after;             // the filter for that, and the ends of what went through it
    std::vector<float> in, slow, clean;
    int filled = 0;

    std::vector<float> ready;                           // finished sound waiting to be called for
    size_t written = 0, read = 0;
};
