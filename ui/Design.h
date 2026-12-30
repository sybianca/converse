// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "ParamTable.h"
#include "Tempo.h"

namespace converse::ui
{
struct Model
{
    std::array<double, params::kCount> values {};
    double bpm = 120.0;
    double sampleRate = 48000.0;
    float duckDb = 0;
    params::Id hot = params::Id::Count;
    bool handleHot = false;
    mutable bool endless = false;

    double get (params::Id id) const { return values[params::index (id)]; }
    double timeMs() const
    {
        const auto sync = static_cast<int> (get (params::Id::TimeSync));
        return sync ? tempo::noteDuration (sync, bpm, 20, 2000).ms : get (params::Id::Time);
    }
};
inline juce::Colour colour (int rgb) { return juce::Colour (0xff000000u | static_cast<juce::uint32> (rgb)); }
inline thread_local float minimumFont = 12.0f;
juce::Font font (float px, bool bold = false);
void text (juce::Graphics&, juce::String, float x, float y, float width, float height, float fontPx,
           juce::Colour, bool bold = false, juce::Justification align = juce::Justification::centredLeft);
double spanSeconds (double timeMs);
float drawGraph (juce::Graphics&, const Model&, bool hover, double frozenSeconds);
}
