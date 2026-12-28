// SPDX-License-Identifier: AGPL-3.0-only
#include "Wav.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>
#include <system_error>

namespace converse::tools
{
namespace
{

constexpr std::uint16_t kFormatPcm = 1;
constexpr std::uint16_t kFormatFloat = 3;
constexpr std::uint16_t kFormatExtensible = 0xfffe;
constexpr unsigned kMaxChannels = 8;
constexpr std::size_t kRiffHeaderBytes = 12;   // "RIFF", size, "WAVE"
constexpr std::size_t kChunkHeaderBytes = 8;   // id, size
constexpr std::size_t kFmtBasicBytes = 16;
constexpr std::size_t kFmtExtensibleBytes = 40;
constexpr float kPcm16Scale = 32768.0f;        // 2^15, units per full scale
constexpr float kPcm24Scale = 8388608.0f;      // 2^23, units per full scale

// The 14 bytes shared by every KSDATAFORMAT_SUBTYPE_* GUID, after the two bytes of the format tag.
constexpr std::array<std::uint8_t, 14> kSubFormatGuidTail {
    0x00, 0x00, 0x00, 0x00, 0x10, 0x00, 0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71
};

[[noreturn]] void fail (const std::filesystem::path& path, const std::string& why)
{
    // u8string() cannot throw on Windows for names outside the ANSI code page, unlike string().
    const auto name = path.u8string();
    throw std::runtime_error ("WAV " + std::string (name.begin(), name.end()) + ": " + why);
}

std::uint16_t le16 (const std::uint8_t* p)
{
    return static_cast<std::uint16_t> (p[0] | (p[1] << 8));
}

std::uint32_t le32 (const std::uint8_t* p)
{
    return static_cast<std::uint32_t> (p[0]) | (static_cast<std::uint32_t> (p[1]) << 8)
         | (static_cast<std::uint32_t> (p[2]) << 16) | (static_cast<std::uint32_t> (p[3]) << 24);
}

bool hasId (const std::uint8_t* p, const char* id)
{
    return std::memcmp (p, id, 4) == 0;
}

struct Format
{
    SampleFormat sample;
    unsigned channels;
    std::uint32_t rate;
    std::size_t bytesPerSample;
};

Format parseFormat (const std::filesystem::path& path, const std::uint8_t* p, std::size_t size)
{
    if (size < kFmtBasicBytes)
        fail (path, "fmt chunk too short");

    std::uint16_t tag = le16 (p);
    const unsigned channels = le16 (p + 2);
    const std::uint32_t rate = le32 (p + 4);
    const unsigned blockAlign = le16 (p + 12);
    const unsigned bits = le16 (p + 14);

    if (tag == kFormatExtensible)
    {
        if (size < kFmtExtensibleBytes || le16 (p + 16) < kFmtExtensibleBytes - 18)
            fail (path, "extensible fmt chunk too short");
        if (! std::equal (kSubFormatGuidTail.begin(), kSubFormatGuidTail.end(), p + 26))
            fail (path, "unsupported format: unknown extensible sub-format GUID");
        const unsigned validBits = le16 (p + 18);
        if (validBits != bits)
            fail (path, "unsupported format: " + std::to_string (validBits) + " valid bits in a "
                            + std::to_string (bits) + "-bit container");
        tag = le16 (p + 24);
    }

    SampleFormat sample {};
    if (tag == kFormatPcm && bits == 16)
        sample = SampleFormat::Pcm16;
    else if (tag == kFormatPcm && bits == 24)
        sample = SampleFormat::Pcm24;
    else if (tag == kFormatFloat && bits == 32)
        sample = SampleFormat::Float32;
    else if (tag == kFormatPcm)
        fail (path, "unsupported format: PCM " + std::to_string (bits));
    else if (tag == kFormatFloat)
        fail (path, "unsupported format: float " + std::to_string (bits));
    else
        fail (path, "unsupported format: compressed or unknown format tag " + std::to_string (tag));

    if (channels < 1 || channels > kMaxChannels)
        fail (path, "unsupported channel count " + std::to_string (channels));
    if (rate == 0)
        fail (path, "sample rate is zero");

    const std::size_t bytesPerSample = bits / 8;
    if (blockAlign != channels * bytesPerSample)
        fail (path, "block align does not match channels and bit depth");

    return { sample, channels, rate, bytesPerSample };
}

float decode (const std::uint8_t* p, SampleFormat format)
{
    switch (format)
    {
        case SampleFormat::Pcm16:
            return static_cast<float> (std::bit_cast<std::int16_t> (le16 (p))) / kPcm16Scale;

        case SampleFormat::Pcm24:
        {
            // Placed in the top three bytes so the arithmetic shift extends the sign.
            const std::uint32_t raw = (static_cast<std::uint32_t> (p[0]) << 8)
                                    | (static_cast<std::uint32_t> (p[1]) << 16)
                                    | (static_cast<std::uint32_t> (p[2]) << 24);
            return static_cast<float> (std::bit_cast<std::int32_t> (raw) >> 8) / kPcm24Scale;
        }

        case SampleFormat::Float32:
            break;
    }
    return std::bit_cast<float> (le32 (p));
}

std::int32_t toPcm (float x, float scale)
{
    if (std::isnan (x))
        return 0;
    // Clamp before converting: infinities and large values do not fit in an integer.
    const float scaled = std::clamp (x * scale, -scale, scale - 1.0f);
    return static_cast<std::int32_t> (std::lround (scaled));
}

void put (std::vector<std::uint8_t>& out, std::uint32_t value, std::size_t bytes)
{
    for (std::size_t i = 0; i < bytes; ++i)
        out.push_back (static_cast<std::uint8_t> (value >> (8 * i)));
}

void putId (std::vector<std::uint8_t>& out, const char* id)
{
    for (std::size_t i = 0; i < 4; ++i)
        out.push_back (static_cast<std::uint8_t> (id[i]));
}

} // namespace

WavFile readWav (const std::filesystem::path& path)
{
    std::error_code error;
    const auto fileSize = std::filesystem::file_size (path, error);
    if (error)
        fail (path, "cannot open: " + error.message());
    // A RIFF size field is 32 bits, so nothing larger can be a WAV file.
    if (fileSize > std::numeric_limits<std::uint32_t>::max() + std::uint64_t { kChunkHeaderBytes })
        fail (path, "file larger than 4 GB");

    std::ifstream stream (path, std::ios::binary);
    if (! stream)
        fail (path, "cannot open");

    std::vector<std::uint8_t> bytes (static_cast<std::size_t> (fileSize));
    stream.read (reinterpret_cast<char*> (bytes.data()), static_cast<std::streamsize> (bytes.size()));
    if (static_cast<std::size_t> (stream.gcount()) != bytes.size())
        fail (path, "read error");

    if (bytes.size() < kRiffHeaderBytes || ! hasId (bytes.data(), "RIFF") || ! hasId (bytes.data() + 8, "WAVE"))
        fail (path, "not a RIFF/WAVE file");

    // The RIFF size is not trusted: chunks are bounded by the real file size.
    const std::uint8_t* fmt = nullptr;
    std::size_t fmtSize = 0;
    const std::uint8_t* data = nullptr;
    std::size_t dataSize = 0;

    std::size_t pos = kRiffHeaderBytes;
    while (bytes.size() - pos >= kChunkHeaderBytes && (fmt == nullptr || data == nullptr))
    {
        const std::uint8_t* header = bytes.data() + pos;
        const std::size_t size = le32 (header + 4);
        pos += kChunkHeaderBytes;
        if (size > bytes.size() - pos)
            fail (path, hasId (header, "data") ? "truncated data chunk" : "chunk size exceeds the file");

        if (hasId (header, "fmt "))
        {
            fmt = bytes.data() + pos;
            fmtSize = size;
        }
        else if (hasId (header, "data"))
        {
            if (fmt == nullptr)
                fail (path, "missing fmt chunk before data");
            data = bytes.data() + pos;
            dataSize = size;
        }

        // Chunks are word aligned; the pad byte of the last one is often missing.
        pos = std::min (pos + size + (size & 1), bytes.size());
    }

    if (fmt == nullptr)
        fail (path, "missing fmt chunk");
    if (data == nullptr)
        fail (path, "missing data chunk");

    const Format format = parseFormat (path, fmt, fmtSize);
    const std::size_t frameBytes = format.channels * format.bytesPerSample;
    if (dataSize % frameBytes != 0)
        fail (path, "data chunk does not hold a whole number of frames");

    WavFile file;
    file.format = format.sample;
    file.audio.sampleRate = format.rate;
    file.audio.channels.assign (format.channels, std::vector<float> (dataSize / frameBytes));

    const std::uint8_t* p = data;
    for (std::size_t frame = 0; frame < file.audio.frames(); ++frame)
        for (auto& channel : file.audio.channels)
        {
            channel[frame] = decode (p, format.sample);
            p += format.bytesPerSample;
        }

    return file;
}

void writeWav (const std::filesystem::path& path, const AudioBuffer& audio, SampleFormat format)
{
    const std::size_t channels = audio.channels.size();
    const std::size_t frames = audio.frames();

    if (channels == 0)
        fail (path, "no channel to write");
    if (channels > kMaxChannels)
        fail (path, "too many channels");
    for (const auto& channel : audio.channels)
        if (channel.size() != frames)
            fail (path, "channels have different lengths");

    const bool isFloat = format == SampleFormat::Float32;
    const std::size_t bytesPerSample = isFloat ? 4 : (format == SampleFormat::Pcm24 ? 3 : 2);
    const std::size_t blockAlign = channels * bytesPerSample;
    constexpr std::uint64_t kMaxRiffBytes = std::numeric_limits<std::uint32_t>::max();

    const double rounded = std::round (audio.sampleRate);
    // The byte rate is a 32-bit field too; the negated form also rejects NaN.
    if (! (rounded >= 1.0 && rounded * static_cast<double> (blockAlign) <= static_cast<double> (kMaxRiffBytes)))
        fail (path, "sample rate out of range");
    const auto rate = static_cast<std::uint32_t> (rounded);

    // Float needs the extension size field (18-byte fmt) and a fact chunk.
    const std::size_t fmtBytes = isFloat ? kFmtBasicBytes + 2 : kFmtBasicBytes;
    const std::size_t factBytes = isFloat ? kChunkHeaderBytes + 4 : 0;
    const std::size_t overhead = 4 + kChunkHeaderBytes + fmtBytes + factBytes + kChunkHeaderBytes;

    // Checked by division so that the product cannot overflow before the comparison.
    if (frames > (kMaxRiffBytes - overhead - 1) / blockAlign)
        fail (path, "file would exceed 4 GB");

    const std::size_t dataBytes = frames * blockAlign;
    const std::size_t riffBytes = overhead + dataBytes + (dataBytes & 1);

    std::vector<std::uint8_t> out;
    out.reserve (kChunkHeaderBytes + riffBytes);
    putId (out, "RIFF");
    put (out, static_cast<std::uint32_t> (riffBytes), 4);
    putId (out, "WAVE");
    putId (out, "fmt ");
    put (out, static_cast<std::uint32_t> (fmtBytes), 4);
    put (out, isFloat ? kFormatFloat : kFormatPcm, 2);
    put (out, static_cast<std::uint32_t> (channels), 2);
    put (out, rate, 4);
    put (out, static_cast<std::uint32_t> (rate * blockAlign), 4);
    put (out, static_cast<std::uint32_t> (blockAlign), 2);
    put (out, static_cast<std::uint32_t> (8 * bytesPerSample), 2);

    if (isFloat)
    {
        put (out, 0, 2);
        putId (out, "fact");
        put (out, 4, 4);
        put (out, static_cast<std::uint32_t> (frames), 4);
    }

    putId (out, "data");
    put (out, static_cast<std::uint32_t> (dataBytes), 4);

    const float scale = format == SampleFormat::Pcm16 ? kPcm16Scale : kPcm24Scale;
    for (std::size_t frame = 0; frame < frames; ++frame)
        for (const auto& channel : audio.channels)
            put (out,
                 isFloat ? std::bit_cast<std::uint32_t> (channel[frame])
                         : static_cast<std::uint32_t> (toPcm (channel[frame], scale)),
                 bytesPerSample);

    if ((dataBytes & 1) != 0)
        out.push_back (0);

    std::ofstream stream (path, std::ios::binary | std::ios::trunc);
    if (! stream)
        fail (path, "cannot create");
    stream.write (reinterpret_cast<const char*> (out.data()), static_cast<std::streamsize> (out.size()));
    stream.close();
    if (! stream)
        fail (path, "write error");
}

} // namespace converse::tools
