// SPDX-License-Identifier: AGPL-3.0-only
// converse-factory-render: render one built-in preset at the input file's native sample rate.
#include "Loudness.h"
#include "RenderCore.h"
#include "../plugin/Factory.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <stdexcept>
#include <string>
#include <string_view>

namespace
{
using namespace converse;
using namespace converse::tools;

constexpr const char* kUsage =
    "converse-factory-render INDEX INPUT.wav BPM OUTPUT.wav [tailSeconds] [gesture]\n"
    "  INDEX is a factory preset number from 0 to 9; tailSeconds defaults to 4.\n";

double number (std::string_view text, const char* name)
{
    const std::string owned (text);
    char* end = nullptr;
    const double value = std::strtod (owned.c_str(), &end);
    if (end == owned.c_str() || *end != '\0' || ! std::isfinite (value))
        throw std::runtime_error (std::string (name) + " must be a finite number");
    return value;
}

int presetIndex (std::string_view text)
{
    const auto value = number (text, "preset index");
    if (value < 0.0 || value >= static_cast<double> (factoryPresets.size()) || value != std::floor (value))
        throw std::runtime_error ("preset index must be a whole number from 0 to 9");
    return static_cast<int> (value);
}

void requireFinite (const AudioBuffer& audio, const char* label)
{
    for (const auto& channel : audio.channels)
        for (const float sample : channel)
            if (! std::isfinite (sample))
                throw std::runtime_error (std::string (label) + " contains a non-finite sample");
}

void printLufs (double lufs)
{
    if (std::isfinite (lufs))
        std::printf ("%.10g", lufs);
    else
        std::printf ("null"); // gated silence has no finite integrated LUFS value
}

int run (int argc, char** argv)
{
    if (argc < 5 || argc > 7)
    {
        std::fprintf (stderr, "%s", kUsage);
        return 2;
    }

    const auto index = presetIndex (argv[1]);
    const double bpm = number (argv[3], "BPM");
    const double tailSeconds = argc >= 6 ? number (argv[5], "tailSeconds") : 4.0;
    if (bpm <= 0.0)
        throw std::runtime_error ("BPM must be greater than zero");
    if (tailSeconds < 0.0 || tailSeconds > 60)
        throw std::runtime_error ("tailSeconds must be between 0 and 60");

    auto input = readWav (argv[2]).audio;
    if (input.channels.size() == 1) input.channels.push_back (input.channels.front());
    requireFinite (input, "input WAV");
    const double inputLufs = integratedLufs (input);

    RenderSettings settings;
    settings.bpm = bpm;
    settings.tailSeconds = tailSeconds;
    settings.values.reserve (params::kCount);
    const auto& preset = factoryPresets[static_cast<std::size_t> (index)];
    for (std::size_t i = 0; i < params::kCount; ++i)
        settings.values.emplace_back (static_cast<params::Id> (i), preset.values[i]);

    if (argc == 7)
    {
        if (std::string_view (argv[6]) != "gesture" || (index != 3 && index != 4))
            throw std::runtime_error ("gesture is only available for Runaway clock and Second-hand reel");
        if (index == 3)
            settings.changes.push_back ({ 7.0, params::Id::Feedback, 0.0 });
        else
            for (int step = 0; step <= 200; ++step)
                settings.changes.push_back ({ 2.0 + step * 0.02, params::Id::Time,
                                              375.0 + (100 - std::abs (100 - step)) * 2.25 });
    }

    const auto output = render (input, settings);
    if (output.channels.size() != 2)
        throw std::runtime_error ("preset render did not produce stereo audio");
    requireFinite (output, "rendered WAV");
    const double outputLufs = integratedLufs (output);
    const double peak = samplePeak (output);
    if (! std::isfinite (peak))
        throw std::runtime_error ("rendered peak is not finite");

    writeWav (argv[4], output, SampleFormat::Float32);
    std::printf ("{\"name\":\"%s\",\"inputLufs\":", preset.name.data());
    printLufs (inputLufs);
    std::printf (",\"outputLufs\":");
    printLufs (outputLufs);
    std::printf (",\"peak\":%.10g}\n", peak);
    return 0;
}
} // namespace

int main (int argc, char** argv)
{
    try
    {
        return run (argc, argv);
    }
    catch (const std::exception& error)
    {
        std::fprintf (stderr, "converse-factory-render: %s\n", error.what());
        return 1;
    }
}
