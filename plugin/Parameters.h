// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "ParamTable.h"

#include <array>
#include <atomic>

namespace converse
{

class Engine;

class Parameters
{
public:
    explicit Parameters (juce::AudioProcessor& processor);

    void apply (Engine& engine) const noexcept;
    juce::AudioProcessorParameter* bypass() const noexcept;

    juce::AudioProcessorValueTreeState state;

private:
    std::array<std::atomic<float>*, params::kCount> values_ {};
    juce::AudioProcessorParameter* bypass_ = nullptr;
};

} // namespace converse
