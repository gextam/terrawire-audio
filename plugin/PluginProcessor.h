#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "VoiceEngine.h"

/** The last few seconds of a signal, reduced to what a waveform display needs.
    The audio thread writes; the window may read at any time without holding it up. */
class WaveLog
{
public:
    struct Slice { float low = 0.0f, high = 0.0f, average = 0.0f; };

    static constexpr juce::uint32 capacity = 2048;
    static constexpr double slicesPerSecond = 344.0;

    void prepare (double sampleRate);
    void add (const float* left, const float* right, int numSamples) noexcept;

    /** Number of slices written so far; slices [count - capacity, count) can be read. */
    juce::uint32 count() const noexcept                 { return written.load (std::memory_order_acquire); }
    Slice get (juce::uint32 index) const noexcept;

private:
    struct Cell { std::atomic<float> low { 0.0f }, high { 0.0f }, average { 0.0f }; };

    std::array<Cell, capacity> cells;
    std::atomic<juce::uint32> written { 0 };
    int samplesPerSlice = 128, filled = 0;
    float low = 0.0f, high = 0.0f, energy = 0.0f;
};

//======================================================================================================================
class TerrawireProcessor final : public juce::AudioProcessor
{
public:
    TerrawireProcessor();

    void prepareToPlay (double sampleRate, int blockSize) override;
    void releaseResources() override {}
    void reset() override                               { engine.reset(); }
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                     { return true; }

    const juce::String getName() const override         { return JucePlugin_Name; }
    bool acceptsMidi() const override                   { return false; }
    bool producesMidi() const override                  { return false; }
    double getTailLengthSeconds() const override        { return tw::Reverb::tailSeconds(); }

    int getNumPrograms() override                       { return 1; }
    int getCurrentProgram() override                    { return 0; }
    void setCurrentProgram (int) override               {}
    const juce::String getProgramName (int) override    { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState state;
    WaveLog inputWave, outputWave;

private:
    void run (juce::AudioBuffer<float>&, const tw::Settings&);

    tw::VoiceEngine engine;
    std::atomic<float>* autotune;
    std::atomic<float>* voice;
    std::atomic<float>* robot;
    std::atomic<float>* reverb;
    std::atomic<float>* glitch;
    std::atomic<float>* key;
    std::atomic<float>* scale;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TerrawireProcessor)
};
