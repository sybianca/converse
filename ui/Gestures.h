// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "../engine/ParamTable.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace converse
{
class Processor;
}

namespace converse::ui
{

// Translates control gestures into host parameter gestures. This class owns no
// components and does not draw; its caller supplies the vertical drag distance.
class Gestures final : private juce::Timer
{
public:
    explicit Gestures (Processor&);
    ~Gestures();

    Gestures (const Gestures&) = delete;
    Gestures& operator= (const Gestures&) = delete;

    void begin (params::Id id);
    void drag (float deltaUpFromStart, bool fine);
    void end();
    void reset (params::Id id);
    void nudge (params::Id id, int steps, bool fine);
    void edge (params::Id id, bool maximum);
    bool enter (params::Id id, const juce::String& text);
    void set (params::Id id, double physical);
    void update (double physical);

private:
    void timerCallback() override;
    juce::RangedAudioParameter* parameter (params::Id) const noexcept;
    double normalized (params::Id) const noexcept;
    void writeNormalized (params::Id, double);
    void writePhysical (params::Id, double);

    Processor& processor_;
    juce::RangedAudioParameter* activeParameter_ = nullptr;
    params::Id activeId_ = params::Id::Count;
    double startPosition_ = 0.0;
    double dragPosition_ = 0.0;
    float lastDragDelta_ = 0.0f;
    bool active_ = false;
    bool nudgePending_ = false;
};

} // namespace converse::ui
