// SPDX-License-Identifier: AGPL-3.0-only
#include "Processor.h"

#include <catch2/catch_test_macros.hpp>

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <cmath>
#include <numbers>
#include "AudioThread.h"

namespace
{
constexpr std::array<const char*, 33> kParameterIds {
    "mode", "time", "time_sync", "feedback", "mix", "drive", "wear", "wobble",
    "low_cut", "high_cut", "stereo", "width", "output", "motion_type", "motion_place",
    "motion_rate", "motion_sync", "phaser_depth", "phaser_res", "filter_type", "filter_freq",
    "filter_res", "shift_hz", "shift_depth", "pitch_semi", "pitch_fine", "pitch_grain",
    "duck", "duck_dry", "duck_source", "duck_threshold", "duck_release", "bypass"
};

juce::AudioProcessorParameterWithID* parameterWithId (juce::AudioProcessor& processor, const char* id)
{
    for (auto* parameter : processor.getParameters())
        if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (parameter);
            withId != nullptr && withId->paramID == id)
            return withId;
    return nullptr;
}

void setParameter (juce::AudioProcessor& processor, const char* id, float normalizedValue)
{
    auto* parameter = parameterWithId (processor, id);
    REQUIRE (parameter != nullptr);
    parameter->setValueNotifyingHost (normalizedValue);
}

double renderDryPower (converse::Processor& processor, int sideChannels, bool rightOnly = false)
{
    constexpr int kBlockSize = 128;
    constexpr int kBlocks = 375; // 1 second at 48 kHz
    const int channelCount = 2 + sideChannels;
    juce::AudioBuffer<float> buffer (channelCount, kBlockSize);
    juce::MidiBuffer midi;
    double sum = 0.0;
    std::size_t measured = 0;

    for (int block = 0; block < kBlocks; ++block)
    {
        for (int sample = 0; sample < kBlockSize; ++sample)
        {
            const auto frame = block * kBlockSize + sample;
            const auto phase = 2.0 * std::numbers::pi * 500.0 * static_cast<double> (frame) / 48000.0;
            const float main = static_cast<float> (0.25 * std::sin (phase));
            buffer.setSample (0, sample, main);
            buffer.setSample (1, sample, -main);
            if (sideChannels > 0)
                buffer.setSample (2, sample, rightOnly ? 0.0f : static_cast<float> (0.5 * std::sin (phase)));
            if (sideChannels > 1)
                buffer.setSample (3, sample, static_cast<float> (0.5 * std::sin (phase)));
        }

        {
            converse::tools::AudioThread audioThread;
            processor.processBlock (buffer, midi);
        }
        if (block >= 187) // Measure after the detector has responded.
            for (int channel = 0; channel < 2; ++channel)
                for (int sample = 0; sample < kBlockSize; ++sample)
                {
                    const double value = buffer.getSample (channel, sample);
                    sum += value * value;
                    ++measured;
                }
    }
    return sum / static_cast<double> (measured);
}
}

TEST_CASE ("Processor exposes the stable host parameter identities", "[plugin][processor]")
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;
    converse::Processor processor;

    REQUIRE (static_cast<std::size_t> (processor.getParameters().size()) == kParameterIds.size());
    for (const auto* expectedId : kParameterIds)
    {
        INFO ("Missing parameter ID: " << expectedId);
        REQUIRE (parameterWithId (processor, expectedId) != nullptr);
    }
    for (int i = 0; i < processor.getParameters().size(); ++i)
    {
        const auto* parameter = dynamic_cast<const juce::AudioProcessorParameterWithID*> (processor.getParameters()[i]);
        REQUIRE (parameter != nullptr);
        CHECK (parameter->paramID == kParameterIds[static_cast<std::size_t> (i)]);
    }
}

TEST_CASE ("Processor declares stereo main input and output buses", "[plugin][processor][buses]")
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;
    converse::Processor processor;

    REQUIRE (processor.getBusCount (true) == 2);
    REQUIRE (processor.getBusCount (false) == 1);
    REQUIRE (processor.getBus (true, 0)->getCurrentLayout() == juce::AudioChannelSet::stereo());
    REQUIRE (processor.getBus (true, 1)->getCurrentLayout() == juce::AudioChannelSet::disabled());
    REQUIRE (processor.getBus (false, 0)->getCurrentLayout() == juce::AudioChannelSet::stereo());
}

TEST_CASE ("Dry ducking follows an active sidechain and ignores an absent bus", "[plugin][processor][sidechain]")
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;
    converse::Processor processor;
    setParameter (processor, "mix", 0.0f);
    setParameter (processor, "duck", 0.0f);
    setParameter (processor, "duck_dry", 1.0f);
    setParameter (processor, "duck_source", 1.0f);
    processor.prepareToPlay (48000.0, 128);

    const double absentPower = renderDryPower (processor, 0);
    auto layout = processor.getBusesLayout();
    layout.inputBuses.set (1, juce::AudioChannelSet::mono());
    REQUIRE (processor.setBusesLayout (layout));
    const double monoPower = renderDryPower (processor, 1);
    layout.inputBuses.set (1, juce::AudioChannelSet::stereo());
    REQUIRE (processor.setBusesLayout (layout));
    processor.reset();
    const double stereoPower = renderDryPower (processor, 2, true);

    REQUIRE (absentPower > 0.01);
    CHECK (monoPower < absentPower * 0.01);
    CHECK (stereoPower < absentPower * 0.01);
    processor.releaseResources();
}

TEST_CASE ("Processor exposes host bypass and reports zero latency", "[plugin][processor]")
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;
    converse::Processor processor;

    REQUIRE (processor.getBypassParameter() != nullptr);
    const auto* bypass = dynamic_cast<const juce::AudioProcessorParameterWithID*> (processor.getBypassParameter());
    REQUIRE (bypass != nullptr);
    REQUIRE (bypass->paramID == "bypass");
    REQUIRE (processor.getLatencySamples() == 0);
}

TEST_CASE ("CLAP leaves host bypass independent and still bypasses the echo in mono", "[plugin][R01]")
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;
    converse::Processor processor;
    processor.is_clap = true;
    REQUIRE (processor.getBypassParameter() == nullptr);
    auto layout = processor.getBusesLayout();
    layout.inputBuses.set (0, juce::AudioChannelSet::mono());
    REQUIRE_FALSE (processor.isBusesLayoutSupported (layout));
    layout.outputBuses.set (0, juce::AudioChannelSet::mono());
    REQUIRE (processor.setBusesLayout (layout));
    setParameter (processor, "mix", 1.0f);
    setParameter (processor, "bypass", 1.0f);
    processor.prepareToPlay (48000.0, 128);
    juce::AudioBuffer<float> audio (1, 128);
    audio.clear();
    audio.setSample (0, 17, -0.5f);
    juce::MidiBuffer midi;
    processor.processBlock (audio, midi);
    for (int i = 0; i < audio.getNumSamples(); ++i)
        CHECK (audio.getSample (0, i) == (i == 17 ? -0.5f : 0.0f));
}

TEST_CASE ("An invalid state leaves host parameters untouched", "[plugin][state]")
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;
    converse::Processor processor;
    setParameter (processor, "mix", 0.25f);
    juce::MemoryBlock saved;
    processor.getStateInformation (saved);
    setParameter (processor, "mix", 0.75f);
    processor.setStateInformation ("bad", 3);
    CHECK (parameterWithId (processor, "mix")->getValue() == 0.75f);
    processor.setStateInformation (saved.getData(), static_cast<int> (saved.getSize()));
    CHECK (parameterWithId (processor, "mix")->getValue() == 0.25f);
}
