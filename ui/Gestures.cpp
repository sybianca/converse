// SPDX-License-Identifier: AGPL-3.0-only
#include "Gestures.h"

#include "../plugin/Processor.h"

#include <algorithm>
#include <cmath>

namespace converse::ui
{
namespace
{
params::Id syncId (params::Id id) noexcept
{
    if (id == params::Id::Time) return params::Id::TimeSync;
    if (id == params::Id::MotionRate) return params::Id::MotionSync;
    return params::Id::Count;
}

std::size_t noteCount (params::Id id) noexcept
{
    const auto sync = syncId (id);
    return sync == params::Id::Count ? 0 : params::info (sync).choices.size() - 1;
}

std::optional<double> parseNote (params::Id id, const juce::String& text)
{
    if (id != params::Id::Time && id != params::Id::MotionRate)
        return std::nullopt;
    const auto trimmed = text.trim().toLowerCase();
    const auto sync = syncId (id);
    const auto& names = params::info (sync).choices;
    for (std::size_t i = 1; i < names.size(); ++i)
        if (trimmed.equalsIgnoreCase (juce::String::fromUTF8 (names[i].data(), static_cast<int> (names[i].size()))))
            return static_cast<double> (i);
    return std::nullopt;
}
} // namespace

Gestures::Gestures (Processor& processor) : processor_ (processor) {}

Gestures::~Gestures()
{
    end();
}

juce::RangedAudioParameter* Gestures::parameter (params::Id id) const noexcept
{
    const auto index = static_cast<int> (params::index (id));
    if (id == params::Id::Count || index < 0 || index >= processor_.getParameters().size())
        return nullptr;
    return dynamic_cast<juce::RangedAudioParameter*> (processor_.getParameters()[index]);
}

double Gestures::normalized (params::Id id) const noexcept
{
    if (const auto* p = parameter (id))
        return static_cast<double> (p->getValue());
    return 0.0;
}

void Gestures::writeNormalized (params::Id id, double value)
{
    if (auto* p = parameter (id))
        p->setValueNotifyingHost (static_cast<float> (std::clamp (value, 0.0, 1.0)));
}

void Gestures::writePhysical (params::Id id, double value)
{
    if (auto* p = parameter (id))
        writeNormalized (id, p->convertTo0to1 (static_cast<float> (params::sanitise (params::info (id), value))));
}

void Gestures::begin (params::Id id)
{
    stopTimer();
    nudgePending_ = false;
    end();
    const auto sync = syncId (id);
    const bool isSynced = sync != params::Id::Count && normalized (sync) > 0.0;
    activeParameter_ = parameter (isSynced ? sync : id);
    if (activeParameter_ == nullptr)
        return;
    activeId_ = id;
    if (isSynced)
        startPosition_ = (normalized (sync) * params::info (sync).max - 1.0)
                         / static_cast<double> (noteCount (id) - 1);
    else
        startPosition_ = normalized (id);
    dragPosition_ = startPosition_;
    lastDragDelta_ = 0.0f;
    active_ = true;
    activeParameter_->beginChangeGesture();
}

void Gestures::drag (float deltaUpFromStart, bool fine)
{
    if (! active_ || activeParameter_ == nullptr)
        return;
    const auto range = fine ? 1200.0 : 180.0;
    dragPosition_ = std::clamp (dragPosition_ + (static_cast<double> (deltaUpFromStart - lastDragDelta_) / range), 0.0, 1.0);
    lastDragDelta_ = deltaUpFromStart;
    const auto position = dragPosition_;
    const auto sync = syncId (activeId_);
    if (sync != params::Id::Count && normalized (sync) > 0.0)
    {
        const auto count = noteCount (activeId_);
        const auto note = std::clamp (static_cast<int> (std::lround (position * static_cast<double> (count - 1))) + 1,
                                      1, static_cast<int> (count));
        writePhysical (sync, static_cast<double> (note));
    }
    else
        writeNormalized (activeId_, position);
}

void Gestures::end()
{
    stopTimer();
    nudgePending_ = false;
    if (active_ && activeParameter_ != nullptr)
        activeParameter_->endChangeGesture();
    active_ = false;
    activeParameter_ = nullptr;
    activeId_ = params::Id::Count;
}

void Gestures::reset (params::Id id)
{
    end();
    const auto sync = syncId (id);
    if (sync != params::Id::Count && normalized (sync) > 0.0)
    {
        begin (sync);
        writePhysical (sync, 0.0);
        end();
        return;
    }
    begin (id);
    if (active_)
    {
        writePhysical (id, params::info (id).def);
        end();
    }
}

void Gestures::nudge (params::Id id, int steps, bool fine)
{
    const auto sync = syncId (id);
    const auto wantedParameter = parameter (sync != params::Id::Count && normalized (sync) > 0.0 ? sync : id);
    if (! nudgePending_ || ! active_ || activeId_ != id || activeParameter_ != wantedParameter)
        begin (id);
    if (! active_)
        return;
    if (sync != params::Id::Count && normalized (sync) > 0.0)
    {
        const auto current = static_cast<int> (std::lround (normalized (sync) * params::info (sync).max));
        writePhysical (sync, static_cast<double> (std::clamp (current + steps, 1, static_cast<int> (noteCount (id)))));
    }
    else
    {
        const auto& info = params::info (id);
        double increment = info.kind == params::Kind::Integer ? 1.0 / (info.max - info.min)
                             : info.kind == params::Kind::Choice || info.kind == params::Kind::Toggle
                                 ? 1.0 / (info.max - info.min)
                                 : (fine ? 0.001 : 0.005);
        writeNormalized (id, normalized (id) + static_cast<double> (steps) * increment);
    }
    nudgePending_ = true;
    startTimer (400);
}

void Gestures::edge (params::Id id, bool maximum)
{
    begin (id);
    if (active_)
    {
        const auto sync = syncId (id);
        if (sync != params::Id::Count && normalized (sync) > 0.0)
            writePhysical (sync, maximum ? params::info (sync).max : 1.0);
        else
            writeNormalized (id, maximum ? 1.0 : 0.0);
        end();
    }
}

bool Gestures::enter (params::Id id, const juce::String& text)
{
    if (const auto note = parseNote (id, text))
    {
        const auto sync = syncId (id);
        begin (sync);
        if (active_)
        {
            writePhysical (sync, *note);
            end();
            return true;
        }
        return false;
    }

    const auto utf8 = text.toStdString();
    const auto value = params::fromText (params::info (id), utf8);
    if (! value)
        return false;
    set (id, *value);
    return true;
}

void Gestures::set (params::Id id, double physical)
{
    begin (id);
    if (! active_) return;
    const auto sync = syncId (id);
    if (sync != params::Id::Count && normalized (sync) > 0.0)
    {
        // Nest the free parameter gesture within the sync gesture so the
        // host sees both edits and the processor captures one undo step.
        auto* freeParam = parameter (id);
        freeParam->beginChangeGesture();
        writePhysical (sync, 0.0);
        writePhysical (id, physical);
        freeParam->endChangeGesture();
        end();
        return;
    }
    writePhysical (id, physical);
    end();
}

void Gestures::update (double physical)
{
    if (active_ && activeParameter_ != nullptr)
        activeParameter_->setValueNotifyingHost (activeParameter_->convertTo0to1 (static_cast<float> (physical)));
}

void Gestures::timerCallback()
{
    end();
}

} // namespace converse::ui
