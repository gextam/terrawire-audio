// Listens to one of Windows' microphones.
//
// The framework can do this too, but it keeps only 20 ms in hand: if the computer is busy for longer, sound is lost for good.
// This keeps half a second, which costs no delay, so that a recording has no holes in it.
#pragma once

#include <juce_core/juce_core.h>

class Microphone final : private juce::Thread
{
public:
    struct Listed { juce::String name, id; };

    /** The microphones that are plugged in, the one Windows prefers first. */
    static std::vector<Listed> list();

    struct Client
    {
        virtual ~Client() = default;

        /** Runs on the microphone's own thread. At most `largestBlock` samples at a time. */
        virtual void microphoneHeard (const float* const* channels, int numChannels, int numSamples) = 0;
    };

    static constexpr int largestBlock = 1024;

    /** Opens the microphone; see error(). Nothing is heard before start(). */
    Microphone (const juce::String& id, Client&);
    ~Microphone() override;

    /** What went wrong, in words for the user, or nothing. */
    juce::String error() const;

    double sampleRate() const noexcept                  { return rate; }
    int blockSize() const noexcept                      { return block; }

    void start();

    /** True once the microphone has gone away, for instance because it was unplugged. */
    bool isLost() const noexcept                        { return lost.load(); }

    /** How often Windows says that sound was lost. */
    int gaps() const noexcept                           { return numGaps.load(); }

private:
    void run() override;
    void capture();
    void fail (long result);

    const juce::String id;
    Client& client;
    double rate = 0.0;
    int block = 0;
    long failure = 0;                                   // written before `opened` is signalled
    std::atomic<bool> lost { false };
    std::atomic<int> numGaps { 0 };
    juce::WaitableEvent opened;
    void* const go;
    void* const finish;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Microphone)
};
