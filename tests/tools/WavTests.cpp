// SPDX-License-Identifier: AGPL-3.0-only
#include "Wav.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <random>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

using namespace converse::tools;
using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::MessageMatches;

namespace
{

using Bytes = std::vector<std::uint8_t>;

// Every test case uses its own names: ctest runs the cases in parallel processes.
std::filesystem::path tmp (const std::string& name)
{
    return std::filesystem::path (CONVERSE_TEST_TMP_DIR) / name;
}

Bytes slurp (const std::filesystem::path& path)
{
    std::ifstream in (path, std::ios::binary);
    return Bytes (std::istreambuf_iterator<char> (in), std::istreambuf_iterator<char>());
}

void dump (const std::filesystem::path& path, const Bytes& bytes)
{
    std::ofstream out (path, std::ios::binary | std::ios::trunc);
    out.write (reinterpret_cast<const char*> (bytes.data()), static_cast<std::streamsize> (bytes.size()));
}

void put (Bytes& out, std::uint32_t value, int bytes)
{
    for (int i = 0; i < bytes; ++i)
        out.push_back (static_cast<std::uint8_t> (value >> (8 * i)));
}

Bytes chunk (const char* id, const Bytes& body, bool pad = true)
{
    Bytes out (id, id + 4);
    put (out, static_cast<std::uint32_t> (body.size()), 4);
    out.insert (out.end(), body.begin(), body.end());
    if (pad && (body.size() & 1) != 0)
        out.push_back (0);
    return out;
}

Bytes riff (std::initializer_list<Bytes> chunks, const char* form = "WAVE")
{
    Bytes body (form, form + 4);
    for (const auto& c : chunks)
        body.insert (body.end(), c.begin(), c.end());
    return chunk ("RIFF", body);
}

Bytes fmt (std::uint32_t tag, std::uint32_t channels, std::uint32_t rate, std::uint32_t bits, int blockAlign = -1)
{
    const auto align = blockAlign >= 0 ? static_cast<std::uint32_t> (blockAlign) : channels * bits / 8;
    Bytes b;
    put (b, tag, 2);
    put (b, channels, 2);
    put (b, rate, 4);
    put (b, rate * align, 4);
    put (b, align, 2);
    put (b, bits, 2);
    return chunk ("fmt ", b);
}

Bytes extensibleFmt (std::uint32_t subTag, std::uint32_t channels, std::uint32_t bits, std::uint32_t validBits,
                     bool goodGuid = true)
{
    Bytes b;
    put (b, 0xfffe, 2);
    put (b, channels, 2);
    put (b, 48000, 4);
    put (b, 48000 * channels * bits / 8, 4);
    put (b, channels * bits / 8, 2);
    put (b, bits, 2);
    put (b, 22, 2);
    put (b, validBits, 2);
    put (b, 0, 4); // channel mask
    put (b, subTag, 2);
    const Bytes tail { 0, 0, 0, 0, 0x10, 0, 0x80, 0, 0, 0xaa, 0, 0x38, 0x9b,
                       static_cast<std::uint8_t> (goodGuid ? 0x71 : 0x72) };
    b.insert (b.end(), tail.begin(), tail.end());
    return chunk ("fmt ", b);
}

AudioBuffer mono (std::vector<float> samples, double rate = 48000.0)
{
    return { rate, { std::move (samples) } };
}

std::vector<std::uint32_t> bitsOf (const std::vector<float>& samples)
{
    std::vector<std::uint32_t> out;
    out.reserve (samples.size());
    for (float x : samples)
        out.push_back (std::bit_cast<std::uint32_t> (x));
    return out;
}

// Writes, reads back, writes again: samples must match bit for bit and both files byte for byte.
void checkRoundTrip (const AudioBuffer& audio, SampleFormat format, const std::string& name)
{
    const auto first = tmp (name + "-a.wav");
    const auto second = tmp (name + "-b.wav");
    writeWav (first, audio, format);
    const auto read = readWav (first);

    REQUIRE (read.format == format);
    REQUIRE (read.audio.sampleRate == audio.sampleRate);
    REQUIRE (read.audio.channels.size() == audio.channels.size());
    for (std::size_t c = 0; c < audio.channels.size(); ++c)
        REQUIRE (bitsOf (read.audio.channels[c]) == bitsOf (audio.channels[c]));

    writeWav (second, read.audio, format);
    REQUIRE (slurp (first) == slurp (second));
}

void checkReadFails (const std::string& name, const Bytes& bytes, const std::string& message)
{
    const auto path = tmp (name + ".wav");
    dump (path, bytes);
    INFO (name);
    REQUIRE_THROWS_MATCHES (readWav (path), std::runtime_error, MessageMatches (ContainsSubstring (message)));
}

} // namespace

