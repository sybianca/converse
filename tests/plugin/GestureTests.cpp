// SPDX-License-Identifier: AGPL-3.0-only
#include "Processor.h"
#include "../ui/Gestures.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <juce_audio_processors/juce_audio_processors.h>

namespace
{
juce::RangedAudioParameter* getParameter (converse::Processor& processor, converse::params::Id id)
{
    return dynamic_cast<juce::RangedAudioParameter*> (
        processor.getParameters()[static_cast<int> (converse::params::index (id))]);
}

double physicalValue (converse::Processor& processor, converse::params::Id id)
{
    auto* p = getParameter (processor, id);
    return p->convertFrom0to1 (p->getValue());
}
}

TEST_CASE ("Gesture text accepts sync names case-insensitively and uses parameter order", "[plugin][ui][gesture]")
{
    juce::ScopedJuceInitialiser_GUI initialise;
    converse::Processor processor;
    converse::ui::Gestures gestures (processor);

    CHECK (gestures.enter (converse::params::Id::Time, "1/8."));
    CHECK (physicalValue (processor, converse::params::Id::TimeSync) == 13.0);
    CHECK (gestures.enter (converse::params::Id::MotionRate, "1/2T"));
    CHECK (physicalValue (processor, converse::params::Id::MotionSync) == 7.0);
}

TEST_CASE ("Drag switches between coarse and fine scale without a discontinuity", "[plugin][ui][gesture]")
{
    juce::ScopedJuceInitialiser_GUI initialise;
    converse::Processor processor;
    converse::ui::Gestures gestures (processor);

    gestures.begin (converse::params::Id::Drive);
    gestures.drag (18.0f, false);
    CHECK (physicalValue (processor, converse::params::Id::Drive) == Catch::Approx (40.0));
    gestures.drag (36.0f, true);
    CHECK (physicalValue (processor, converse::params::Id::Drive) == Catch::Approx (41.5));
    gestures.drag (54.0f, true);
    CHECK (physicalValue (processor, converse::params::Id::Drive) == Catch::Approx (43.0));
    gestures.end();
    REQUIRE (processor.undo());
    CHECK (physicalValue (processor, converse::params::Id::Drive) == Catch::Approx (30.0));
}

TEST_CASE ("Nudges within the debounce interval make one undo step", "[plugin][ui][gesture]")
{
    juce::ScopedJuceInitialiser_GUI initialise;
    converse::Processor processor;
    converse::ui::Gestures gestures (processor);
    gestures.nudge (converse::params::Id::Drive, 1, false);
    gestures.nudge (converse::params::Id::Drive, 1, false);
    CHECK (physicalValue (processor, converse::params::Id::Drive) == Catch::Approx (31.0));

    gestures.end();
    REQUIRE (processor.canUndo());
    REQUIRE (processor.undo());
    CHECK (physicalValue (processor, converse::params::Id::Drive) == Catch::Approx (30.0));
    CHECK_FALSE (processor.canUndo());
}

TEST_CASE ("Decimal comma entry leaves sync and invalid input preserves the value", "[plugin][gesture][R27]")
{
    juce::ScopedJuceInitialiser_GUI initialise;
    converse::Processor processor;
    converse::ui::Gestures gestures (processor);
    using converse::params::Id;
    REQUIRE (gestures.enter (Id::Time, "1/8."));
    REQUIRE (gestures.enter (Id::Time, "418,5"));
    CHECK (physicalValue (processor, Id::TimeSync) == 0);
    CHECK_FALSE (gestures.enter (Id::Time, "bad"));
    CHECK (physicalValue (processor, Id::Time) == Catch::Approx (418.5).margin (0.01));
    gestures.reset (Id::Time);
    CHECK (physicalValue (processor, Id::Time) == Catch::Approx (375).margin (0.01));
}
