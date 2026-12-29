// SPDX-License-Identifier: AGPL-3.0-only
// Offline rendering, shared by converse-render and the tests.
#pragma once

#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ParamTable.h"
#include "Wav.h"

namespace converse::tools
{

struct RenderSettings
{
    std::vector<std::pair<params::Id, double>> values {}; // what is not named keeps its default
    struct Change
    {
        double seconds;
        params::Id id;
        double value;
    };
    std::vector<Change> changes {}; // applied at the start of the first block that reaches their time, like a host does
    double bpm = 0.0;                                  // 0: no tempo from the host, so 120
    int blockSize = 128;
    double tailSeconds = 0.0; // silence added after the input
    AudioBuffer side {};      // what duck_source=Sidechain listens to; empty: nothing connected
    double wideDelayMs = 0.0; // of the right channel in Wide; 0: the engine's own
};

// Reads "feedback=97", "time_sync=1/8." or "mode=Clean". Throws std::runtime_error with a readable message.
std::pair<params::Id, double> parseSetting (std::string_view text);

AudioBuffer render (const AudioBuffer& input, const RenderSettings&);

// Windowed-sinc conversion, for renders at another rate than the file's. Same rate: an exact copy.
AudioBuffer resample (const AudioBuffer& input, double sampleRate);

} // namespace converse::tools
