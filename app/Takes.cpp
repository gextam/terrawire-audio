#include "Takes.h"

Recorder::Recorder (juce::TimeSliceThread& disk) : thread (disk) {}

Recorder::~Recorder()                                   { stop(); }

bool Recorder::start (const juce::File& file, double sampleRate)
{
    stop();
    if (sampleRate <= 0.0 || file.getParentDirectory().createDirectory().failed()) return false;

    std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
    if (stream == nullptr) return false;
    auto wav = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (sampleRate).withNumChannels (2).withBitsPerSample (24));
    if (wav == nullptr) return false;

    auto fresh = std::make_unique<juce::AudioFormatWriter::ThreadedWriter> (wav.release(), thread, room);
    fresh->setFlushInterval ((int) sampleRate);         // so that a crash or a flat battery costs a second at most
    rate = sampleRate;
    samples = 0;
    lost = 0;
    gain = 0.0f;
    ending = false;
    ended.reset();

    const juce::SpinLock::ScopedLockType sl (lock);
    writer = std::move (fresh);
    return true;
}

void Recorder::stop()
{
    if (writer == nullptr) return;
    ending = true;
    ended.wait (100);                                   // in vain if the microphone has just been unplugged

    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> old;
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        old = std::move (writer);
    }
    old.reset();                                        // writes what is left and closes the file
}

void Recorder::write (const float* left, const float* right, int numSamples) noexcept
{
    const juce::SpinLock::ScopedLockType sl (lock);
    if (writer == nullptr) return;

    while (numSamples > 0)
    {
        const bool out = ending.load();
        const int n = juce::jmin (numSamples, scratch.getNumSamples(), out ? juce::roundToInt (gain * (float) fade) : numSamples);
        if (n == 0) { ended.signal(); return; }             // faded out

        const float* data[] = { left, right };
        if (out || gain < 1.0f)
        {
            for (int c = 0; c < 2; ++c) scratch.copyFrom (c, 0, data[c], n);
            for (int i = 0; i < n; ++i)
            {
                gain = juce::jlimit (0.0f, 1.0f, gain + (out ? -1.0f : 1.0f) / (float) fade);
                scratch.getWritePointer (0)[i] *= gain;
                scratch.getWritePointer (1)[i] *= gain;
            }
            data[0] = scratch.getReadPointer (0);
            data[1] = scratch.getReadPointer (1);
        }
        if (writer->write (data, n)) samples += n;
        else ++lost;
        left += n;
        right += n;
        numSamples -= n;
    }
}

//======================================================================================================================
Player::Player (juce::TimeSliceThread& disk) : thread (disk)
{
    retune();
}

void Player::setOutputRate (double newRate)
{
    const juce::SpinLock::ScopedLockType sl (lock);
    rateOut = newRate;
    retune();
}

void Player::retune()
{
    step = reader != nullptr ? reader->sampleRate / rateOut : 1.0;
    sinc.design (juce::jmin (1.0, 1.0 / step));
    scratch.setSize (2, (int) (chunk * step) + 2 * Sinc::half + 8);
}

bool Player::start (const juce::File& file)
{
    stop();
    std::unique_ptr<juce::AudioFormatReader> wav (juce::WavAudioFormat().createReaderFor (file.createInputStream().release(), true));
    if (wav == nullptr || wav->lengthInSamples <= 0) return false;

    const int ahead = (int) (wav->sampleRate * 2.0);
    auto fresh = std::make_unique<juce::BufferingAudioReader> (wav.release(), thread, ahead);
    juce::AudioBuffer<float> first (2, chunk);
    fresh->setReadTimeout (500);
    fresh->read (&first, 0, chunk, 0, true, true);      // waits until the beginning has been loaded
    fresh->setReadTimeout (0);

    const juce::SpinLock::ScopedLockType sl (lock);
    std::swap (reader, fresh);
    position = 0.0;
    at = 0.0;
    gain = 1.0f;
    stopping = false;
    retune();
    playing = true;
    return true;
}

void Player::stop()
{
    stopping = true;
    for (int k = 0; k < 20 && playing; ++k) juce::Thread::sleep (2);        // time for the fade
    playing = false;

    std::unique_ptr<juce::BufferingAudioReader> old;
    const juce::SpinLock::ScopedLockType sl (lock);
    std::swap (reader, old);
}

void Player::add (float* left, float* right, int numSamples) noexcept
{
    const juce::SpinLock::ScopedTryLockType sl (lock);
    if (! sl.isLocked() || ! playing || reader == nullptr) return;

    float* const out[] = { left, right };
    for (int done = 0; done < numSamples;)
    {
        const int n = juce::jmin (chunk, numSamples - done);
        const auto first = (juce::int64) std::floor (position) + 1 - Sinc::half;
        const int count = juce::jmin (scratch.getNumSamples(), (int) ((juce::int64) std::floor (position + (n - 1) * step) + Sinc::half - first) + 1);
        reader->read (&scratch, 0, count, first, true, true);

        for (int i = 0; i < n; ++i)
        {
            const double where = position + i * step;
            const auto whole = (juce::int64) std::floor (where);
            if (stopping) gain = juce::jmax (0.0f, gain - 1.0f / (float) fade);
            for (int c = 0; c < 2; ++c) out[c][done + i] += gain * sinc.at (scratch.getReadPointer (c, (int) (whole - first)), (float) (where - (double) whole));
        }
        position += n * step;
        done += n;
    }

    at = position / reader->sampleRate;
    if (gain <= 0.0f || position >= (double) reader->lengthInSamples + Sinc::half) playing = false;
}

//======================================================================================================================
static int numberOf (const juce::File& f)
{
    const auto name = f.getFileNameWithoutExtension();
    return name.startsWithIgnoreCase ("Take ") ? name.substring (5).getIntValue() : 0;
}

juce::File takes::latest (const juce::File& folder)
{
    juce::File best;
    for (const auto& f : folder.findChildFiles (juce::File::findFiles, false, "Take *.wav"))
        if (numberOf (f) > numberOf (best)) best = f;
    return best;
}

juce::File takes::next (const juce::File& folder)
{
    return folder.getChildFile ("Take " + juce::String (numberOf (latest (folder)) + 1).paddedLeft ('0', 3) + ".wav");
}

double takes::secondsIn (const juce::File& take)
{
    if (! take.existsAsFile()) return 0.0;
    const std::unique_ptr<juce::AudioFormatReader> wav (juce::WavAudioFormat().createReaderFor (take.createInputStream().release(), true));
    return wav != nullptr && wav->sampleRate > 0.0 ? (double) wav->lengthInSamples / wav->sampleRate : 0.0;
}
