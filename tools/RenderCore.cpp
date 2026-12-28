// SPDX-License-Identifier: AGPL-3.0-only
#include "RenderCore.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <stdexcept>

#include "Engine.h"

namespace converse::tools
{
namespace
{
constexpr int kSincZeroCrossings = 48;
constexpr double kKaiserBeta = 10.0;       // about 100 dB of rejection
constexpr double kSincPassBand = 0.94;     // of the lower Nyquist frequency, to leave room for the slope

double besselI0 (double x)
{
    double sum = 1.0, term = 1.0;
    for (int k = 1; k < 60; ++k)
    {
        term *= (x / (2.0 * k)) * (x / (2.0 * k));
        sum += term;
    }
    return sum;
}
} // namespace

std::pair<params::Id, double> parseSetting (std::string_view text)
{
    const auto equals = text.find ('=');
    if (equals == std::string_view::npos)
        throw std::runtime_error ("expected id=value, got \"" + std::string (text) + "\"");
    const auto name = text.substr (0, equals);
    const auto id = params::idOf (name);
    if (! id)
        throw std::runtime_error ("unknown parameter \"" + std::string (name) + "\" (see --list)");
    const auto value = params::fromText (params::info (*id), text.substr (equals + 1));
    if (! value)
        throw std::runtime_error ("cannot read the value in \"" + std::string (text) + "\"");
    return { *id, *value };
}

std::string whyUnavailable (params::Id id)
{
    using params::Id;
    const auto& info = params::info (id);
    switch (id)
    {
        case Id::Mode: case Id::Time: case Id::TimeSync: case Id::Feedback: case Id::Mix: case Id::Drive: case Id::Wear:
        case Id::Wobble: case Id::LowCut: case Id::HighCut: case Id::Output: case Id::Bypass:
        case Id::MotionType: case Id::MotionPlace: case Id::MotionRate: case Id::MotionSync: case Id::PhaserDepth: case Id::PhaserRes:
        case Id::FilterType: case Id::FilterFreq: case Id::FilterRes: case Id::ShiftHz: case Id::ShiftDepth: case Id::PitchSemi:
        case Id::PitchFine: case Id::PitchGrain: case Id::Stereo: case Id::Width:
            return {};
        default:
            return "the engine does not use \"" + std::string (info.id) + "\" yet";
    }
}

AudioBuffer render (const AudioBuffer& input, const RenderSettings& settings)
{
    if (settings.blockSize < 1 || settings.tailSeconds < 0.0 || input.channels.empty() || input.channels.size() > 2)
        throw std::runtime_error ("render: block size from 1, tail from 0, one or two channels");

    AudioBuffer buffer = input;
    // A mono file has no sides: a stereo setting gives it two channels.
    const auto needsTwo = [] (params::Id id) { return id == params::Id::Stereo || id == params::Id::Width; };
    if (buffer.channels.size() == 1
        && (std::any_of (settings.values.begin(), settings.values.end(), [&] (const auto& v) { return needsTwo (v.first); })
            || std::any_of (settings.changes.begin(), settings.changes.end(), [&] (const auto& c) { return needsTwo (c.id); })))
        buffer.channels.push_back (buffer.channels[0]);
    const auto frames = input.frames() + static_cast<std::size_t> (std::llround (settings.tailSeconds * input.sampleRate));
    for (auto& channel : buffer.channels)
        channel.resize (frames, 0.0f);

    Engine engine;
    for (const auto& [id, value] : settings.values)
        engine.setParameter (id, value);
    engine.setTempo (settings.bpm);
    engine.prepare (input.sampleRate, settings.blockSize);
    if (settings.wideDelayMs > 0.0)
        engine.setWideDelayMs (settings.wideDelayMs);

    const int channels = static_cast<int> (buffer.channels.size());
    for (std::size_t start = 0; start < frames; start += static_cast<std::size_t> (settings.blockSize))
    {
        for (const auto& change : settings.changes)
        {
            const auto due = static_cast<std::size_t> (std::max (0.0, std::ceil (change.seconds * input.sampleRate)));
            if (due <= start && (start == 0 || due + static_cast<std::size_t> (settings.blockSize) > start))
                engine.setParameter (change.id, change.value);
        }
        std::array<float*, 2> pointers {};
        for (std::size_t c = 0; c < buffer.channels.size(); ++c)
            pointers[c] = buffer.channels[c].data() + start;
        const int n = static_cast<int> (std::min (frames - start, static_cast<std::size_t> (settings.blockSize)));
        engine.process (pointers.data(), channels, pointers.data(), channels, n);
    }
    return buffer;
}

AudioBuffer resample (const AudioBuffer& input, double sampleRate)
{
    if (sampleRate == input.sampleRate)
        return input;

    AudioBuffer output;
    output.sampleRate = sampleRate;
    const double step = input.sampleRate / sampleRate;                  // input samples per output sample
    const double cut = kSincPassBand * std::min (1.0, 1.0 / step);      // relative to the input Nyquist
    const double half = kSincZeroCrossings / cut;                       // in input samples
    const double scale = 1.0 / besselI0 (kKaiserBeta);
    const auto frames = static_cast<std::size_t> (std::ceil (static_cast<double> (input.frames()) / step));
    output.channels.assign (input.channels.size(), std::vector<float> (frames, 0.0f));

    for (std::size_t n = 0; n < frames; ++n)
    {
        const double centre = static_cast<double> (n) * step;
        const auto first = static_cast<long long> (std::ceil (centre - half));
        const auto last = static_cast<long long> (std::floor (centre + half));
        std::array<double, 2> sums {};
        for (long long k = std::max (0LL, first); k <= std::min (last, static_cast<long long> (input.frames()) - 1); ++k)
        {
            const double t = static_cast<double> (k) - centre;
            const double u = t / half;
            const double angle = std::numbers::pi * cut * t;
            const double sinc = std::abs (angle) < 1e-12 ? 1.0 : std::sin (angle) / angle;
            const double weight = cut * sinc * besselI0 (kKaiserBeta * std::sqrt (std::max (0.0, 1.0 - u * u))) * scale;
            for (std::size_t c = 0; c < input.channels.size() && c < sums.size(); ++c)
                sums[c] += weight * static_cast<double> (input.channels[c][static_cast<std::size_t> (k)]);
        }
        for (std::size_t c = 0; c < input.channels.size() && c < sums.size(); ++c)
            output.channels[c][n] = static_cast<float> (sums[c]);
    }
    return output;
}

} // namespace converse::tools
