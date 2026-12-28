// SPDX-License-Identifier: AGPL-3.0-only
// converse-render: WAV in, WAV out, through the engine.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <exception>
#include <stdexcept>
#include <string>
#include <vector>

#include "Engine.h"
#include "Loudness.h"
#include "RenderCore.h"

namespace
{
using namespace converse;

constexpr const char* kUsage =
    "converse-render <input.wav> <output.wav> [id=value ...] [options]\n"
    "\n"
    "  id=value          any parameter of --list, with or without its unit: time=375 feedback=97% time_sync=1/8.\n"
    "  --at SECONDS id=value   changes a setting on the way; may be repeated\n"
    "  --tempo BPM       host tempo (default: none, which means 120)\n"
    "  --rate HZ         sample rate of the render (default: the file's; anything else resamples the input)\n"
    "  --block N         block size in samples (default 128)\n"
    "  --tail SECONDS    silence added after the input, to hear the echo end (default 0)\n"
    "  --wide-delay MS   how late the right channel is in Wide, up to 40 (default: the engine's own)\n"
    "  --repeats A,B,... keeps these repeats alone, one after the other, each as loud as the first one named.\n"
    "                    The input must be shorter than Time. Mix goes to 100 % and the tail follows by itself\n"
    "  --format F        float32 (default), pcm24, pcm16 or source\n"
    "  --list            parameters, ranges and defaults\n";

double number (const std::string& option, const std::string& text)
{
    // stod follows the locale of the program, which stays "C" here.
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
        throw std::runtime_error (option + " expects a number, got \"" + text + "\"");
    return value;
}

void list()
{
    for (const auto& p : params::kAll)
        std::printf ("%-15s %-17s %12s to %-12s default %s\n", std::string (p.id).c_str(), std::string (p.name).c_str(),
                     params::toText (p, p.min).c_str(), params::toText (p, p.max).c_str(), params::toText (p, p.def).c_str());
}

std::vector<int> repeatNumbers (const std::string& text)
{
    std::vector<int> numbers;
    for (std::size_t start = 0; start <= text.size();)
    {
        const auto comma = std::min (text.find (',', start), text.size());
        const double n = number ("--repeats", text.substr (start, comma - start));
        if (n < 1.0 || n > 100.0 || n != std::floor (n))
            throw std::runtime_error ("--repeats expects whole numbers from 1 to 100");
        numbers.push_back (static_cast<int> (n));
        start = comma + 1;
    }
    return numbers;
}

tools::AudioBuffer onlyRepeats (const tools::AudioBuffer& input, tools::RenderSettings settings, const std::vector<int>& numbers)
{
    settings.values.emplace_back (params::Id::Mix, 100.0);
    Engine clock; // knows what Time lasts, synced or not
    for (const auto& [id, value] : settings.values)
        clock.setParameter (id, value);
    clock.setTempo (settings.bpm);
    const auto length = static_cast<std::size_t> (std::lround (clock.timeMs() * input.sampleRate / 1000.0));
    if (input.frames() > length)
        throw std::runtime_error ("--repeats: the input lasts longer than Time, so its repeats overlap");
    const int last = *std::max_element (numbers.begin(), numbers.end());
    settings.tailSeconds = static_cast<double> ((static_cast<std::size_t> (last) + 1) * length - input.frames()) / input.sampleRate;

    const auto all = tools::render (input, settings);
    tools::AudioBuffer kept { input.sampleRate, std::vector<std::vector<float>> (all.channels.size()) };
    double wanted = tools::kSilenceLufs;
    for (const int number : numbers)
    {
        tools::AudioBuffer one { input.sampleRate, {} };
        for (const auto& c : all.channels)
        {
            const auto from = c.begin() + static_cast<std::ptrdiff_t> (static_cast<std::size_t> (number) * length);
            one.channels.emplace_back (from, from + static_cast<std::ptrdiff_t> (length));
        }
        const double lufs = tools::integratedLufs (one);
        if (wanted == tools::kSilenceLufs)
            wanted = lufs;
        const auto gain = static_cast<float> (lufs == tools::kSilenceLufs ? 1.0 : std::pow (10.0, (wanted - lufs) / 20.0));
        std::printf ("repeat %d: %.1f LUFS\n", number, lufs);
        for (std::size_t c = 0; c < kept.channels.size(); ++c)
            for (const float x : one.channels[c])
                kept.channels[c].push_back (gain * x);
    }
    return kept;
}

int run (const std::vector<std::string>& args)
{
    std::vector<std::string> files;
    tools::RenderSettings settings;
    std::string format = "float32";
    double rate = 0.0;
    std::vector<int> repeats;

    for (std::size_t i = 0; i < args.size(); ++i)
    {
        const auto& arg = args[i];
        const auto next = [&]() -> const std::string&
        {
            if (++i >= args.size())
                throw std::runtime_error (arg + " expects a value");
            return args[i];
        };
        if (arg == "--help" || arg == "-h")
            return std::fputs (kUsage, stdout), 0;
        if (arg == "--list")
            return list(), 0;
        if (arg == "--tempo")
            settings.bpm = number (arg, next());
        else if (arg == "--at")
        {
            const double seconds = number (arg, next());
            const auto [id, value] = tools::parseSetting (next());
            settings.changes.push_back ({ seconds, id, value });
        }
        else if (arg == "--rate")
            rate = number (arg, next());
        else if (arg == "--block")
            settings.blockSize = static_cast<int> (number (arg, next()));
        else if (arg == "--tail")
            settings.tailSeconds = number (arg, next());
        else if (arg == "--wide-delay")
            settings.wideDelayMs = number (arg, next());
        else if (arg == "--repeats")
            repeats = repeatNumbers (next());
        else if (arg == "--format")
            format = next();
        else if (arg.rfind ("--", 0) == 0)
            throw std::runtime_error ("unknown option " + arg);
        else if (arg.find ('=') != std::string::npos && files.size() == 2)
            settings.values.push_back (tools::parseSetting (arg));
        else
            files.push_back (arg);
    }
    if (files.size() != 2)
        throw std::runtime_error (std::string ("two file names expected, before the settings\n\n") + kUsage);
    if (rate != 0.0 && (rate < 8000.0 || rate > 384000.0))
        throw std::runtime_error ("--rate goes from 8000 to 384000");
    for (const auto& [id, value] : settings.values)
        if (const auto why = tools::whyUnavailable (id); ! why.empty())
            throw std::runtime_error (why);

    for (const auto& change : settings.changes)
        if (const auto why = tools::whyUnavailable (change.id); ! why.empty())
            throw std::runtime_error (why);
    const auto source = tools::readWav (files[0]);
    auto target = tools::SampleFormat::Float32;
    if (format == "source")
        target = source.format;
    else if (format == "pcm24")
        target = tools::SampleFormat::Pcm24;
    else if (format == "pcm16")
        target = tools::SampleFormat::Pcm16;
    else if (format != "float32")
        throw std::runtime_error ("unknown format " + format);

    const auto input = rate == 0.0 ? source.audio : tools::resample (source.audio, rate);
    tools::writeWav (files[1], repeats.empty() ? tools::render (input, settings) : onlyRepeats (input, settings, repeats), target);
    return 0;
}
} // namespace

int main (int argc, char** argv)
{
    try
    {
        return run ({ argv + 1, argv + argc });
    }
    catch (const std::exception& error)
    {
        std::fprintf (stderr, "converse-render: %s\n", error.what());
        return 1;
    }
}
