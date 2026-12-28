// SPDX-License-Identifier: AGPL-3.0-only
// Reproducible synthetic sources for listening and measuring: no sample, no third-party audio.
#pragma once

#include <optional>
#include <string_view>

#include "Wav.h"

namespace converse::tools
{

// Phrase: a short synth phrase with silences. Snare: one isolated hit. Drums: a kick, snare and hat loop.
// Pad: a slow stereo chord. Pluck: a bright phrase of short plucked notes, in two gestures.
enum class Source { Phrase, Snare, Drums, Pad, Pluck };

std::optional<Source> sourceFromName (std::string_view name); // "phrase", "snare", "drums", "pad", "pluck"
double defaultSeconds (Source) noexcept;

// Stereo, peak at -6 dBFS. The same call always gives the same samples. Everything is band-limited under
// 20 kHz and defined in seconds and hertz, so that two sample rates describe the same sound.
AudioBuffer makeSource (Source, double sampleRate, double seconds);

} // namespace converse::tools
