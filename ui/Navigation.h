// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <algorithm>
#include <iterator>
#include <vector>

#include "Labels.h"
#include "Panel.h"
#include "../plugin/Factory.h"

namespace converse::ui
{
inline bool sameControl (const Target& first, const Target& second)
{
    if (first.action != second.action || first.id != second.id)
        return false;
    if (first.action == Action::slot || first.action == Action::preset)
        return first.option == second.option;
    return true;
}

inline std::vector<Target> navigation (const Panel& panel)
{
    std::vector<Target> result;
    for (const auto& target : panel.targets)
    {
        if (target.action == Action::value || target.action == Action::meter || target.action == Action::none)
            continue;
        if (panel.browser && target.action != Action::browser && target.action != Action::preset
            && target.action != Action::load && target.action != Action::save)
            continue;

        if (target.action == Action::choice)
        {
            auto grouped = std::find_if (result.begin(), result.end(), [&target] (const Target& item)
            {
                return item.action == Action::choice && item.id == target.id;
            });
            if (grouped == result.end())
            {
                result.push_back (target);
                grouped = std::prev (result.end());
            }
            else
                grouped->bounds = grouped->bounds.getUnion (target.bounds);
            if (target.option == panel.choice (target.id))
                grouped->option = target.option;
            continue;
        }
        result.push_back (target);
    }
    std::stable_sort (result.begin(), result.end(), [] (const Target& first, const Target& second)
    {
        const bool firstHeader = first.bounds.getY() < 48.0f;
        const bool secondHeader = second.bounds.getY() < 48.0f;
        if (firstHeader != secondHeader) return firstHeader;
        if (firstHeader) return first.bounds.getX() < second.bounds.getX();
        return false;
    });
    return result;
}

inline juce::String accessibleName (const Target& target)
{
    if (target.action == Action::mixLock) return "Mix lock";
    if (target.action == Action::sync)
        return juce::String (labels::names[params::index (target.id)]) + " sync";
    if (target.id != Id::Count)
        return labels::names[params::index (target.id)];
    switch (target.action)
    {
        case Action::handle: return "First repeat";
        case Action::browser: return "Preset browser";
        case Action::settings: return "Zoom and bypass";
        case Action::previous: return "Previous preset";
        case Action::next: return "Next preset";
        case Action::undo: return "Undo";
        case Action::redo: return "Redo";
        case Action::slot: return "Snapshot " + juce::String (target.option == 0 ? "A" : "B");
        case Action::preset:
            if (target.option >= 0 && target.option < static_cast<int> (factoryPresets.size()))
                return juce::String (factoryPresets[static_cast<std::size_t> (target.option)].name.data());
            return "Factory preset";
        case Action::load: return "Load preset";
        case Action::save: return "Save preset";
        case Action::meter: return "Reduction";
        default: return "Control";
    }
}

inline juce::String accessibleValue (const Panel& panel, const Target& target)
{
    if (target.id != Id::Count)
    {
        if (target.action == Action::choice)
        {
            const auto& choices = params::info (target.id).choices;
            const auto selected = panel.choice (target.id);
            if (selected >= 0 && static_cast<std::size_t> (selected) < choices.size())
                return juce::String (choices[static_cast<std::size_t> (selected)].data());
        }
        if (target.action == Action::sync)
        {
            const auto syncId = target.id == Id::Time ? Id::TimeSync : Id::MotionSync;
            const auto selected = panel.choice (syncId);
            const auto& choices = params::info (syncId).choices;
            if (selected >= 0 && static_cast<std::size_t> (selected) < choices.size())
                return selected == 0 ? "Off" : "Synced to " + juce::String (choices[static_cast<std::size_t> (selected)].data());
        }
        if (target.action == Action::mixLock)
            return panel.locked ? "Locked" : "Unlocked";
        return panel.value (target.id);
    }

    switch (target.action)
    {
        case Action::browser: return (panel.browser ? juce::String ("Open") : juce::String ("Closed"))
                                    + " preset browser, " + panel.title;
        case Action::settings: return "Open settings";
        case Action::slot: return panel.slot == target.option ? "Selected" : "Not selected";
        case Action::preset: return panel.factoryIndex == target.option ? "Selected" : "Not selected";
        case Action::previous: return panel.title;
        case Action::next: return panel.title;
        case Action::undo: return panel.canUndo ? "Available" : "Unavailable";
        case Action::redo: return panel.canRedo ? "Available" : "Unavailable";
        case Action::handle: return "Time " + panel.value (Id::Time) + ", Feedback " + panel.value (Id::Feedback);
        case Action::meter:
        {
            const auto db = juce::roundToInt (panel.m.duckDb);
            return (db ? juce::String (db) + " dB reduction" : juce::String ("No reduction"));
        }
        case Action::load: return "Choose a preset file";
        case Action::save: return "Save the current settings";
        default: return {};
    }
}
} // namespace converse::ui
