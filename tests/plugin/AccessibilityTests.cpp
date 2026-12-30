// SPDX-License-Identifier: AGPL-3.0-only
#include "Processor.h"
#include "../../ui/Navigation.h"

#include <catch2/catch_test_macros.hpp>

#include <juce_graphics/juce_graphics.h>

#include <array>
#include <utility>
#include <vector>

namespace
{
using converse::params::Id;
using converse::ui::Action;
using converse::ui::Panel;
using converse::ui::Target;

Panel makePanel (int motion = 0, bool browser = false)
{
    Panel panel;
    for (std::size_t i = 0; i < converse::params::kCount; ++i)
    {
        const auto id = static_cast<Id> (i);
        panel.m.values[i] = converse::params::info (id).def;
    }
    panel.m.values[converse::params::index (Id::MotionType)] = motion;
    panel.browser = browser;
    juce::Image image (juce::Image::ARGB, 1000, 752, true);
    juce::Graphics graphics (image);
    panel.paint (graphics);
    return panel;
}

bool contains (const std::vector<Target>& targets, Action action, Id id = Id::Count, int option = 0)
{
    for (const auto& target : targets)
        if (target.action == action && target.id == id
            && ((action != Action::slot && action != Action::preset) || target.option == option)) return true;
    return false;
}

std::size_t count (const std::vector<Target>& targets, Action action)
{
    std::size_t result = 0;
    for (const auto& target : targets)
        if (target.action == action) ++result;
    return result;
}

void checkUniqueAndNamed (const Panel& panel, const std::vector<Target>& targets, bool expectTimeDial = true)
{
    for (std::size_t i = 0; i < targets.size(); ++i)
    {
        CHECK (converse::ui::accessibleName (targets[i]).isNotEmpty());
        for (std::size_t j = i + 1; j < targets.size(); ++j)
            CHECK_FALSE (converse::ui::sameControl (targets[i], targets[j]));
    }
    if (expectTimeDial)
    {
        const Target timeDial { Action::dial, Id::Time, 0, {} };
        REQUIRE (contains (targets, Action::dial, Id::Time));
        CHECK (converse::ui::accessibleValue (panel, timeDial) == panel.value (Id::Time));
    }
}

void checkCoverage (const Panel& panel, const std::vector<Target>& targets, bool browserOpen = false)
{
    for (const auto& raw : panel.targets)
    {
        if (raw.action == Action::value || raw.action == Action::meter) continue;
        if (browserOpen && raw.action != Action::browser && raw.action != Action::preset
            && raw.action != Action::load && raw.action != Action::save) continue;
        bool found = false;
        for (const auto& item : targets)
            if (converse::ui::sameControl (raw, item)) { found = true; break; }
        INFO ("Missing navigation target: action=" << static_cast<int> (raw.action)
              << " id=" << static_cast<int> (raw.id) << " option=" << raw.option);
        CHECK (found);
    }
    CHECK_FALSE (contains (targets, Action::value));
    CHECK_FALSE (contains (targets, Action::meter));
    CHECK (contains (targets, Action::handle) == ! browserOpen);
}
}

