// SPDX-License-Identifier: AGPL-3.0-only
#include "Processor.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <cstdint>
#include <random>
#include <vector>

namespace
{
juce::RangedAudioParameter* parameterWithId (juce::AudioProcessor& processor, const juce::String& id)
{
    for (auto* parameter : processor.getParameters())
        if (auto* withId = dynamic_cast<juce::RangedAudioParameter*> (parameter);
            withId != nullptr && withId->paramID == id)
            return withId;
    return nullptr;
}

void setNormalized (juce::AudioProcessor& processor, const juce::String& id, float value)
{
    auto* parameter = parameterWithId (processor, id);
    REQUIRE (parameter != nullptr);
    parameter->setValueNotifyingHost (value);
}

juce::MemoryBlock saveState (converse::Processor& processor)
{
    juce::MemoryBlock state;
    processor.getStateInformation (state);
    return state;
}

std::unique_ptr<juce::XmlElement> stateXml (const juce::MemoryBlock& state)
{
    return juce::AudioProcessor::getXmlFromBinary (state.getData(), static_cast<int> (state.getSize()));
}

std::vector<float> render (converse::Processor& processor)
{
    constexpr int blockSize = 128;
    constexpr int blocks = 800;
    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;
    std::vector<float> result;
    result.reserve (static_cast<std::size_t> (blocks * blockSize * 2));
    processor.prepareToPlay (48000.0, blockSize);
    for (int block = 0; block < blocks; ++block)
    {
        for (int sample = 0; sample < blockSize; ++sample)
        {
            const auto frame = block * blockSize + sample;
            const auto input = (frame % 91 == 0) ? 0.4f : 0.0f;
            buffer.setSample (0, sample, input);
            buffer.setSample (1, sample, -input * 0.7f);
        }
        processor.processBlock (buffer, midi);
        for (int channel = 0; channel < 2; ++channel)
            for (int sample = 0; sample < blockSize; ++sample)
                result.push_back (buffer.getSample (channel, sample));
    }
    return result;
}
}

TEST_CASE ("Session state round trips random physical parameter values and renders bit exactly", "[plugin][R26][state]")
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;
    converse::Processor source;
    converse::Processor restored;
    std::mt19937 random (0x31c0ffeeU);
    std::uniform_real_distribution<float> normalized (0.0f, 1.0f);

    for (auto* base : source.getParameters())
    {
        auto* parameter = dynamic_cast<juce::RangedAudioParameter*> (base);
        REQUIRE (parameter != nullptr);
        parameter->setValueNotifyingHost (normalized (random));
    }
    setNormalized (source, "bypass", 0.0f);
    setNormalized (source, "time_sync", 0.0f);
    source.setMixLocked (true);
    source.selectSlot (1);
    const auto saved = saveState (source);
    restored.setStateInformation (saved.getData(), static_cast<int> (saved.getSize()));

    for (auto* base : source.getParameters())
    {
        auto* expected = dynamic_cast<juce::RangedAudioParameter*> (base);
        REQUIRE (expected != nullptr);
        auto* actual = parameterWithId (restored, expected->paramID);
        REQUIRE (actual != nullptr);
        CHECK (actual->getValue() == expected->getValue());
    }
    CHECK (restored.activeSlot() == 1);
    CHECK (restored.mixLocked());
    CHECK (render (source) == render (restored));
}

TEST_CASE ("Session XML uses the versioned Converse root and real PARAM values", "[plugin][R26][state]")
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;
    converse::Processor processor;
    setNormalized (processor, "mix", 0.375f);
    const auto xml = stateXml (saveState (processor));

    REQUIRE (xml != nullptr);
    CHECK (xml->hasTagName ("Converse"));
    CHECK (xml->getIntAttribute ("stateVersion", 0) == 1);
    auto* mix = xml->getChildByAttribute ("id", "mix");
    REQUIRE (mix != nullptr);
    const auto* mixParameter = parameterWithId (processor, "mix");
    REQUIRE (mixParameter != nullptr);
    CHECK (mix->getDoubleAttribute ("value", -1.0) == Catch::Approx (mixParameter->getNormalisableRange().convertFrom0to1 (mixParameter->getValue())));
}

