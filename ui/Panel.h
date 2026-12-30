// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "Design.h"

namespace converse::ui
{
using Id = params::Id;
using Rect = juce::Rectangle<float>;
enum class Action { none, dial, value, choice, sync, mixLock, handle, browser, previous, next,
                    undo, redo, slot, preset, load, save, meter, bypass, settings };
struct Target
{
    Action action = Action::none;
    Id id = Id::Count;
    int option = 0;
    Rect bounds;
    bool operator== (const Target&) const = default;
};

struct Panel
{
    Model m;
    int lastMotion = 1, factoryIndex = 4, slot = 0;
    bool modified = false, browser = false, locked = false, canUndo = false, canRedo = false;
    double frozen = 0;
    juce::String title;
    Target hot, focus;
    std::vector<Target> targets;
    void paint (juce::Graphics&);
    Target hit (juce::Point<float>) const;
    juce::String value (Id) const;
    int choice (Id id) const { return static_cast<int> (m.get (id)); }
    void add (Rect r, Action action, Id id = Id::Count, int option = 0)
    {
        targets.push_back ({ action, id, option, r });
    }
private:
    void knob (juce::Graphics&, Id, float x, float y, float width, bool big = false, bool dim = false);
    void segment (juce::Graphics&, Id, Rect, bool dim = false);
    void header (juce::Graphics&);
    void modes (juce::Graphics&);
    void presets (juce::Graphics&);
    void help (juce::Graphics&);
};
}