TEST_CASE ("PCM16 round trip is exact over all 65536 values", "[wav]")
{
    std::vector<float> all;
    for (int i = -32768; i <= 32767; ++i)
        all.push_back (static_cast<float> (i) / 32768.0f);

    checkRoundTrip (mono (all), SampleFormat::Pcm16, "pcm16-mono");

    auto reversed = all;
    std::reverse (reversed.begin(), reversed.end());
    checkRoundTrip ({ 44100.0, { all, reversed } }, SampleFormat::Pcm16, "pcm16-stereo");
}

TEST_CASE ("PCM24 round trip is exact on edges and pseudo-random values", "[wav]")
{
    std::vector<std::int32_t> values { -8388608, -8388607, -65536, -32769, -32768, -257, -256, -1, 0,
                                       1,        255,      256,    32767,  32768,  65535, 8388606, 8388607 };
    std::mt19937 rng (0x1234); // the engine's sequence is fixed by the standard, unlike distributions
    for (int i = 0; i < 100000; ++i)
        values.push_back (static_cast<std::int32_t> (rng() >> 8) - 8388608);

    std::vector<float> left, right;
    for (auto v : values)
    {
        left.push_back (static_cast<float> (v) / 8388608.0f);
        right.push_back (static_cast<float> (-1 - v) / 8388608.0f);
    }

    checkRoundTrip (mono (left, 96000.0), SampleFormat::Pcm24, "pcm24-mono");
    checkRoundTrip ({ 192000.0, { left, right } }, SampleFormat::Pcm24, "pcm24-stereo");
}

TEST_CASE ("Float32 round trip copies every bit pattern", "[wav]")
{
    std::vector<float> patterns;
    for (std::uint32_t bits : { 0x00000000u, 0x80000000u, 0x00000001u, 0x807fffffu, 0x00800000u, 0x3f800000u,
                                0xbf800001u, 0x7f7fffffu, 0x7f800000u, 0xff800000u, 0x7fc00000u, 0x7f800001u,
                                0xffc12345u, 0x42c80000u })
        patterns.push_back (std::bit_cast<float> (bits));

    std::mt19937 rng (0x5678);
    for (int i = 0; i < 100000; ++i)
        patterns.push_back (std::bit_cast<float> (static_cast<std::uint32_t> (rng())));

    checkRoundTrip (mono (patterns), SampleFormat::Float32, "float-mono");

    auto reversed = patterns;
    std::reverse (reversed.begin(), reversed.end());
    checkRoundTrip ({ 88200.0, { patterns, reversed } }, SampleFormat::Float32, "float-stereo");
}

TEST_CASE ("One to eight channels keep their order, and empty audio is valid", "[wav]")
{
    for (std::size_t channels = 1; channels <= 8; ++channels)
    {
        AudioBuffer audio { 48000.0, {} };
        for (std::size_t c = 0; c < channels; ++c)
            audio.channels.push_back (std::vector<float> (3, static_cast<float> (c) / 16.0f));
        checkRoundTrip (audio, SampleFormat::Pcm24, "channels-" + std::to_string (channels));
    }
    checkRoundTrip (mono ({}), SampleFormat::Pcm16, "empty");
}

TEST_CASE ("Written headers are canonical and odd data is padded", "[wav]")
{
    const auto pcmPath = tmp ("canonical-pcm.wav");
    writeWav (pcmPath, mono ({ -1.0f }, 47999.6), SampleFormat::Pcm24);
    // Rate rounded to 48000, one 3-byte sample and its pad byte.
    REQUIRE (slurp (pcmPath) == riff ({ fmt (1, 1, 48000, 24), chunk ("data", { 0x00, 0x00, 0x80 }) }));

    const auto floatPath = tmp ("canonical-float.wav");
    writeWav (floatPath, mono ({ 1.0f }), SampleFormat::Float32);

    auto format = fmt (3, 1, 48000, 32);
    format[4] = 18;
    format.push_back (0);
    format.push_back (0);
    REQUIRE (slurp (floatPath)
             == riff ({ format, chunk ("fact", { 1, 0, 0, 0 }), chunk ("data", { 0, 0, 0x80, 0x3f }) }));
}

