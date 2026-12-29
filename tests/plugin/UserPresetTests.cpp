// SPDX-License-Identifier: AGPL-3.0-only
#include "Processor.h"

#include <catch2/catch_test_macros.hpp>

#include <juce_audio_processors/juce_audio_processors.h>

#include <catch2/catch_approx.hpp>

namespace
{
juce::RangedAudioParameter* parameterWithId (juce::AudioProcessor& processor,
                                                       const juce::String& id)
{
    for (auto* parameter : processor.getParameters())
        if (auto* withId = dynamic_cast<juce::RangedAudioParameter*> (parameter);
            withId != nullptr && withId->paramID == id)
            return withId;
    return nullptr;
}

void setPhysical (juce::AudioProcessor& processor, const juce::String& id, float value)
{
    auto* parameter = parameterWithId (processor, id);
    REQUIRE (parameter != nullptr);
    parameter->setValueNotifyingHost (
        parameter->getNormalisableRange().convertTo0to1 (value));
}

float physicalValue (juce::AudioProcessor& processor, const juce::String& id)
{
    auto* parameter = parameterWithId (processor, id);
    REQUIRE (parameter != nullptr);
    return parameter->getNormalisableRange().convertFrom0to1 (parameter->getValue());
}

juce::File prepareTestDirectory()
{
    const juce::File directory (CONVERSE_TEST_TMP_DIR);
    REQUIRE (directory.isDirectory());
    return directory;
}
} // namespace

TEST_CASE ("User presets save and restore state while respecting Mix lock and Bypass", "[plugin][preset]")
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;
    const auto directory = prepareTestDirectory();
    const auto file = directory.getChildFile ("Ducking check.converse");

    converse::Processor source;
    REQUIRE (source.loadFactory (0));
    setPhysical (source, "mix", 72.0f);
    setPhysical (source, "duck_dry", 28.0f);
    setPhysical (source, "duck", 64.0f);
    setPhysical (source, "bypass", 1.0f);
    const auto expectedName = file.getFileNameWithoutExtension();
    REQUIRE (source.savePreset (file));

    converse::Processor restored;
    setPhysical (restored, "bypass", 0.0f);
    REQUIRE (restored.loadPreset (file));
    CHECK (physicalValue (restored, "duck_dry") == Catch::Approx (28.0f));
    CHECK (physicalValue (restored, "duck") == Catch::Approx (64.0f));
    CHECK (physicalValue (restored, "bypass") == Catch::Approx (0.0f));
    CHECK (restored.presetName() == expectedName);

    restored.setMixLocked (true);
    setPhysical (restored, "mix", 19.0f);
    REQUIRE (restored.loadPreset (file));
    CHECK (physicalValue (restored, "mix") == Catch::Approx (19.0f));
    CHECK (physicalValue (restored, "duck_dry") == Catch::Approx (28.0f));
    CHECK (physicalValue (restored, "duck") == Catch::Approx (64.0f));
    CHECK (restored.mixLocked());
}

TEST_CASE ("Invalid user preset XML is rejected without changing the session", "[plugin][preset][state]")
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;
    const auto directory = prepareTestDirectory();
    const auto file = directory.getChildFile ("broken.converse");
    REQUIRE (file.replaceWithText ("<Converse stateVersion=\"1\"><PARAM"));

    converse::Processor processor;
    REQUIRE (processor.loadFactory (2));
    const auto beforeMix = physicalValue (processor, "mix");
    const auto beforeName = processor.presetName();
    CHECK_FALSE (processor.loadPreset (file));
    CHECK (physicalValue (processor, "mix") == beforeMix);
    CHECK (processor.presetName() == beforeName);
}
