#include "PluginProcessor.h"
#include "PluginEditor.h"

//======================================================================================================================
void WaveLog::prepare (double sampleRate)
{
    samplesPerSlice = juce::jmax (1, juce::roundToInt (sampleRate / slicesPerSecond));
    filled = 0;
    low = high = energy = 0.0f;
}

void WaveLog::add (const float* left, const float* right, int numSamples) noexcept
{
    for (int i = 0; i < numSamples; ++i)
    {
        low  = juce::jmin (low, left[i], right[i]);
        high = juce::jmax (high, left[i], right[i]);
        energy += 0.5f * (left[i] * left[i] + right[i] * right[i]);

        if (++filled >= samplesPerSlice)
        {
            const auto n = written.load (std::memory_order_relaxed);
            auto& c = cells[n % capacity];
            c.low.store (low, std::memory_order_relaxed);
            c.high.store (high, std::memory_order_relaxed);
            c.average.store (std::sqrt (energy / (float) filled), std::memory_order_relaxed);
            written.store (n + 1, std::memory_order_release);
            filled = 0;
            low = high = energy = 0.0f;
        }
    }
}

WaveLog::Slice WaveLog::get (juce::uint32 index) const noexcept
{
    const auto& c = cells[index % capacity];
    return { c.low.load (std::memory_order_relaxed), c.high.load (std::memory_order_relaxed), c.average.load (std::memory_order_relaxed) };
}

//======================================================================================================================
static juce::AudioProcessorValueTreeState::ParameterLayout makeParameters()
{
    const auto knob = [] (const char* id, const char* name, float low, float high)
    {
        const bool twoSided = low < 0.0f;
        const auto text = [twoSided] (float v, int)
        {
            const float tidy = std::round (v * 10.0f) / 10.0f;
            const auto digits = juce::String (tidy, juce::approximatelyEqual (tidy, std::round (tidy)) ? 0 : 1);
            return twoSided && tidy > 0.0f ? "+" + digits : digits;
        };
        return std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name,
                                                            juce::NormalisableRange<float> (low, high, 0.1f), 0.0f,
                                                            juce::AudioParameterFloatAttributes().withStringFromValueFunction (text));
    };

    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add (knob ("autotune", "Autotune", 0.0f, 100.0f),
                knob ("voice", "Voice Changer", -10.0f, 10.0f),
                knob ("robot", "Robot", 0.0f, 100.0f),
                knob ("reverb", "Reverb", 0.0f, 100.0f),
                knob ("glitch", "Glitch", 0.0f, 100.0f),
                std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "key", 1 }, "Key", juce::StringArray (tw::kKeyNames, tw::kNumKeys), 0),
                std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "scale", 1 }, "Scale", juce::StringArray (tw::kScaleNames, tw::kNumScales), 0));
    return layout;
}

TerrawireProcessor::TerrawireProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo())
                                       .withOutput ("Output", juce::AudioChannelSet::stereo())),
      state (*this, nullptr, "TERRAWIRE", makeParameters()),
      autotune (state.getRawParameterValue ("autotune")),
      voice (state.getRawParameterValue ("voice")),
      robot (state.getRawParameterValue ("robot")),
      reverb (state.getRawParameterValue ("reverb")),
      glitch (state.getRawParameterValue ("glitch")),
      key (state.getRawParameterValue ("key")),
      scale (state.getRawParameterValue ("scale"))
{
    engine.prepare (44100.0);
    setLatencySamples (engine.latency());
}

bool TerrawireProcessor::isBusesLayoutSupported (const BusesLayout& layout) const
{
    const auto out = layout.getMainOutputChannelSet();
    return out == layout.getMainInputChannelSet() && (out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono());
}

void TerrawireProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate);
    inputWave.prepare (sampleRate);
    outputWave.prepare (sampleRate);
    setLatencySamples (engine.latency());
}

void TerrawireProcessor::run (juce::AudioBuffer<float>& buffer, const tw::Settings& settings)
{
    const juce::ScopedNoDenormals noDenormals;
    if (buffer.getNumChannels() == 0) return;

    auto* left = buffer.getWritePointer (0);
    auto* right = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : left;
    inputWave.add (left, right, buffer.getNumSamples());
    engine.process (left, right, buffer.getNumSamples(), settings);
    outputWave.add (left, right, buffer.getNumSamples());
}

void TerrawireProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    tw::Settings s;
    s.autotune = autotune->load (std::memory_order_relaxed);
    s.voice = voice->load (std::memory_order_relaxed);
    s.robot = robot->load (std::memory_order_relaxed);
    s.reverb = reverb->load (std::memory_order_relaxed);
    s.glitch = glitch->load (std::memory_order_relaxed);
    s.key = juce::roundToInt (key->load (std::memory_order_relaxed));
    s.scale = juce::roundToInt (scale->load (std::memory_order_relaxed));

    if (auto* host = getPlayHead())
        if (const auto position = host->getPosition())
        {
            s.bpm = position->getBpm().orFallback (120.0);
            s.playing = position->getIsPlaying() && position->getPpqPosition().hasValue();
            s.beat = position->getPpqPosition().orFallback (0.0);
        }

    run (buffer, s);
}

void TerrawireProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    run (buffer, {});                                   // everything at zero: the same delay, nothing else
}

juce::AudioProcessorEditor* TerrawireProcessor::createEditor()
{
    return new TerrawireEditor (*this);
}

void TerrawireProcessor::getStateInformation (juce::MemoryBlock& block)
{
    if (const auto xml = state.copyState().createXml()) copyXmlToBinary (*xml, block);
}

void TerrawireProcessor::setStateInformation (const void* data, int size)
{
    if (const auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (state.state.getType()))
            state.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new TerrawireProcessor();
}
