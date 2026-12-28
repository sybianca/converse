// SPDX-License-Identifier: AGPL-3.0-only
// Loudness after ITU-R BS.1770-4. Integrated loudness is measured over 400 ms blocks overlapping by 75 %;
// a trailing part shorter than one hop is not measured. Material shorter than one block is zero-padded to
// 400 ms and measured as that single block. Only mono and stereo are supported, each channel with weight 1.
#include "Loudness.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <stdexcept>

namespace converse::tools
{
namespace
{

// Analogue prototype of the two K-weighting stages; at 48 kHz it gives the coefficients tabled in BS.1770.
constexpr double kShelfCornerHz = 1681.974450955533;
constexpr double kShelfGainDb = 3.999843853973347;
constexpr double kShelfQ = 0.7071752369554196;
constexpr double kShelfBandExponent = 0.4996667741545416; // gain at the corner, as a power of the top gain
constexpr double kHighPassCornerHz = 38.13547087602444;
constexpr double kHighPassQ = 0.5003270373238773;

constexpr double kLufsOffsetDb = -0.691; // cancels the K-weighting gain at 997 Hz
constexpr double kAbsoluteGateLufs = -70.0;
constexpr double kRelativeGateLu = -10.0;
constexpr double kBlockSeconds = 0.4;
constexpr double kHopSeconds = 0.1;
constexpr double kMinSampleRateHz = 8000.0; // the shelf corner must stay well below Nyquist
constexpr std::size_t kMaxChannels = 2;

constexpr double kMatchToleranceLu = 1.0e-6;
constexpr int kMatchIterations = 32;

struct Biquad
{
    double b0, b1, b2, a1, a2;
    double z1 = 0.0, z2 = 0.0;

