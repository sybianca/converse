// SPDX-License-Identifier: AGPL-3.0-only
#include <juce_audio_processors_headless/juce_audio_processors_headless.h>

#include "ParamTable.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
constexpr double kSampleRate = 48000.0;
constexpr int kBlockSize = 128;
constexpr int kRenderSamples = 2 * static_cast<int> (kSampleRate);

void require (bool condition, const juce::String& message)
{
    if (! condition)
        throw std::runtime_error (message.toStdString());
}

juce::AudioPluginFormat& findFormat (juce::AudioPluginFormatManager& manager, const juce::String& name)
{
    for (auto* format : manager.getFormats())
        if (format->getName() == name)
            return *format;
    throw std::runtime_error ("JUCE format not available: " + name.toStdString());
}

std::unique_ptr<juce::AudioProcessor> createPlugin (juce::AudioPluginFormat& format,
                                                     const juce::String& pluginLocation)
{
    juce::OwnedArray<juce::PluginDescription> descriptions;
    format.findAllTypesForFile (descriptions, pluginLocation);
    require (descriptions.size() == 1,
             "Expected one Converse type from " + pluginLocation + ", found " + juce::String (descriptions.size()));
    juce::String error;
    auto plugin = format.createInstanceFromDescription (*descriptions[0], kSampleRate, kBlockSize, error);
    require (plugin != nullptr, "Could not instantiate " + pluginLocation + ": " + error);
    return plugin;
}

uint32_t nextRandom (uint32_t& state) noexcept
{
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

std::vector<float> captureParameters (juce::AudioProcessor& plugin)
{
    std::vector<float> values;
    values.reserve (static_cast<std::size_t> (plugin.getParameters().size()));
    for (auto* parameter : plugin.getParameters())
        values.push_back (parameter->getValue());
    return values;
}

void setDeterministicParameters (juce::AudioProcessor& plugin)
{
    uint32_t randomState = 0x31c0ffeeU;
    bool foundBypass = false;
    for (auto* parameter : plugin.getParameters())
    {
        if (parameter == plugin.getBypassParameter() || parameter->getName (64).containsIgnoreCase ("bypass"))
        {
            parameter->setValueNotifyingHost (0.0f);
            foundBypass = true;
        }
        else
        {
            const auto unit = static_cast<float> (nextRandom (randomState) & 0x00ffffffU) / 16777215.0f;
            // VST3 retains the raw edit until recall. Send representable values,
            // including integer semitones, to compare the controller bit for bit.
            const auto& table = converse::params::kAll;
            const auto info = std::find_if (table.begin(), table.end(), [parameter] (const auto& entry)
                { return parameter->getName (64) == entry.name.data(); });
            require (info != table.end(), "Unknown host parameter " + parameter->getName (64));
            const auto real = static_cast<float> (converse::params::fromNormalized (*info, 0.08f + 0.84f * unit));
            const auto v = static_cast<float> (converse::params::toNormalized (*info, real));
            parameter->setValueNotifyingHost (v);
        }
    }
    require (foundBypass, "Converse host bypass parameter is missing");
}

std::vector<float> renderTwoSeconds (juce::AudioProcessor& plugin)
{
    require (plugin.getMainBusNumInputChannels() == 2 && plugin.getTotalNumOutputChannels() == 2,
             "Converse did not expose a stereo main bus");
    plugin.prepareToPlay (kSampleRate, kBlockSize);
    plugin.reset();
    juce::MidiBuffer midi;
    std::vector<float> rendered;
    rendered.reserve (kRenderSamples * 2);
    juce::AudioBuffer<float> buffer (plugin.getTotalNumInputChannels(), kBlockSize);
    buffer.clear();

    for (int blockStart = 0; blockStart < kRenderSamples; blockStart += kBlockSize)
    {
        for (int sample = 0; sample < kBlockSize; ++sample)
        {
            const auto frame = blockStart + sample;
            const auto phase = 2.0 * juce::MathConstants<double>::pi * 331.0 * frame / kSampleRate;
            const auto value = static_cast<float> (0.28 * std::sin (phase));
            buffer.setSample (0, sample, value);
            buffer.setSample (1, sample, -0.7f * value);
        }
        plugin.processBlock (buffer, midi);
        for (int sample = 0; sample < kBlockSize; ++sample)
        {
            rendered.push_back (buffer.getSample (0, sample));
            rendered.push_back (buffer.getSample (1, sample));
        }
    }
    plugin.releaseResources();
    return rendered;
}

void exercisePlugin (juce::AudioPluginFormat& format, const juce::String& pluginLocation)
{
    auto first = createPlugin (format, pluginLocation);
    setDeterministicParameters (*first);
    // Let the host deliver queued automation to the VST3 component.
    renderTwoSeconds (*first);
    const auto expectedParameters = captureParameters (*first);
    juce::MemoryBlock state;
    first->getStateInformation (state);
    require (state.getSize() > 0, "Converse saved an empty state");

    auto restored = createPlugin (format, pluginLocation);
    restored->setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    const auto actualParameters = captureParameters (*restored);
    require (actualParameters.size() == expectedParameters.size(), "Restored parameter count changed");
    for (std::size_t i = 0; i < expectedParameters.size(); ++i)
        if (actualParameters[i] != expectedParameters[i])
            std::cerr << first->getParameters()[static_cast<int>(i)]->getName (64) << " " << std::hexfloat << expectedParameters[i] << " vs " << actualParameters[i] << "\n";
    require (actualParameters == expectedParameters, "Host parameter mismatch");

    if (auto* bypass = restored->getBypassParameter())
        require (bypass->getValue() == 0.0f, "Bypass did not restore to off");

    auto invalidState = state;
    static_cast<uint8_t*> (invalidState.getData())[0] ^= 0xffU;
    restored->setStateInformation (invalidState.getData(), static_cast<int> (invalidState.getSize()));
    const auto afterInvalidState = captureParameters (*restored);
    require (afterInvalidState == expectedParameters, "Corrupt host state modified plugin parameters");

    const auto firstRender = renderTwoSeconds (*first);
    const auto restoredRender = renderTwoSeconds (*restored);
    require (std::any_of (firstRender.begin(), firstRender.end(), [] (float sample) { return std::abs (sample) > 1.0e-8f; }),
             "Rendered output was silent");
    require (firstRender == restoredRender, "Restored instance did not render bit-identically");
    std::cout << format.getName() << " session, parameters, corrupt-state and 2 s render passed: "
              << pluginLocation << '\n';
}
} // namespace

int main (int argc, char** argv)
{
    try
    {
        const bool vstOnly = argc == 3 && std::string (argv[2]) == "--vst3-only";
        require (argc == 2 || vstOnly, "Usage: converse_session_host <Converse.vst3> [--vst3-only]");
        juce::ScopedJuceInitialiser_GUI initialise;
        juce::AudioPluginFormatManager manager;
        juce::addHeadlessDefaultFormatsToManager (manager);
        auto& vst3 = findFormat (manager, "VST3");
        exercisePlugin (vst3, argv[1]);
       #if JUCE_MAC
        if (! vstOnly)
            exercisePlugin (findFormat (manager, "AudioUnit"), "AudioUnit:Effects/aufx,Cnvs,Cnfp");
       #endif
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Session host check failed: " << error.what() << '\n';
        return 1;
    }
}