TEST_CASE ("Missing, out of range, unknown and future state data are handled safely", "[plugin][R26][state]")
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;
    converse::Processor processor;
    setNormalized (processor, "mix", 0.7f);

    juce::XmlElement partial ("Converse");
    partial.setAttribute ("stateVersion", 1);
    auto* mix = partial.createNewChildElement ("PARAM");
    mix->setAttribute ("id", "mix");
    mix->setAttribute ("value", 500.0);
    auto* unknown = partial.createNewChildElement ("PARAM");
    unknown->setAttribute ("id", "future_parameter");
    unknown->setAttribute ("value", 4.0);
    juce::MemoryBlock partialBinary;
    processor.copyXmlToBinary (partial, partialBinary);
    processor.setStateInformation (partialBinary.getData(), static_cast<int> (partialBinary.getSize()));

    auto* restoredMix = parameterWithId (processor, "mix");
    REQUIRE (restoredMix != nullptr);
    CHECK (restoredMix->getValue() == restoredMix->getNormalisableRange().convertTo0to1 (100.0f));
    auto* absentTime = parameterWithId (processor, "time");
    REQUIRE (absentTime != nullptr);
    CHECK (absentTime->getValue() == absentTime->getDefaultValue());

    setNormalized (processor, "mix", 0.21f);
    const auto beforeInvalid = saveState (processor);
    juce::XmlElement future ("Converse");
    future.setAttribute ("stateVersion", 2);
    auto* changed = future.createNewChildElement ("PARAM");
    changed->setAttribute ("id", "mix");
    changed->setAttribute ("value", 80.0);
    juce::MemoryBlock futureBinary;
    processor.copyXmlToBinary (future, futureBinary);
    processor.setStateInformation (futureBinary.getData(), static_cast<int> (futureBinary.getSize()));
    const auto afterInvalid = saveState (processor);
    CHECK (stateXml (afterInvalid)->toString() == stateXml (beforeInvalid)->toString());
}

TEST_CASE ("A and B keep independent gesture undo histories and preset mix locking", "[plugin][R26][state]")
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;
    converse::Processor processor;
    auto* mix = parameterWithId (processor, "mix");
    REQUIRE (mix != nullptr);

    processor.selectSlot (0);
    mix->beginChangeGesture();
    mix->setValueNotifyingHost (0.2f);
    mix->endChangeGesture();
    processor.selectSlot (1);
    mix->beginChangeGesture();
    mix->setValueNotifyingHost (0.8f);
    mix->endChangeGesture();
    REQUIRE (processor.undo());
    CHECK (mix->getValue() == Catch::Approx (0.2f));
    REQUIRE (processor.redo());
    CHECK (mix->getValue() == Catch::Approx (0.8f));
    processor.selectSlot (0);
    REQUIRE (processor.undo());
    CHECK (mix->getValue() == Catch::Approx (0.35f));
    REQUIRE (processor.redo());
    CHECK (mix->getValue() == Catch::Approx (0.2f));

    processor.setMixLocked (true);
    REQUIRE (processor.loadFactory (0));
    CHECK (processor.mixLocked());
    CHECK (mix->getValue() == Catch::Approx (0.2f));
}

TEST_CASE ("Both snapshots and names survive recall without history", "[plugin][R26]")
{
    juce::ScopedJuceInitialiser_GUI initialise;
    converse::Processor source, restored;
    REQUIRE (source.loadFactory (7));
    source.selectSlot (1);
    REQUIRE (source.loadFactory (1));
    source.setMixLocked (true);
    const auto saved = saveState (source);
    restored.setStateInformation (saved.getData(), static_cast<int> (saved.getSize()));
    CHECK (restored.activeSlot() == 1);
    CHECK (restored.presetName() == "Thin air");
    CHECK_FALSE (restored.canUndo());
    CHECK_FALSE (restored.canRedo());
    restored.selectSlot (0);
    CHECK (restored.presetName() == "Broken counter");
    CHECK_FALSE (restored.canUndo());
    source.selectSlot (0);
    CHECK (saveState (source) == saveState (restored));
}

