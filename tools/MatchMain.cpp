// SPDX-License-Identifier: AGPL-3.0-only
// converse-match: brings a group of WAV files to one common integrated loudness for level-matched listening.
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

#include "Loudness.h"
#include "Wav.h"

namespace
{

namespace fs = std::filesystem;
using namespace converse::tools;

constexpr double kDefaultTargetLufs = -20.0;
constexpr double kDefaultCeilingDbfs = -1.0;
constexpr double kLoweredToleranceLu = 0.005; // below the printed precision
constexpr double kAtCeilingToleranceDb = 0.005;

const char* const kUsage =
    "Usage: converse-match [--target LUFS] [--ceiling dBFS] in1.wav out1.wav [in2.wav out2.wav ...]\n"
    "\n"
    "Brings every input to one common integrated loudness (ITU-R BS.1770-4) and writes 32-bit float WAV.\n"
    "If a sample peak would pass the ceiling, the whole group is lowered together. Silent files are not changed.\n"
    "\n"
    "  --target LUFS    wanted loudness (default -20)\n"
    "  --ceiling dBFS   highest sample peak, not true peak (default -1)\n"
    "  --help           show this text\n";

double parseNumber (const std::string& text, const std::string& option)
{
    std::istringstream stream (text);
    stream.imbue (std::locale::classic()); // the decimal point must not depend on the system
    double value = 0.0;
    if (! (stream >> value) || ! stream.eof() || ! std::isfinite (value))
        throw std::runtime_error (option + " needs a number, got '" + text + "'");

    return value;
}

// True when both paths lead to the same file, whether or not it exists yet.
bool samePath (const fs::path& a, const fs::path& b)
{
    std::error_code error;
    if (fs::equivalent (a, b, error) && ! error)
        return true;

    return fs::weakly_canonical (fs::absolute (a)) == fs::weakly_canonical (fs::absolute (b));
}

double toDb (double linear)
{
    return linear > 0.0 ? 20.0 * std::log10 (linear) : kSilenceLufs;
}

int run (const std::vector<std::string>& args)
{
    double target = kDefaultTargetLufs;
    double ceiling = kDefaultCeilingDbfs;
    std::vector<fs::path> inputs, outputs, paths;

    for (std::size_t i = 0; i < args.size(); ++i)
    {
        const std::string& arg = args[i];
        if (arg == "--help" || arg == "-h")
        {
            std::fputs (kUsage, stdout);
            return 0;
        }

        if (arg == "--target" || arg == "--ceiling")
        {
            if (i + 1 >= args.size())
                throw std::runtime_error (arg + " needs a value");

            (arg == "--target" ? target : ceiling) = parseNumber (args[++i], arg);
        }
        else if (arg.size() > 1 && arg[0] == '-')
        {
            throw std::runtime_error ("unknown option " + arg);
        }
        else
        {
            paths.emplace_back (arg);
        }
    }

    if (paths.empty() || paths.size() % 2 != 0)
        throw std::runtime_error ("expected pairs of input and output files (see --help)");

    for (std::size_t i = 0; i < paths.size(); i += 2)
    {
        inputs.push_back (paths[i]);
        outputs.push_back (paths[i + 1]);
    }

    // Checked before anything is written: an input must never be overwritten.
    for (std::size_t i = 0; i < outputs.size(); ++i)
    {
        for (const auto& input : inputs)
            if (samePath (outputs[i], input))
                throw std::runtime_error ("output " + outputs[i].string() + " is also an input");

        for (std::size_t j = 0; j < i; ++j)
            if (samePath (outputs[i], outputs[j]))
                throw std::runtime_error ("output " + outputs[i].string() + " is given twice");
    }

    std::vector<AudioBuffer> audio;
    for (const auto& input : inputs)
        audio.push_back (readWav (input).audio);

    std::vector<const AudioBuffer*> group;
    std::vector<double> before;
    for (const auto& buffer : audio)
    {
        group.push_back (&buffer);
        before.push_back (integratedLufs (buffer));
    }

    const Match match = matchLoudness (group, target, ceiling);
    std::vector<std::string> limiting;

    for (std::size_t i = 0; i < audio.size(); ++i)
    {
        for (auto& channel : audio[i].channels)
            for (float& x : channel)
                x = static_cast<float> (static_cast<double> (x) * match.gains[i]);

        writeWav (outputs[i], audio[i], SampleFormat::Float32);

        const double peakDb = toDb (samplePeak (audio[i]));
        const bool silent = before[i] == kSilenceLufs;
        if (! silent && peakDb > ceiling - kAtCeilingToleranceDb)
            limiting.push_back (inputs[i].string());

        std::printf ("%s -> %s: input %.2f LUFS, gain %+.2f dB, output %.2f LUFS, output peak %.2f dBFS%s\n",
                     inputs[i].string().c_str(), outputs[i].string().c_str(), before[i], toDb (match.gains[i]),
                     integratedLufs (audio[i]), peakDb, silent ? " (silent, left unchanged)" : "");
    }

    if (match.lufs != kSilenceLufs && match.lufs < target - kLoweredToleranceLu)
    {
        std::printf ("NOTE: the %.2f dBFS ceiling lowered the whole group from %.2f to %.2f LUFS (%.2f LU). "
                     "Limited by:\n", ceiling, target, match.lufs, target - match.lufs);
        for (const auto& name : limiting)
            std::printf ("  %s\n", name.c_str());
    }
    return 0;
}

} // namespace

int main (int argc, char** argv)
{
    try
    {
        return run (std::vector<std::string> (argv + 1, argv + argc));
    }
    catch (const std::exception& error)
    {
        std::fprintf (stderr, "converse-match: %s\n", error.what());
        return 1;
    }
}
