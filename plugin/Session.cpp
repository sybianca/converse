// SPDX-License-Identifier: AGPL-3.0-only
#include "Processor.h"
#include "Factory.h"

namespace converse
{
namespace
{
constexpr auto kMix = params::index (params::Id::Mix);
constexpr auto kBypass = params::index (params::Id::Bypass);
constexpr std::size_t kMaxSteps = 100;

void writeValues (juce::XmlElement& xml, const Values& values, const juce::String& name)
{
    xml.setAttribute ("preset", name);
    for (std::size_t i = 0; i < values.size(); ++i)
    {
        auto* child = xml.createNewChildElement ("PARAM");
        child->setAttribute ("id", params::kAll[i].id.data());
        child->setAttribute ("value", static_cast<double> (values[i]));
    }
}
}

Processor::Patch Processor::capture() const
{
    Patch current;
    current.name = slots[active].patch.name;
    for (std::size_t i = 0; i < current.values.size(); ++i)
    {
        auto& param = *static_cast<juce::RangedAudioParameter*> (getParameters()[static_cast<int> (i)]);
        current.values[i] = param.convertFrom0to1 (param.getValue());
    }
    return current;
}

void Processor::applyPatch (const Patch& patch, bool notify)
{
    juce::ScopedValueSetter<bool> guard (applying, true);
    slots[active].patch = patch;
    for (std::size_t i = 0; i < patch.values.size(); ++i)
    {
        auto& param = *static_cast<juce::RangedAudioParameter*> (getParameters()[static_cast<int> (i)]);
        const auto value = param.convertTo0to1 (patch.values[i]);
        if (value == param.getValue())
            continue;
        if (notify)
            param.beginChangeGesture();
        param.setValueNotifyingHost (value);
        if (notify)
            param.endChangeGesture();
    }
}

void Processor::record (const Patch& before)
{
    if (before == capture())
        return;
    auto& slot = slots[active];
    if (slot.undo.size() == kMaxSteps)
        slot.undo.pop_front();
    slot.undo.push_back (before);
    slot.redo.clear();
}

void Processor::parameterGestureChanged (int, bool beginning)
{
    if (! juce::MessageManager::existsAndIsCurrentThread())
        return;
    const juce::ScopedLock guard (sessionLock);
    if (applying)
        return;
    if (beginning)
        gesture = capture();
    else if (gesture)
    {
        record (*gesture);
        gesture.reset();
    }
}

bool Processor::step (bool forward)
{
    const juce::ScopedLock guard (sessionLock);
    auto& slot = slots[active];
    auto& from = forward ? slot.redo : slot.undo;
    auto& to = forward ? slot.undo : slot.redo;
    if (from.empty() || gesture)
        return false;
    to.push_back (capture());
    auto patch = from.back();
    from.pop_back();
    applyPatch (patch, true);
    return true;
}

bool Processor::undo() { return step (false); }
bool Processor::redo() { return step (true); }
bool Processor::canUndo() const { const juce::ScopedLock guard (sessionLock); return ! slots[active].undo.empty(); }
bool Processor::canRedo() const { const juce::ScopedLock guard (sessionLock); return ! slots[active].redo.empty(); }
int Processor::activeSlot() const { const juce::ScopedLock guard (sessionLock); return static_cast<int> (active); }
bool Processor::mixLocked() const { const juce::ScopedLock guard (sessionLock); return locked; }
juce::String Processor::presetName() const { const juce::ScopedLock guard (sessionLock); return slots[active].patch.name; }

void Processor::setMixLocked (bool value)
{
    {
        const juce::ScopedLock guard (sessionLock);
        locked = value;
    }
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}

void Processor::selectSlot (int index)
{
    {
        const juce::ScopedLock guard (sessionLock);
        if (index < 0 || index > 1 || index == static_cast<int> (active) || gesture)
            return;
        slots[active].patch = capture();
        if (! hasB)
            slots[1].patch = slots[0].patch;
        hasB = true;
        active = static_cast<std::size_t> (index);
        applyPatch (slots[active].patch, true);
    }
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}

bool Processor::recall (Patch next)
{
    {
        const juce::ScopedLock guard (sessionLock);
        if (gesture)
            return false;
        const auto before = capture();
        next.values[kBypass] = before.values[kBypass];
        if (locked)
            next.values[kMix] = before.values[kMix];
        applyPatch (next, true);
        record (before);
    }
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
    return true;
}

bool Processor::loadFactory (int index)
{
    if (index < 0 || static_cast<std::size_t> (index) >= factoryPresets.size())
        return false;
    const auto& preset = factoryPresets[static_cast<std::size_t> (index)];
    return recall ({ preset.values, juce::String (preset.name.data(), preset.name.size()) });
}

juce::File Processor::presetDirectory()
{
    auto folder = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                      .getChildFile ("Converse").getChildFile ("Presets");
    folder.createDirectory();
    return folder;
}

bool Processor::savePreset (const juce::File& file)
{
    if (! file.hasFileExtension ("converse"))
        return false;
    Patch patch;
    {
        const juce::ScopedLock guard (sessionLock);
        patch = capture();
    }
    patch.name = file.getFileNameWithoutExtension();
    juce::XmlElement xml ("Converse");
    xml.setAttribute ("stateVersion", 1);
    writeValues (xml, patch.values, patch.name);
    if (! xml.writeTo (file))
        return false;
    {
        const juce::ScopedLock guard (sessionLock);
        if (capture().values == patch.values)
            slots[active].patch.name = patch.name;
    }
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
    return true;
}

bool Processor::loadPreset (const juce::File& file)
{
    if (! file.hasFileExtension ("converse") || ! file.existsAsFile())
        return false;
    auto xml = juce::parseXML (file);
    if (! xml || ! validState (*xml) || ! xml->getChildByName ("PARAM"))
        return false;
    Patch patch;
    patch.name = file.getFileNameWithoutExtension();
    return readValues (*xml, patch.values) && recall (patch);
}

void Processor::getStateInformation (juce::MemoryBlock& destination)
{
    juce::XmlElement xml ("Converse");
    xml.setAttribute ("stateVersion", 1);
    {
        const juce::ScopedLock guard (sessionLock);
        xml.setAttribute ("active", static_cast<int> (active));
        xml.setAttribute ("mixLocked", static_cast<int> (locked));
        const auto current = capture();
        writeValues (xml, current.values, current.name);
        if (hasB)
        {
            const auto& other = slots[1 - active].patch;
            writeValues (*xml.createNewChildElement ("OTHER"), other.values, other.name);
        }
        if (extensions)
            for (auto* child : extensions->getChildIterator())
                xml.addChildElement (new juce::XmlElement (*child));
    }
    copyXmlToBinary (xml, destination);
}

void Processor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = readState (data, sizeInBytes);
    if (! xml)
        return;
    Patch current, inactive;
    readValues (*xml, current.values);
    current.name = xml->getStringAttribute ("preset", "Second-hand reel");
    auto* other = xml->getChildByName ("OTHER");
    if (other)
    {
        readValues (*other, inactive.values);
        inactive.name = other->getStringAttribute ("preset");
    }
    const juce::ScopedLock guard (sessionLock);
    gesture.reset();
    slots = {};
    locked = xml->getBoolAttribute ("mixLocked");
    active = static_cast<std::size_t> (xml->getIntAttribute ("active"));
    hasB = other != nullptr;
    slots[1 - active].patch = inactive;
    xml->deleteAllChildElementsWithTagName ("PARAM");
    xml->deleteAllChildElementsWithTagName ("OTHER");
    extensions = std::move (xml);
    applyPatch (current, false);
}
}
