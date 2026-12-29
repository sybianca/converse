// SPDX-License-Identifier: AGPL-3.0-only
#include "Processor.h"
#include "ReadState.h"

namespace converse
{

Processor::Processor()
    : juce::AudioProcessor (BusesProperties()
                                .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                .withInput ("Sidechain", juce::AudioChannelSet::stereo(), false)
                                .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      parameters (*this)
{
}

bool Processor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto mainIn = layouts.getMainInputChannelSet();
    const auto mainOut = layouts.getMainOutputChannelSet();
    if (mainIn != mainOut || (mainIn != juce::AudioChannelSet::mono() && mainIn != juce::AudioChannelSet::stereo()))
        return false;

    if (layouts.inputBuses.size() > 1)
    {
        const auto side = layouts.getChannelSet (true, 1);
        if (side != juce::AudioChannelSet::disabled() && side != juce::AudioChannelSet::mono()
            && side != juce::AudioChannelSet::stereo())
            return false;
    }
    return true;
}

void Processor::prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock)
{
    engine.prepare (sampleRate, maximumExpectedSamplesPerBlock);
}

void Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    parameters.apply (engine);

    double tempoBpm = 0.0; // Signal a lost clock even when the previous tempo was close to 120.
    if (auto* host = getPlayHead())
        if (const auto position = host->getPosition())
            tempoBpm = position->getBpm().orFallback (tempoBpm);
    engine.setTempo (tempoBpm);

    // Matching main buses occupy the first channels. The optional key follows them.
    const int channels = getMainBusNumInputChannels();
    const int sideChannels = getChannelCountOfBus (true, 1);
    const auto* inputs = buffer.getArrayOfReadPointers();
    engine.process (inputs, channels, buffer.getArrayOfWritePointers(), channels,
                    buffer.getNumSamples(), sideChannels > 0 ? inputs + channels : nullptr, sideChannels);
}

juce::AudioProcessorEditor* Processor::createEditor()
{
    return new juce::GenericAudioProcessorEditor (*this);
}

juce::AudioProcessorParameter* Processor::getBypassParameter() const
{
    return is_clap ? nullptr : parameters.bypass();
}

void Processor::getStateInformation (juce::MemoryBlock& destination)
{
    auto state = parameters.state.copyState().createXml();
    if (state != nullptr)
    {
        state->setAttribute ("stateVersion", 1);
        copyXmlToBinary (*state, destination);
    }
}

void Processor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto state = readState (data, sizeInBytes))
        parameters.state.replaceState (juce::ValueTree::fromXml (*state));
}

} // namespace converse

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new converse::Processor();
}
