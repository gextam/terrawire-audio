// The app without its window: microphone -> effects -> recording and loudspeaker.
//
// The effects run on the microphone's thread, so a recording holds every sample the microphone delivered, whatever the
// loudspeaker is doing. The two may be different devices with different sample rates (see ClockBridge). With an audio
// interface that has an ASIO driver, both can be the same device, and then nothing comes between them.
#pragma once

#include <juce_audio_devices/juce_audio_devices.h>
#include "ClockBridge.h"
#include "Microphone.h"
#include "PluginProcessor.h"
#include "Takes.h"

/** Something to connect to: a Windows device, or channels of an ASIO driver. */
struct Port
{
    juce::String name;                                  // as shown to the user
    juce::String driver;                                // the ASIO driver, or nothing for a Windows device
    juce::String id;                                    // what Windows calls the device
    int channel = 0;                                    // ASIO: the channel, or the first of two

    bool exists() const                                 { return driver.isNotEmpty() || id.isNotEmpty(); }
    bool isAsio() const                                 { return driver.isNotEmpty(); }
    bool operator== (const Port& p) const               { return driver == p.driver && id == p.id && channel == p.channel; }
    bool operator!= (const Port& p) const               { return ! (*this == p); }

    std::unique_ptr<juce::XmlElement> toXml (const juce::String& tag) const;
    static Port fromXml (const juce::XmlElement*);
};

//======================================================================================================================
class Studio final : private Microphone::Client,
                     private juce::Timer
{
public:
    Studio (TerrawireProcessor&, const juce::File& folder);
    ~Studio() override;

    //---- Connections -------------------------------------------------------------------------------------------------
    std::vector<Port> microphones() const;              // what can be chosen now, Windows' own preference first
    std::vector<Port> loudspeakers() const;

    /** Connects to these, or to what Windows prefers where they are not there. */
    void open (const Port& microphone, const Port& loudspeaker);

    /** Changes one of the two. If it does not work, the old one stays and trouble() says why for a while. */
    void setMicrophone (const Port&);
    void setLoudspeaker (const Port&);

    const Port& microphone() const noexcept             { return in; }
    const Port& loudspeaker() const noexcept            { return out; }

    /** What to connect to next time: the user's own choice, even while something else stands in for it. */
    const Port& wantedMicrophone() const noexcept       { return wishIn; }
    const Port& wantedLoudspeaker() const noexcept      { return wishOut; }

    /** What the user should know about, or nothing. */
    juce::String trouble() const;

    //---- Hearing yourself --------------------------------------------------------------------------------------------
    void setHearing (bool shouldHear) noexcept          { hearing = shouldHear; }
    bool isHearing() const noexcept                     { return hearing.load(); }

    //---- Takes -------------------------------------------------------------------------------------------------------
    bool record();
    void stopRecording();
    bool isRecording() const noexcept                   { return recorder.isRunning(); }

    bool play();
    void stopPlaying()                                  { player.stop(); }
    bool isPlaying() const noexcept                     { return player.isRunning(); }

    /** Position in the take being recorded or played, or else the length of the latest one. */
    double seconds() const noexcept                     { return isRecording() ? recorder.seconds() : isPlaying() ? player.seconds() : length; }

    juce::File take() const                             { return latest; }
    juce::File folder() const                           { return directory; }

    /** Holes in the latest take: sound that the microphone or the disk lost. Should be 0. */
    int gapsInTake() const noexcept                     { return isRecording() ? countGaps() - gapsBefore : gapsAfter; }

    //---- For the tests -----------------------------------------------------------------------------------------------
    /** Plays the part of the microphone. Not together with open(). */
    void pretend (const float* const* channels, int numChannels, int numSamples, double sampleRate);
    void pretend (const Port& microphone, const Port& loudspeaker)  { in = microphone; out = loudspeaker; }

    /** What an ASIO driver talks to. */
    juce::AudioIODeviceCallback& socket() noexcept      { return asio; }


    double sampleRate() const noexcept                  { return rate; }
    const ClockBridge& link() const noexcept            { return bridge; }
    juce::String describe() const;

private:
    /** A device run by the framework: an ASIO driver, which may be microphone, loudspeaker or both, or Windows' loudspeaker. */
    struct Device final : juce::AudioIODeviceCallback
    {
        explicit Device (Studio& s) : studio (s) {}
        ~Device() override                              { close(); }

        void close();
        bool isLost();

        void audioDeviceIOCallbackWithContext (const float* const*, int, float* const*, int, int, const juce::AudioIODeviceCallbackContext&) override;
        void audioDeviceAboutToStart (juce::AudioIODevice*) override;
        void audioDeviceStopped() override {}

        Studio& studio;
        std::unique_ptr<juce::AudioIODevice> device;
        std::atomic<juce::uint32> calls { 0 };
        juce::uint32 callsSeen = 0;
        int quietChecks = 0;
    };

    void timerCallback() override;
    void microphoneHeard (const float* const* channels, int numChannels, int numSamples) override;

    juce::String openAsio();
    juce::String openMicrophone();
    juce::String openLoudspeaker();
    void connect();                                     // opens whatever is missing
    void change (Port& which, const Port& wanted);
    void tell (const juce::String& what);
    void prepareEffects (double sampleRate);
    int countGaps() const noexcept;

    void work (const float* const* channels, int numChannels, int numSamples) noexcept;
    void speak (float* const* channels, int numChannels, int numSamples) noexcept;

    TerrawireProcessor& processor;
    const juce::File directory;
    juce::File latest;
    double length = 0.0;
    juce::TimeSliceThread disk { "Disk" };
    Recorder recorder { disk };
    Player player { disk };
    ClockBridge bridge;

    // The microphone's thread
    juce::AudioBuffer<float> voice { 2, Microphone::largestBlock };
    juce::MidiBuffer noNotes;
    std::vector<float> levels;                          // loudness of each channel, to find the one with the microphone
    int listeningTo = 0;
    float swing = 1.0f;                                 // from the previous channel to this one
    int previous = 0;
    std::atomic<int> silence { 0 };                     // samples since the microphone last gave anything but zeros
    double rate = 0.0;
    bool pretending = false;

    // The loudspeaker's thread
    juce::AudioBuffer<float> heard { 2, Microphone::largestBlock };
    double speakerRate = 48000.0;
    float hearingNow = 0.0f;
    std::atomic<bool> hearing { false };

    // The message thread
    std::unique_ptr<juce::AudioIODeviceType> asioDrivers, quickWindows, plainWindows;
    Port in, out, wishIn, wishOut;
    std::unique_ptr<Microphone> mic;
    Device asio { *this }, speaker { *this };
    juce::String faultIn, faultOut, note;
    juce::uint32 noteUntil = 0, retryAt = 0;
    int gapsBefore = 0, gapsAfter = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Studio)
};