TEST_CASE ("PCM rounds to nearest, clips out-of-range values and writes NaN as zero", "[wav]")
{
    constexpr float kInf = std::numeric_limits<float>::infinity();
    constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();

    for (auto [format, scale, name] : { std::tuple { SampleFormat::Pcm16, 32768.0f, "clip16" },
                                        std::tuple { SampleFormat::Pcm24, 8388608.0f, "clip24" } })
    {
        const float top = (scale - 1.0f) / scale;
        const auto path = tmp (std::string (name) + ".wav");
        writeWav (path,
                  mono ({ 1.0f, 2.0f, kInf, 1.0e30f, -1.0f, -2.0f, -kInf, kNaN, -0.0f,
                          0.25f / scale, 0.75f / scale, -0.75f / scale }),
                  format);
        const auto read = readWav (path);
        const std::vector<float> expected { top,   top,   top,  top,  -1.0f,        -1.0f,
                                            -1.0f, 0.0f,  0.0f, 0.0f, 1.0f / scale, -1.0f / scale };
        REQUIRE (bitsOf (read.audio.channels[0]) == bitsOf (expected));
    }
}

TEST_CASE ("Unknown chunks, odd padding and a missing final pad byte are accepted", "[wav]")
{
    const Bytes data { 0x00, 0x40, 0x00, 0xc0 }; // +0.5, -0.5
    const auto list = chunk ("LIST", { 'I', 'N', 'F', 'O', 'x' });
    const auto junk = chunk ("JUNK", { 1, 2, 3 });

    const auto path = tmp ("chunks.wav");
    dump (path, riff ({ junk, fmt (1, 1, 22050, 16), list, chunk ("data", data), list }));
    auto read = readWav (path);
    REQUIRE (read.format == SampleFormat::Pcm16);
    REQUIRE (read.audio.sampleRate == 22050.0);
    REQUIRE (read.audio.channels == std::vector<std::vector<float>> { { 0.5f, -0.5f } });

    const auto unpadded = tmp ("unpadded.wav");
    dump (unpadded, riff ({ fmt (1, 1, 48000, 24), chunk ("data", { 0x00, 0x00, 0x40 }, false) }));
    read = readWav (unpadded);
    REQUIRE (read.audio.channels == std::vector<std::vector<float>> { { 0.5f } });
}

TEST_CASE ("WAVE_FORMAT_EXTENSIBLE is read for the three formats", "[wav]")
{
    const auto path16 = tmp ("ext16.wav");
    dump (path16, riff ({ extensibleFmt (1, 2, 16, 16), chunk ("data", { 0x00, 0x40, 0x00, 0xc0 }) }));
    auto read = readWav (path16);
    REQUIRE (read.format == SampleFormat::Pcm16);
    REQUIRE (read.audio.channels == std::vector<std::vector<float>> { { 0.5f }, { -0.5f } });

    const auto path24 = tmp ("ext24.wav");
    dump (path24, riff ({ extensibleFmt (1, 1, 24, 24), chunk ("data", { 0x00, 0x00, 0xc0 }) }));
    read = readWav (path24);
    REQUIRE (read.format == SampleFormat::Pcm24);
    REQUIRE (read.audio.channels == std::vector<std::vector<float>> { { -0.5f } });

    const auto pathFloat = tmp ("ext32.wav");
    dump (pathFloat, riff ({ extensibleFmt (3, 1, 32, 32), chunk ("data", { 0, 0, 0x80, 0x3f }) }));
    read = readWav (pathFloat);
    REQUIRE (read.format == SampleFormat::Float32);
    REQUIRE (read.audio.channels == std::vector<std::vector<float>> { { 1.0f } });
}

