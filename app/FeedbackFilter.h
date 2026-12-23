// Keeps the loudspeaker from howling when the microphone can hear it.
//
// The microphone picks up the voice and, a little later, the loudspeaker. The app knows exactly what it sends to the
// loudspeaker. Once it also knows what the room makes of that sound, it can work out the loudspeaker's share and take it
// away, and only the voice is left. A soft hiss of a second or two tells it the room; from then on it learns from the voice.
//
// A room is never known perfectly. If a whistle starts all the same, the loudspeaker is turned down at once.
#pragma once

#include <atomic>
#include <memory>

class FeedbackFilter
{
public:
    enum class State
    {
        off,
        waiting,                                        // until the devices run steadily
        learning,                                       // the hiss is on
        working,
        idle                                            // the microphone does not hear the loudspeaker: headphones
    };

    FeedbackFilter();
    ~FeedbackFilter();

    /** Call this while no sound is running.
        @param block   the number of samples that usually come at a time
        @param drifts  whether the microphone and the loudspeaker have clocks of their own */
    void prepare (double sampleRate, int block, bool drifts);

    /** Switch it on when something is about to come out of the loudspeaker: it starts with the hiss. */
    void setActive (bool shouldWork) noexcept           { if (active.exchange (shouldWork) != shouldWork) learn(); }
    bool isActive() const noexcept                      { return active.load(); }

    /** Starts afresh with the hiss, because the loudspeaker or the microphone has changed. */
    void learn() noexcept                               { ++wishes; }

    //---- The microphone's thread: these two take turns, always with the same number of samples -----------------------
    /** What the microphone heard. Takes the loudspeaker out of it. */
    void clean (float* sound, int numSamples) noexcept;

    /** What is known about the way from here through the loudspeaker and the air to the microphone. */
    struct Way
    {
        int least = 0;                                  // it takes at least so many samples; 0 while the devices are still starting
        double extra = 0.0;                             // so many more than at some other moment, as far as anybody knows
        float louder = 1.0f, soon = 1.0f;               // the microphone's sound has been made so many times louder, or will be before long
        bool full = false;                              // and is now about as loud as it is allowed to get
    };

    /** What is about to go to the loudspeaker. Changes it slightly, or replaces it with the hiss. */
    void send (float* left, float* right, int numSamples, const Way&) noexcept;

    //---- For the display and the tests -------------------------------------------------------------------------------
    State state() const noexcept                        { return shown.load(); }

    /** Whether there may be a whistle: what the microphone hears now says nothing about the voice. */
    bool isSuspicious() const noexcept;

    /** How far the loudspeaker is turned down because of a whistle, in dB: 0 or less. */
    float turnedDown() const noexcept                   { return turn.load(); }

    /** How loud the loudspeaker arrives in the microphone, in dB. If this and what the sound is made louder come to more than
        0, it would howl without this filter. */
    float loudness() const noexcept                     { return loud.load(); }

    /** How well taking the echo away has worked in the last second: 1 is perfect, 0 useless, less than that harmful. */
    float worth() const noexcept                        { return useful.load(); }

    /** By how many millionths the way back to the microphone gets longer: what the two clocks differ by. */
    float drift() const noexcept                        { return drifting.load(); }

private:
    struct Machine;
    std::unique_ptr<Machine> machine;

    std::atomic<bool> active { false };
    std::atomic<int> wishes { 0 };
    std::atomic<State> shown { State::off };
    std::atomic<float> turn { 0.0f }, loud { -100.0f }, useful { 0.0f }, drifting { 0.0f };
};