TEST_CASE ("Navigation exposes one stable target for every control group", "[plugin][CNVS42][accessibility]")
{
    juce::ScopedJuceInitialiser_GUI gui;
    for (int motion = 0; motion < 5; ++motion)
    {
        DYNAMIC_SECTION ("Motion type " << motion)
        {
            const auto panel = makePanel (motion);
            const auto targets = converse::ui::navigation (panel);
            checkUniqueAndNamed (panel, targets);
            checkCoverage (panel, targets);

            CHECK (count (targets, Action::choice) == 6);
            CHECK (count (targets, Action::meter) == 0);
            CHECK (count (targets, Action::value) == 0);
            CHECK (contains (targets, Action::choice, Id::Mode));
            CHECK (contains (targets, Action::choice, Id::Stereo));
            CHECK (contains (targets, Action::choice, Id::MotionType));
            CHECK (contains (targets, Action::choice, Id::MotionPlace));
            CHECK (contains (targets, Action::choice, Id::FilterType));
            CHECK (contains (targets, Action::choice, Id::DuckSource));
            const Target motionChoice { Action::choice, Id::MotionType, motion, {} };
            CHECK (converse::ui::accessibleValue (panel, motionChoice)
                   == juce::String (converse::params::kMotionNames[static_cast<std::size_t> (motion)].data()));
            const Target modeChoiceA { Action::choice, Id::Mode, 0, { 0, 0, 1, 1 } };
            const Target modeChoiceB { Action::choice, Id::Mode, 4, { 8, 8, 1, 1 } };
            CHECK (converse::ui::sameControl (modeChoiceA, modeChoiceB));
            if (motion == 4) CHECK (contains (targets, Action::dial, Id::PitchFine));
            else CHECK (contains (targets, Action::dial, Id::MotionRate));
        }
    }
}

TEST_CASE ("Navigation distinguishes preset and slot options and covers the open browser", "[plugin][CNVS42][accessibility]")
{
    juce::ScopedJuceInitialiser_GUI gui;
    const auto closedPanel = makePanel();
    const auto closed = converse::ui::navigation (closedPanel);
    CHECK (count (closed, Action::preset) == 0);
    CHECK (count (closed, Action::load) == 0);
    CHECK (count (closed, Action::save) == 0);
    CHECK (count (closed, Action::browser) == 1);

    const auto openPanel = makePanel (0, true);
    const auto open = converse::ui::navigation (openPanel);
    checkUniqueAndNamed (openPanel, open, false);
    checkCoverage (openPanel, open, true);
    CHECK (count (open, Action::browser) == 1);
    CHECK (count (open, Action::preset) == 10);
    CHECK (count (open, Action::load) == 1);
    CHECK (count (open, Action::save) == 1);
    CHECK (open.size() == 13);
    for (const auto& target : open)
        CHECK ((target.action == Action::browser || target.action == Action::preset
                || target.action == Action::load || target.action == Action::save));

    const Target slotA { Action::slot, Id::Count, 0, { 1, 2, 3, 4 } };
    const Target slotB { Action::slot, Id::Count, 1, { 90, 80, 7, 6 } };
    const Target slotAElsewhere { Action::slot, Id::Count, 0, { 400, 200, 3, 4 } };
    const Target presetOne { Action::preset, Id::Count, 1, {} };
    const Target presetTwo { Action::preset, Id::Count, 2, {} };
    const Target dialOne { Action::dial, Id::Time, 3, { 1, 2, 3, 4 } };
    const Target dialTwo { Action::dial, Id::Time, 9, { 90, 80, 7, 6 } };
    CHECK_FALSE (converse::ui::sameControl (slotA, slotB));
    CHECK (converse::ui::sameControl (slotA, slotAElsewhere));
    CHECK_FALSE (converse::ui::sameControl (presetOne, presetTwo));
    CHECK (converse::ui::sameControl (dialOne, dialTwo));

    for (int i = 0; i < 10; ++i)
        CHECK (contains (open, Action::preset, Id::Count, i));
}

