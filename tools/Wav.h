// SPDX-License-Identifier: AGPL-3.0-only
// Reading and writing WAV files for the offline tools and the tests. Never used on the audio thread.
#pragma once

#include <cstddef>
#include <filesystem>
#include <vector>

namespace converse::tools
{

struct AudioBuffer
{
    double sampleRate = 48000.0;
    std::vector<std::vector<float>> channels; // all of the same length

    std::size_t frames() const noexcept { return channels.empty() ? 0 : channels.front().size(); }
};

enum class SampleFormat { Pcm16, Pcm24, Float32 };

struct WavFile
{
    AudioBuffer audio;
    SampleFormat format = SampleFormat::Float32;
};

// Both throw std::runtime_error with a readable message. PCM is scaled by 2^15 or 2^23, without dither;
// reading then writing in the same format gives the same samples, bit for bit.
WavFile readWav (const std::filesystem::path&);
void writeWav (const std::filesystem::path&, const AudioBuffer&, SampleFormat);

} // namespace converse::tools