TEST_CASE ("Invalid and unsupported files are refused with a clear message", "[wav]")
{
    const Bytes four (4, 0);
    const auto data = chunk ("data", four);
    const auto good = fmt (1, 1, 48000, 16);

    REQUIRE_THROWS_MATCHES (readWav (tmp ("does-not-exist.wav")), std::runtime_error,
                            MessageMatches (ContainsSubstring ("cannot open")));

    checkReadFails ("empty-file", {}, "not a RIFF/WAVE");
    checkReadFails ("text", Bytes (64, 'a'), "not a RIFF/WAVE");
    checkReadFails ("avi", riff ({ good, data }, "AVI "), "not a RIFF/WAVE");
    checkReadFails ("no-fmt", riff ({ chunk ("LIST", four) }), "missing fmt");
    checkReadFails ("data-first", riff ({ data, good }), "missing fmt chunk before data");
    checkReadFails ("no-data", riff ({ good }), "missing data");
    checkReadFails ("short-fmt", riff ({ chunk ("fmt ", four), data }), "fmt chunk too short");

    checkReadFails ("pcm32", riff ({ fmt (1, 1, 48000, 32), data }), "PCM 32");
    checkReadFails ("pcm8", riff ({ fmt (1, 1, 48000, 8), data }), "PCM 8");
    checkReadFails ("float64", riff ({ fmt (3, 1, 48000, 64), data }), "float 64");
    checkReadFails ("adpcm", riff ({ fmt (2, 1, 48000, 4, 256), data }), "compressed");

    checkReadFails ("align", riff ({ fmt (1, 2, 48000, 16, 2), data }), "block align");
    checkReadFails ("rate", riff ({ fmt (1, 1, 0, 16), data }), "sample rate is zero");
    checkReadFails ("channels0", riff ({ fmt (1, 0, 48000, 16), data }), "channel count");
    checkReadFails ("channels9", riff ({ fmt (1, 9, 48000, 16), data }), "channel count");
    checkReadFails ("partial-frame", riff ({ fmt (1, 2, 48000, 16), chunk ("data", Bytes (6, 0)) }),
                    "whole number of frames");

    checkReadFails ("ext-short", riff ({ fmt (0xfffe, 1, 48000, 16), data }), "extensible fmt chunk too short");
    checkReadFails ("ext-guid", riff ({ extensibleFmt (1, 1, 16, 16, false), data }), "GUID");
    checkReadFails ("ext-valid", riff ({ extensibleFmt (1, 1, 24, 20), data }), "20 valid bits");
    checkReadFails ("ext-pcm32", riff ({ extensibleFmt (1, 1, 32, 32), data }), "PCM 32");

    // Data announced as 4 bytes, but the file stops after 2.
    auto truncated = riff ({ good, data });
    truncated.resize (truncated.size() - 2);
    checkReadFails ("truncated", truncated, "truncated data chunk");

    // Absurd sizes must be rejected from the file size, without allocating.
    Bytes huge { 'd', 'a', 't', 'a', 0xff, 0xff, 0xff, 0xff, 0, 0 };
    checkReadFails ("huge-data", riff ({ good, huge }), "truncated data chunk");
    huge[0] = 'J';
    checkReadFails ("huge-chunk", riff ({ good, huge }), "chunk size exceeds");
}

TEST_CASE ("Writing refuses what cannot be a WAV file", "[wav]")
{
    const auto path = tmp ("write-errors.wav");
    auto throwsWith = [&] (const AudioBuffer& audio, const std::string& message)
    {
        INFO (message);
        REQUIRE_THROWS_MATCHES (writeWav (path, audio, SampleFormat::Pcm16), std::runtime_error,
                                MessageMatches (ContainsSubstring (message)));
    };

    throwsWith ({ 48000.0, {} }, "no channel");
    throwsWith ({ 48000.0, { { 0.0f, 0.0f }, { 0.0f } } }, "different lengths");
    throwsWith ({ 48000.0, std::vector<std::vector<float>> (9, { 0.0f }) }, "too many channels");
    throwsWith (mono ({ 0.0f }, 0.0), "sample rate");
    throwsWith (mono ({ 0.0f }, std::numeric_limits<double>::quiet_NaN()), "sample rate");
    throwsWith (mono ({ 0.0f }, 1.0e12), "sample rate");
    REQUIRE_FALSE (std::filesystem::exists (path));

    REQUIRE_THROWS_AS (writeWav (tmp ("no-such-dir") / "x.wav", mono ({ 0.0f }), SampleFormat::Pcm16),
                       std::runtime_error);
}