#if JUCE_MAC
TEST_CASE ("The native editor exposes adjustable and actionable accessibility children", "[plugin][CNVS42]")
{
    juce::ScopedJuceInitialiser_GUI gui;
    converse::Processor processor;
    std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
    editor->addToDesktop (juce::ComponentPeer::windowIsTemporary);
    editor->setVisible (true);
    const auto draw = [&] { REQUIRE_FALSE (editor->createComponentSnapshot (editor->getLocalBounds()).isNull()); };
    const auto find = [&] (const juce::String& title) -> juce::AccessibilityHandler*
    {
        for (auto* child : editor->getChildren())
            if (child->isVisible() && child->getTitle() == title)
                return child->getAccessibilityHandler();
        return nullptr;
    };
    using Type = juce::AccessibilityActionType;
    using Role = juce::AccessibilityRole;
    draw();
    REQUIRE (editor->isFocusContainer());
    auto* time = find ("Time");
    REQUIRE (time != nullptr);
    CHECK (time->getRole() == Role::slider);
    const auto children = editor->getAccessibilityHandler()->getChildren();
    CHECK (std::find (children.begin(), children.end(), time) != children.end());
    const auto tab = editor->createKeyboardFocusTraverser();
    REQUIRE (tab != nullptr);
    const auto stops = tab->getAllComponents (editor.get());
    REQUIRE_FALSE (stops.empty());
    CHECK (stops.front()->getTitle() == "Zoom and bypass");
    for (std::size_t i = 1; i < stops.size(); ++i)
    {
        CHECK (tab->getNextComponent (stops[i-1]) == stops[i]);
        CHECK (tab->getPreviousComponent (stops[i]) == stops[i-1]);
    }
    REQUIRE (time->getActions().invoke (Type::press));
    auto* entry = dynamic_cast<juce::TextEditor*> (editor->findChildWithID ("numericEntry"));
    REQUIRE (entry != nullptr);
    CHECK (entry->isVisible());
    CHECK (entry->getTitle() == "Time value");
    entry->setText ("418,5");
    entry->onReturnKey();
    draw();
    CHECK_FALSE (entry->isVisible());
    CHECK (time->getComponent().hasKeyboardFocus (false));
    CHECK (time->getValueInterface()->getCurrentValueAsString().contains ("419"));
    REQUIRE (editor->keyPressed (juce::KeyPress (juce::KeyPress::backspaceKey)));
    draw();
    auto* value = time->getValueInterface();
    REQUIRE (value != nullptr);
    CHECK (value->getCurrentValueAsString().contains ("375"));
    REQUIRE (value->getRange().isValid());
    value->setValue (value->getCurrentValue() + value->getRange().getInterval());
    draw();
    CHECK (value->getCurrentValueAsString() != "375 ms");
    value->setValueAsString ("1/8.");
    draw();
    CHECK (value->getCurrentValueAsString().contains ("1/8."));
    REQUIRE (find ("Time sync") != nullptr);
    CHECK (find ("Time sync")->getCurrentState().isChecked());
    REQUIRE (find ("Time sync")->getActions().invoke (Type::toggle));
    draw();
    CHECK_FALSE (find ("Time sync")->getCurrentState().isChecked());
    REQUIRE (find ("Mix lock") != nullptr);
    REQUIRE (find ("Mix lock")->getActions().invoke (Type::toggle));
    draw();
    CHECK (processor.mixLocked());
    REQUIRE (find ("Motion") != nullptr);
    find ("Motion")->getValueInterface()->setValue (4);
    draw();
    CHECK (find ("Rate") == nullptr);
    CHECK (find ("Semitones") != nullptr);
    REQUIRE (find ("Preset browser") != nullptr);
    REQUIRE (find ("Preset browser")->getActions().invoke (Type::press));
    draw();
    CHECK (find ("Time") == nullptr);
    REQUIRE (find ("Plain reply") != nullptr);
    REQUIRE (find ("Plain reply")->getActions().invoke (Type::press));
    draw();
    CHECK (find ("Time") == time);
    CHECK (find ("Preset browser")->getComponent().hasKeyboardFocus (false));
    REQUIRE (editor->keyPressed (juce::KeyPress (juce::KeyPress::returnKey)));
    draw();
    REQUIRE (find ("Plain reply") != nullptr);
    find ("Plain reply")->getComponent().grabKeyboardFocus();
    REQUIRE (editor->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)));
    draw();
    CHECK (find ("Preset browser")->getComponent().hasKeyboardFocus (false));
    CHECK (find ("Plain reply") == nullptr);
    CHECK (processor.presetName() == "Plain reply");
    REQUIRE (find ("Reduction") != nullptr);
    CHECK (find ("Reduction")->getValueInterface()->isReadOnly());
}
#endif
