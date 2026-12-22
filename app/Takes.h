// Takes: writing them to disk while the sound goes on, and playing them back.
#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include "Sinc.h"

/** Writes what the audio thread hands over to a 24-bit WAV file. The disk may be busy for ten seconds without harm. */
class Recorder
{
public:
    explicit Recorder (juce::TimeSliceThread& disk);
    ~Recorder();

    /** Returns false if the file cannot be made. */
    bool start (const juce::File&, double sampleRate);

    /** Fades out over a few milliseconds and finishes the file. */
    void stop();

    bool isRunning() const noexcept                     { return writer != nullptr; }
    double seconds() const noexcept                     { return rate > 0.0 ? (double) samples.load() / rate : 0.0; }

    /** Sound the disk was too slow for. */
    int gaps() const noexcept                           { return lost.load(); }

    /** The audio thread's side. */
    void write (const float* left, const float* right, int numSamples) noexcept;

private:
    static constexpr int fade = 256, room = 1 << 19;

    juce::TimeSliceThread& thread;
    juce::SpinLock lock;                                // held only while `writer` is swapped
    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> writer;
    juce::AudioBuffer<float> scratch { 2, 2048 };
    double rate = 0.0;
    float gain = 0.0f;
    std::atomic<juce::int64> samples { 0 };
    std::atomic<int> lost { 0 };
    std::atomic<bool> ending { false };
    juce::WaitableEvent ended;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Recorder)
};

/** Plays a take at whatever sample rate the loudspeaker runs. */
class Player
{
public:
    explicit Player (juce::TimeSliceThread& disk);

    bool start (const juce::File&);
    void stop();

    /** False again when the end has been reached. */
    bool isRunning() const noexcept                     { return playing.load(); }
    double seconds() const noexcept                     { return at.load(); }

    /** Call while the loudspeaker is not running. */
    void setOutputRate (double);

    /** The loudspeaker's side: adds the take to what is there. */
    void add (float* left, float* right, int numSamples) noexcept;

private:
    static constexpr int chunk = 256, fade = 256;

    void retune();

    juce::TimeSliceThread& thread;
    juce::SpinLock lock;                                // guards what follows while a take is loaded
    std::unique_ptr<juce::BufferingAudioReader> reader;
    Sinc sinc;
    double rateOut = 48000.0, step = 1.0, position = 0.0;
    float gain = 0.0f;
    juce::AudioBuffer<float> scratch;

    std::atomic<bool> playing { false }, stopping { false };
    std::atomic<double> at { 0.0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Player)
};

/** The folder with the takes, "Take 001.wav" and so on. */
namespace takes
{
    juce::File latest (const juce::File& folder);
    juce::File next (const juce::File& folder);
    double secondsIn (const juce::File& take);
}