    double process (double x) noexcept
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

Biquad makeShelf (double sampleRate) noexcept
{
    const double k = std::tan (std::numbers::pi * kShelfCornerHz / sampleRate);
    const double high = std::pow (10.0, kShelfGainDb / 20.0);
    const double band = std::pow (high, kShelfBandExponent);
    const double a0 = 1.0 + k / kShelfQ + k * k;
    return { (high + band * k / kShelfQ + k * k) / a0,
             2.0 * (k * k - high) / a0,
             (high - band * k / kShelfQ + k * k) / a0,
             2.0 * (k * k - 1.0) / a0,
             (1.0 - k / kShelfQ + k * k) / a0 };
}

Biquad makeHighPass (double sampleRate) noexcept
{
    const double k = std::tan (std::numbers::pi * kHighPassCornerHz / sampleRate);
    const double a0 = 1.0 + k / kHighPassQ + k * k;
    // The numerator is left unscaled, as in the recommendation's table.
    return { 1.0, -2.0, 1.0, 2.0 * (k * k - 1.0) / a0, (1.0 - k / kHighPassQ + k * k) / a0 };
}

double toLufs (double power) noexcept
{
    return power > 0.0 ? kLufsOffsetDb + 10.0 * std::log10 (power) : kSilenceLufs;
}

// Mean square of the K-weighted signal in each block, summed over the channels.
std::vector<double> blockPowers (const AudioBuffer& audio)
{
    if (audio.channels.size() > kMaxChannels)
        throw std::invalid_argument ("loudness: only mono and stereo are supported");

    const std::size_t frames = audio.frames();
    if (frames == 0)
        return {};

    if (! (audio.sampleRate >= kMinSampleRateHz))
        throw std::invalid_argument ("loudness: sample rate below 8000 Hz");

    const auto block = static_cast<std::size_t> (std::llround (kBlockSeconds * audio.sampleRate));
    const auto hop = static_cast<std::size_t> (std::llround (kHopSeconds * audio.sampleRate));
    const std::size_t length = std::max (frames, block);

    std::vector<double> energy (length, 0.0);
    for (const auto& channel : audio.channels)
    {
        if (channel.size() != frames)
            throw std::invalid_argument ("loudness: channels of different lengths");

        Biquad shelf = makeShelf (audio.sampleRate);
        Biquad highPass = makeHighPass (audio.sampleRate);
        for (std::size_t i = 0; i < length; ++i)
        {
            const double x = i < frames ? static_cast<double> (channel[i]) : 0.0;
            if (! std::isfinite (x))
                throw std::invalid_argument ("loudness: non-finite sample");

            const double y = highPass.process (shelf.process (x));
            energy[i] += y * y;
        }
    }

    std::vector<double> powers;
    for (std::size_t start = 0; start + block <= length; start += hop)
    {
        // Summed afresh for each block: a running sum would leave a residue after loud passages.
        double sum = 0.0;
        for (std::size_t i = start; i < start + block; ++i)
            sum += energy[i];

        powers.push_back (sum / static_cast<double> (block));
    }
    return powers;
}

// Gated loudness of the material once multiplied by `gain`. Block powers scale with the square of the gain,
// but the absolute gate does not move with it, so this is not simply the loudness at unity plus the gain.
double gatedLufs (const std::vector<double>& powers, double gain) noexcept
{
    const double scale = gain * gain;
    double gate = kAbsoluteGateLufs;

    for (int pass = 0; ; ++pass)
    {
        double sum = 0.0;
        std::size_t count = 0;
        for (const double power : powers)
        {
            if (toLufs (power * scale) > gate)
            {
                sum += power * scale;
                ++count;
            }
        }

        if (count == 0)
            return kSilenceLufs;

        const double loudness = toLufs (sum / static_cast<double> (count));
        if (pass == 1)
            return loudness;

        gate = std::max (kAbsoluteGateLufs, loudness + kRelativeGateLu);
    }
}

double fromDb (double db) noexcept
{
    return std::pow (10.0, db / 20.0);
}

double gainFor (const std::vector<double>& powers, double targetLufs) noexcept
{
    double gain = fromDb (targetLufs - gatedLufs (powers, 1.0));
    for (int i = 0; i < kMatchIterations; ++i)
    {
        const double reached = gatedLufs (powers, gain);
        if (reached == kSilenceLufs || std::abs (targetLufs - reached) < kMatchToleranceLu)
            break;

        gain *= fromDb (targetLufs - reached);
    }
    return gain;
}

} // namespace

double integratedLufs (const AudioBuffer& audio)
{
    return gatedLufs (blockPowers (audio), 1.0);
}

double samplePeak (const AudioBuffer& audio) noexcept
{
    float peak = 0.0f;
    for (const auto& channel : audio.channels)
        for (const float x : channel)
            peak = std::max (peak, std::abs (x));

    return static_cast<double> (peak);
}

Match matchLoudness (const std::vector<const AudioBuffer*>& buffers, double targetLufs, double ceilingDbfs)
{
    if (! std::isfinite (targetLufs) || ! std::isfinite (ceilingDbfs))
        throw std::invalid_argument ("loudness: target and ceiling must be finite");

    std::vector<std::vector<double>> powers;
    std::vector<double> maxGains;
    double common = targetLufs;
    bool anySound = false;

    for (const AudioBuffer* buffer : buffers)
    {
        powers.push_back (blockPowers (*buffer));
        const bool silent = gatedLufs (powers.back(), 1.0) == kSilenceLufs;
        maxGains.push_back (silent ? 0.0 : fromDb (ceilingDbfs) / samplePeak (*buffer));

        if (silent)
            continue;

        anySound = true;
        const double loudest = gatedLufs (powers.back(), maxGains.back());
        if (loudest != kSilenceLufs)
            common = std::min (common, loudest);
    }

    Match match;
    match.lufs = anySound ? common : kSilenceLufs;
    for (std::size_t i = 0; i < powers.size(); ++i)
    {
        // A silent buffer has no gain limit recorded and is left as it is.
        match.gains.push_back (maxGains[i] > 0.0 ? std::min (gainFor (powers[i], common), maxGains[i]) : 1.0);
    }
    return match;
}

} // namespace converse::tools
