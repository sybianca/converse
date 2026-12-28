// SPDX-License-Identifier: AGPL-3.0-only
// converse-sources: writes the synthetic sources to WAV files.
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "Sources.h"

namespace
{

using namespace converse::tools;

constexpr double kDefaultRateHz = 48000.0;

constexpr std::string_view kUsage =
    "Usage: converse-sources <phrase|snare|drums|pad|pluck|all> <output.wav | directory for all>\n"
    "                        [--rate 48000] [--seconds N] [--format float32|pcm24|pcm16]\n";

double parseNumber (const std::string& option, const std::string& text)
{
    std::size_t used = 0;
    double value = 0.0;
    try
    {
        value = std::stod (text, &used);
    }
    catch (const std::exception&)
    {
        used = 0;
    }

    if (used == 0 || used != text.size())
        throw std::invalid_argument (option + " expects a number, got '" + text + "'");
    return value;
}

SampleFormat parseFormat (const std::string& text)
{
    if (text == "float32") return SampleFormat::Float32;
    if (text == "pcm24") return SampleFormat::Pcm24;
    if (text == "pcm16") return SampleFormat::Pcm16;
    throw std::invalid_argument ("unknown format '" + text + "' (float32, pcm24 or pcm16)");
}

void run (const std::vector<std::string>& args)
{
    std::vector<std::string> positional;
    double rate = kDefaultRateHz;
    std::optional<double> seconds;
    auto format = SampleFormat::Float32;

    for (std::size_t i = 0; i < args.size(); ++i)
    {
        const auto& arg = args[i];
        if (arg.rfind ("--", 0) != 0)
        {
            positional.push_back (arg);
            continue;
        }

        if (arg != "--rate" && arg != "--seconds" && arg != "--format")
            throw std::invalid_argument ("unknown option '" + arg + "'");
        if (i + 1 >= args.size())
            throw std::invalid_argument (arg + " expects a value");

        const auto& value = args[++i];
        if (arg == "--rate")
            rate = parseNumber (arg, value);
        else if (arg == "--seconds")
            seconds = parseNumber (arg, value);
        else
            format = parseFormat (value);
    }

    if (positional.size() != 2)
        throw std::invalid_argument ("expected a source name and an output path (see --help)");

    const auto write = [&] (Source source, const std::filesystem::path& path)
    {
        writeWav (path, makeSource (source, rate, seconds.value_or (defaultSeconds (source))), format);
        std::cout << path.string() << '\n';
    };

    if (positional[0] == "all")
    {
        const std::filesystem::path directory (positional[1]);
        std::filesystem::create_directories (directory);
        for (const std::string name : { "phrase", "snare", "drums", "pad", "pluck" })
            write (*sourceFromName (name), directory / (name + ".wav"));
        return;
    }

    const auto source = sourceFromName (positional[0]);
    if (! source)
        throw std::invalid_argument ("unknown source '" + positional[0] + "' (phrase, snare, drums, pad, pluck or all)");
    write (*source, positional[1]);
}

} // namespace

int main (int argc, char** argv)
{
    try
    {
        const std::vector<std::string> args (argv + 1, argv + argc);
        for (const auto& arg : args)
        {
            if (arg == "--help" || arg == "-h")
            {
                std::cout << kUsage;
                return EXIT_SUCCESS;
            }
        }
        run (args);
        return EXIT_SUCCESS;
    }
    catch (const std::exception& e)
    {
        std::cerr << "converse-sources: " << e.what() << '\n';
        return EXIT_FAILURE;
    }
}
