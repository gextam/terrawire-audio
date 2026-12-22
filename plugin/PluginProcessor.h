#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "VoiceEngine.h"

/** The last moments of a signal, for the analyzers. The audio thread writes; the window may read at any time without holding
    it up. */
class SoundLog
{
public:
    static constexpr juce::uint32 capacity = 1 << 15;

    void prepare (double sampleRate) noexcept           { rate.store (sampleRate, std::memory_order_release); }
    void add (const float* left, const float* right, int numSamples) noexcept;

    double sampleRate() const noexcept                  { return rate.load (std::memory_order_acquire); }

    /** How many samples there have been so far. */
    juce::uint32 count() const noexcept                 { return written.load (std::memory_order_acquire); }

    /** The newest samples, left and right together, the very last one at the end. At most half the capacity. */
    void copyLatest (float* sound, int numSamples) const noexcept;

private:
    std::array<std::atomic<float>, capacity> cells {};
    std::atomic<juce::uint32> written { 0 };
    std::atomic<double> rate { 0.0 };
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
    SoundLog inputSound, outputSound;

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
