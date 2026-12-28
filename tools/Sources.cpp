// SPDX-License-Identifier: AGPL-3.0-only
// Everything is a function of time in seconds, never of the sample index, so that rates describe one sound.
#include "Sources.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <stdexcept>
#include <vector>

namespace converse::tools
{
namespace
{

constexpr double kTwoPi = 2.0 * std::numbers::pi;
constexpr double kPeakAmplitude = 0.501187; // -6 dBFS
// The normalisation peak is always measured on this grid: one gain for every output rate.
constexpr double kReferenceRateHz = 48000.0;
constexpr double kMinRateHz = 8000.0;
constexpr double kMaxRateHz = 384000.0;
constexpr double kMaxSeconds = 600.0;

constexpr double kMaxHarmonicHz = 18000.0;
constexpr double kNyquistGuardRatio = 0.45; // only bites below 40 kHz, where partials would alias
constexpr double kEndFadeSeconds = 0.005;   // for buffers that cut through the material
constexpr double kIndexTolerance = 1.0e-7;  // absorbs the rounding of onset * rate

constexpr std::uint64_t kNoiseSeed = 0x436f6e7665727365ULL;

// Phrase: a 4 s block is two bars of 4/4 at 120 BPM, notes only in the first one.
constexpr double kPhraseBlockSeconds = 4.0;
constexpr int kNotesPerBlock = 5;
constexpr std::array<double, kNotesPerBlock> kNoteOnsetSeconds { 0.0, 0.375, 0.75, 1.25, 1.75 };
constexpr std::array<double, kNotesPerBlock> kNoteLengthSeconds { 0.35, 0.3, 0.45, 0.4, 0.55 };
constexpr std::array<std::array<double, kNotesPerBlock>, 2> kNoteHz {
    std::array<double, kNotesPerBlock> { 220.0, 329.63, 440.0, 392.0, 261.63 },
    std::array<double, kNotesPerBlock> { 146.83, 293.66, 659.26, 523.25, 196.0 }
};
constexpr double kNoteAttackSeconds = 0.004;
constexpr double kNoteReleaseSeconds = 0.08;
constexpr double kNoteLevelDecayPerSecond = 2.5;
constexpr double kNoteBrightnessDecayPerSecond = 2.0; // added per harmonic rank
constexpr double kNoteCutoffHz = 2500.0;
constexpr int kNoteMaxHarmonics = 48;
constexpr double kNotePanOffset = 0.1;

// Percussion.
constexpr double kBarSeconds = 2.0;
constexpr double kHitAttackSeconds = 0.0015;
constexpr double kSnareOnsetSeconds = 0.1;
constexpr double kSnareLengthSeconds = 0.35;
constexpr double kSnareFadeSeconds = 0.05;
constexpr std::array<double, 2> kSnareModeHz { 180.0, 330.0 };
constexpr std::array<double, 2> kSnareModeLevel { 0.7, 0.4 };
constexpr std::array<double, 2> kSnareModeDecaySeconds { 0.07, 0.045 };
constexpr double kSnareDropRatio = 0.25;
constexpr double kSnareDropSeconds = 0.012;
constexpr double kSnareNoiseLevel = 0.2; // RMS
constexpr double kSnareNoiseDecaySeconds = 0.065;
constexpr double kSnareNoiseLowHz = 200.0;
constexpr double kSnareNoiseHighHz = 14000.0;
constexpr double kSnareNoiseTiltHz = 6000.0;
constexpr int kSnarePartials = 600;

constexpr double kKickHz = 52.0;
constexpr double kKickDropRatio = 2.2;
constexpr double kKickDropSeconds = 0.025;
constexpr double kKickDecaySeconds = 0.11;
constexpr double kKickLengthSeconds = 0.4;
constexpr double kKickFadeSeconds = 0.08;
constexpr double kKickLevel = 1.3;

constexpr double kHatLowHz = 6000.0;
constexpr double kHatHighHz = 14000.0;
constexpr double kHatTiltHz = 12000.0;
constexpr int kHatPartials = 320;
constexpr double kHatDecaySeconds = 0.018;
constexpr double kHatLengthSeconds = 0.09;
constexpr double kHatFadeSeconds = 0.02;
constexpr double kHatLevel = 0.1; // RMS
constexpr double kHatOffbeatGain = 0.6;
constexpr double kSwingSeconds = 0.02;
constexpr double kGhostOnsetSeconds = 1.635; // its tail must end inside the bar
constexpr double kGhostGain = 0.2;

// Pad.
constexpr std::array<double, 4> kPadHz { 130.81, 196.0, 329.63, 493.88 };
constexpr std::array<double, 2> kPadDetuneRatios { 0.9975, 1.0028 };
constexpr int kPadHarmonics = 14;
constexpr double kPadRolloffExponent = 1.7;
constexpr double kPadFadeInSeconds = 1.0;
constexpr double kPadFadeOutSeconds = 1.5;

// Pluck: A minor, a 4 s block of two gestures. The first one is over before 1.3 s.
constexpr double kPluckBlockSeconds = 4.0;
constexpr int kPluckNotesPerBlock = 8;
constexpr std::array<double, kPluckNotesPerBlock> kPluckOnsetSeconds { 0.0, 0.25, 0.5, 1.0,
                                                                       2.0, 2.375, 2.75, 3.25 };
constexpr std::array<double, kPluckNotesPerBlock> kPluckLengthSeconds { 0.2, 0.15, 0.25, 0.25,
                                                                        0.15, 0.1, 0.2, 0.25 };
constexpr std::array<double, kPluckNotesPerBlock> kPluckHz { 440.0, 523.25, 659.26, 493.88,
                                                             587.33, 783.99, 880.0, 329.63 };
constexpr double kPluckAttackSeconds = 0.002;
constexpr double kPluckReleaseSeconds = 0.03;
constexpr double kPluckLevelDecayPerSecond = 12.0;
constexpr double kPluckBrightnessDecayPerSecondPerHz = 0.0015;

// splitmix64: the standard distributions differ between libraries.
struct Random
{
    std::uint64_t state;