TEST_CASE ("Malformed numbers and duplicate parameters cannot partially apply", "[plugin][R26]")
{
    juce::ScopedJuceInitialiser_GUI initialise;
    converse::Processor processor;
    REQUIRE (processor.loadFactory (5));
    const auto before = saveState (processor);
    for (const auto* bad : { "NaN", "inf", "42oops", "", "1e450" })
    {
        auto xml = stateXml (before);
        xml->getChildByAttribute ("id", "mix")->setAttribute ("value", 1);
        xml->getChildByAttribute ("id", "duck")->setAttribute ("value", bad);
        juce::MemoryBlock data;
        processor.copyXmlToBinary (*xml, data);
        processor.setStateInformation (data.getData(), static_cast<int> (data.getSize()));
        CHECK (saveState (processor) == before);
        CHECK (processor.canUndo());
    }
    auto xml = stateXml (before);
    xml->addChildElement (new juce::XmlElement (*xml->getChildByAttribute ("id", "mix")));
    juce::MemoryBlock data;
    processor.copyXmlToBinary (*xml, data);
    processor.setStateInformation (data.getData(), static_cast<int> (data.getSize()));
    CHECK (processor.canUndo());
    CHECK (saveState (processor) == before);
}

TEST_CASE ("Session recall preserves extension elements and exact random values", "[plugin][R26]")
{
    juce::ScopedJuceInitialiser_GUI initialise;
    converse::Processor source, restored;
    std::mt19937 random (76);
    std::uniform_real_distribution<float> unit (0.0f, 1.0f);
    for (int pass = 0; pass < 100; ++pass)
    {
        for (auto* p : source.getParameters())
            p->setValueNotifyingHost (unit (random));
        auto xml = stateXml (saveState (source));
        xml->createNewChildElement ("SEQUENCE")->setAttribute ("length", 17);
        juce::MemoryBlock data;
        source.copyXmlToBinary (*xml, data);
        restored.setStateInformation (data.getData(), static_cast<int> (data.getSize()));
        for (int i = 0; i < source.getParameters().size(); ++i)
        {
            INFO (source.getParameters()[i]->getName (64) << " pass " << pass);
            REQUIRE (source.getParameters()[i]->getValue() == restored.getParameters()[i]->getValue());
        }
        auto recalled = stateXml (saveState (restored));
        REQUIRE (recalled->getChildByName ("SEQUENCE") != nullptr);
        REQUIRE (recalled->getChildByName ("SEQUENCE")->getIntAttribute ("length") == 17);
    }
}

TEST_CASE ("Only completed edits enter the 100-step history", "[plugin][R26]")
{
    juce::ScopedJuceInitialiser_GUI initialise;
    converse::Processor processor;
    auto* mix = parameterWithId (processor, "mix");
    REQUIRE (mix != nullptr);
    mix->beginChangeGesture();
    mix->endChangeGesture();
    CHECK_FALSE (processor.canUndo());
    for (int i = 0; i < 101; ++i)
    {
        mix->beginChangeGesture();
        mix->setValueNotifyingHost (0.25f);
        mix->setValueNotifyingHost ((i % 2 == 0) ? 0.1f : 0.9f);
        mix->endChangeGesture();
    }
    for (int i = 0; i < 100; ++i)
        REQUIRE (processor.undo());
    CHECK_FALSE (processor.undo());
    CHECK (mix->getValue() == Catch::Approx (0.1f));
    REQUIRE (processor.canRedo());
    REQUIRE (processor.loadFactory (6));
    CHECK_FALSE (processor.canRedo());
}