    double next() noexcept // [0, 1)
    {
        state += 0x9e3779b97f4a7c15ULL;
        auto z = state;
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
        z ^= z >> 31;
        return static_cast<double> (z >> 11) * 0x1.0p-53;
    }
};

double smoothStep (double x) noexcept // raised cosine from 0 to 1
{
    return 0.5 - 0.5 * std::cos (std::numbers::pi * std::clamp (x, 0.0, 1.0));
}

struct Partial
{
    double hz, amplitude, phase, decayPerSecond;
};

// A set of sinusoids run by phasor rotation, several at a time so that the compiler can vectorise.
class Bank
{
public:
    Bank (const std::vector<Partial>& partials, double sampleRate, double startSeconds)
    {
        const auto size = (partials.size() + kLanes - 1) / kLanes * kLanes;
        re_.assign (size, 0.0);
        im_.assign (size, 0.0);
        cos_.assign (size, 0.0);
        sin_.assign (size, 0.0);

        for (std::size_t i = 0; i < partials.size(); ++i)
        {
            const auto& p = partials[i];
            if (p.hz >= kNyquistGuardRatio * sampleRate)
                continue;

            const auto angle = p.phase + kTwoPi * p.hz * startSeconds;
            const auto level = p.amplitude * std::exp (-p.decayPerSecond * startSeconds);
            const auto step = kTwoPi * p.hz / sampleRate;
            const auto decay = std::exp (-p.decayPerSecond / sampleRate);
            re_[i] = level * std::cos (angle);
            im_[i] = level * std::sin (angle);
            cos_[i] = decay * std::cos (step);
            sin_[i] = decay * std::sin (step);
        }
    }

    double next() noexcept
    {
        std::array<double, kLanes> sum {};
        for (std::size_t i = 0; i < re_.size(); i += kLanes)
        {
            for (std::size_t k = 0; k < kLanes; ++k)
            {
                const auto re = re_[i + k];
                const auto im = im_[i + k];
                sum[k] += im;
                re_[i + k] = re * cos_[i + k] - im * sin_[i + k];
                im_[i + k] = im * cos_[i + k] + re * sin_[i + k];
            }
        }

        double total = 0.0;
        for (const auto v : sum)
            total += v;
        return total;
    }

private:
    static constexpr std::size_t kLanes = 8;
    std::vector<double> re_, im_, cos_, sin_;
};

struct Canvas
{
    double sampleRate;
    std::vector<double> left, right;

    // Calls fn (frame, seconds since onset) for the frames of [onset, onset + length).
    template <typename Fn>
    void forEach (double onset, double length, Fn&& fn) const
    {
        const auto index = [this] (double seconds)
        {
            const auto i = std::ceil (seconds * sampleRate - kIndexTolerance);
            return static_cast<std::size_t> (std::clamp (i, 0.0, static_cast<double> (left.size())));
        };

        const auto end = index (onset + length);
        for (auto n = index (onset); n < end; ++n)
            fn (n, static_cast<double> (n) / sampleRate - onset);
    }

    double firstOffset (double onset) const noexcept
    {
        return std::ceil (onset * sampleRate - kIndexTolerance) / sampleRate - onset;
    }
};

std::vector<Partial> noisePartials (int count, double lowHz, double highHz, double tiltHz,
                                    double rms, std::uint64_t seed)
{
    Random random { seed };
    std::vector<Partial> partials (static_cast<std::size_t> (count));
    const auto slot = (highHz - lowHz) / count;
    double power = 0.0;

    for (int i = 0; i < count; ++i)
    {
        auto& p = partials[static_cast<std::size_t> (i)];
        p.hz = lowHz + slot * (i + random.next()); // one per slot: no holes in the spectrum
        p.amplitude = 1.0 / (1.0 + (p.hz / tiltHz) * (p.hz / tiltHz));
        p.phase = kTwoPi * random.next();
        p.decayPerSecond = 0.0;
        power += 0.5 * p.amplitude * p.amplitude;
    }

    for (auto& p : partials)
        p.amplitude *= rms / std::sqrt (power);
    return partials;
}

double hitEnvelope (double t, double decaySeconds, double length, double fadeSeconds) noexcept
{
    return smoothStep (t / kHitAttackSeconds) * std::exp (-t / decaySeconds)
           * smoothStep ((length - t) / fadeSeconds);
}

// Phase of a sine whose pitch starts at hz * (1 + ratio) and falls back to hz.
double droppingSine (double t, double hz, double ratio, double dropSeconds) noexcept
{
    return std::sin (kTwoPi * hz * (t + ratio * dropSeconds * (1.0 - std::exp (-t / dropSeconds))));
}

void addNoise (Canvas& canvas, const std::vector<Partial>& partials, double onset, double gain,
               double decaySeconds, double length, double fadeSeconds)
{
    Bank bank (partials, canvas.sampleRate, canvas.firstOffset (onset));
    canvas.forEach (onset, length, [&] (std::size_t n, double t)
    {
        const auto v = gain * bank.next() * hitEnvelope (t, decaySeconds, length, fadeSeconds);
        canvas.left[n] += v;
        canvas.right[n] += v;
    });
}

void addSnare (Canvas& canvas, const std::vector<Partial>& noise, double onset, double gain)
{
    canvas.forEach (onset, kSnareLengthSeconds, [&] (std::size_t n, double t)
    {
        double v = 0.0;
        for (std::size_t m = 0; m < kSnareModeHz.size(); ++m)
            v += kSnareModeLevel[m] * droppingSine (t, kSnareModeHz[m], kSnareDropRatio, kSnareDropSeconds)
                 * hitEnvelope (t, kSnareModeDecaySeconds[m], kSnareLengthSeconds, kSnareFadeSeconds);
        canvas.left[n] += gain * v;
        canvas.right[n] += gain * v;
    });
    addNoise (canvas, noise, onset, gain, kSnareNoiseDecaySeconds, kSnareLengthSeconds, kSnareFadeSeconds);
}

void addKick (Canvas& canvas, double onset, double gain)
{
    canvas.forEach (onset, kKickLengthSeconds, [&] (std::size_t n, double t)
    {
        const auto v = gain * kKickLevel * droppingSine (t, kKickHz, kKickDropRatio, kKickDropSeconds)
                       * hitEnvelope (t, kKickDecaySeconds, kKickLengthSeconds, kKickFadeSeconds);
        canvas.left[n] += v;
        canvas.right[n] += v;
    });
}

std::vector<Partial> snareNoise()
{
    return noisePartials (kSnarePartials, kSnareNoiseLowHz, kSnareNoiseHighHz, kSnareNoiseTiltHz,
                          kSnareNoiseLevel, kNoiseSeed);
}

void renderPhrase (Canvas& canvas, double seconds)
{
    for (int block = 0; block * kPhraseBlockSeconds < seconds; ++block)
    {
        for (std::size_t note = 0; note < kNotesPerBlock; ++note)
        {
            const auto onset = block * kPhraseBlockSeconds + kNoteOnsetSeconds[note];
            const auto length = kNoteLengthSeconds[note];
            const auto hz = kNoteHz[static_cast<std::size_t> (block % 2)][note];

            std::vector<Partial> partials;
            for (int h = 1; h <= kNoteMaxHarmonics && h * hz < kMaxHarmonicHz; ++h)
            {
                const auto ratio = h * hz / kNoteCutoffHz;
                partials.push_back ({ h * hz, 1.0 / (h * (1.0 + ratio * ratio)), 0.0,
                                      kNoteLevelDecayPerSecond + kNoteBrightnessDecayPerSecond * (h - 1) });
            }

            Bank bank (partials, canvas.sampleRate, canvas.firstOffset (onset));
            const auto pan = note % 2 == 0 ? kNotePanOffset : -kNotePanOffset;
            canvas.forEach (onset, length, [&] (std::size_t n, double t)
            {
                const auto v = bank.next() * smoothStep (t / kNoteAttackSeconds)
                               * smoothStep ((length - t) / kNoteReleaseSeconds);
                canvas.left[n] += v * (1.0 - pan);
                canvas.right[n] += v * (1.0 + pan);
            });
        }
    }
}

void renderDrums (Canvas& canvas, double seconds)
{
    const auto snare = snareNoise();
    const auto hat = noisePartials (kHatPartials, kHatLowHz, kHatHighHz, kHatTiltHz, kHatLevel,
                                    kNoiseSeed + 1);

    for (int bar = 0; bar * kBarSeconds < seconds; ++bar)
    {
        const auto start = bar * kBarSeconds;
        for (const auto onset : { 0.0, 0.75, 1.0 })
            addKick (canvas, start + onset, 1.0);
        for (const auto onset : { 0.5, 1.5 })
            addSnare (canvas, snare, start + onset, 1.0);
        addSnare (canvas, snare, start + kGhostOnsetSeconds, kGhostGain);

        for (int eighth = 0; eighth < 8; ++eighth)
        {
            const bool offbeat = eighth % 2 != 0;
            addNoise (canvas, hat, start + 0.25 * eighth + (offbeat ? kSwingSeconds : 0.0),
                      offbeat ? kHatOffbeatGain : 1.0, kHatDecaySeconds, kHatLengthSeconds, kHatFadeSeconds);
        }
    }
}

void renderPad (Canvas& canvas, double seconds)
{
    Random random { kNoiseSeed + 2 };
    std::array<std::vector<Partial>, 2> partials;

    for (auto& channel : partials)
        for (const auto note : kPadHz)
            for (const auto detune : kPadDetuneRatios)
                for (int h = 1; h <= kPadHarmonics && h * note * detune < kMaxHarmonicHz; ++h)
                    channel.push_back ({ h * note * detune, std::pow (h, -kPadRolloffExponent),
                                         kTwoPi * random.next(), 0.0 });

    Bank left (partials[0], canvas.sampleRate, 0.0);
    Bank right (partials[1], canvas.sampleRate, 0.0);
    // Short pads keep the proportion of the two fades.
    const auto scale = std::min (1.0, seconds / (kPadFadeInSeconds + kPadFadeOutSeconds));
    const auto fadeIn = kPadFadeInSeconds * scale;
    const auto fadeOut = kPadFadeOutSeconds * scale;

    canvas.forEach (0.0, seconds, [&] (std::size_t n, double t)
    {
        const auto envelope = smoothStep (t / fadeIn) * smoothStep ((seconds - t) / fadeOut);
        canvas.left[n] = envelope * left.next();
        canvas.right[n] = envelope * right.next();
    });
}

void renderPluck (Canvas& canvas, double seconds)
{
    for (int block = 0; block * kPluckBlockSeconds < seconds; ++block)
    {
        for (std::size_t note = 0; note < kPluckNotesPerBlock; ++note)
        {
            const auto onset = block * kPluckBlockSeconds + kPluckOnsetSeconds[note];
            const auto length = kPluckLengthSeconds[note];
            const auto hz = kPluckHz[note];

            std::vector<Partial> partials;
            for (int h = 1; h * hz < kMaxHarmonicHz; ++h) // sawtooth series
                partials.push_back ({ h * hz, 1.0 / h, 0.0,
                                      kPluckLevelDecayPerSecond + kPluckBrightnessDecayPerSecondPerHz * h * hz });

            Bank bank (partials, canvas.sampleRate, canvas.firstOffset (onset));
            const auto pan = note % 2 == 0 ? kNotePanOffset : -kNotePanOffset;
            canvas.forEach (onset, length, [&] (std::size_t n, double t)
            {
                const auto v = bank.next() * smoothStep (t / kPluckAttackSeconds)
                               * smoothStep ((length - t) / kPluckReleaseSeconds);
                canvas.left[n] += v * (1.0 - pan);
                canvas.right[n] += v * (1.0 + pan);
            });
        }
    }
}

Canvas render (Source source, double sampleRate, double seconds)
{
    const auto frames = static_cast<std::size_t> (std::llround (seconds * sampleRate));
    Canvas canvas { sampleRate, std::vector<double> (frames, 0.0), std::vector<double> (frames, 0.0) };

    switch (source)
    {
        case Source::Phrase: renderPhrase (canvas, seconds); break;
        case Source::Snare: addSnare (canvas, snareNoise(), kSnareOnsetSeconds, 1.0); break;
        case Source::Drums: renderDrums (canvas, seconds); break;
        case Source::Pad: renderPad (canvas, seconds); break;
        case Source::Pluck: renderPluck (canvas, seconds); break;
    }

    canvas.forEach (seconds - kEndFadeSeconds, kEndFadeSeconds, [&] (std::size_t n, double t)
    {
        const auto gain = smoothStep ((kEndFadeSeconds - t) / kEndFadeSeconds);
        canvas.left[n] *= gain;
        canvas.right[n] *= gain;
    });
    return canvas;
}

double peakOf (const Canvas& canvas) noexcept
{
    double peak = 0.0;
    for (const auto* channel : { &canvas.left, &canvas.right })
        for (const auto v : *channel)
            peak = std::max (peak, std::abs (v));
    return peak;
}

} // namespace

std::optional<Source> sourceFromName (std::string_view name)
{
    if (name == "phrase") return Source::Phrase;
    if (name == "snare") return Source::Snare;
    if (name == "drums") return Source::Drums;
    if (name == "pad") return Source::Pad;
    if (name == "pluck") return Source::Pluck;
    return std::nullopt;
}

double defaultSeconds (Source source) noexcept
{
    switch (source)
    {
        case Source::Phrase: return 8.0;
        case Source::Snare: return 2.0;
        case Source::Drums: return 8.0;
        case Source::Pad: return 10.0;
        case Source::Pluck: return 8.0;
    }
    return 8.0;
}

AudioBuffer makeSource (Source source, double sampleRate, double seconds)
{
    // Written as negations so that NaN is rejected too.
    if (! (sampleRate >= kMinRateHz && sampleRate <= kMaxRateHz))
        throw std::invalid_argument ("sample rate must be between 8000 and 384000 Hz");
    if (! (seconds > 0.0 && seconds <= kMaxSeconds))
        throw std::invalid_argument ("duration must be above 0 and at most 600 seconds");

    const auto canvas = render (source, sampleRate, seconds);
    const auto peak = sampleRate == kReferenceRateHz ? peakOf (canvas)
                                                     : peakOf (render (source, kReferenceRateHz, seconds));
    const auto gain = peak > 0.0 ? kPeakAmplitude / peak : 1.0;

    AudioBuffer buffer;
    buffer.sampleRate = sampleRate;
    for (const auto* channel : { &canvas.left, &canvas.right })
    {
        auto& out = buffer.channels.emplace_back (channel->size());
        std::transform (channel->begin(), channel->end(), out.begin(),
                        [gain] (double v) { return static_cast<float> (v * gain); });
    }
    return buffer;
}

} // namespace converse::tools
