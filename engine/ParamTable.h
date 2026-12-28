// SPDX-License-Identifier: AGPL-3.0-only
// Structure adapted from Confine, engine/ParamTable.h (commit 1b2580a), AGPL-3.0-only.
// Single source of truth for the 33 parameters of docs/SPEC.md. No JUCE here: the plug-in will wrap this
// table and converse-render reads it. Identifiers are final once released.
#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace converse::params
{

inline constexpr int kVersionHint = 1;

// Special values living inside continuous ranges.
inline constexpr double kLowCutOffBelowHz = 21.0;
inline constexpr double kHighCutOffAboveHz = 19500.0;

// Same order as kAll.
enum class Id : std::size_t
{
    Mode, Time, TimeSync, Feedback, Mix, Drive, Wear, Wobble, LowCut, HighCut, Stereo, Width, Output,
    MotionType, MotionPlace, MotionRate, MotionSync, PhaserDepth, PhaserRes, FilterType, FilterFreq, FilterRes,
    ShiftHz, ShiftDepth, PitchSemi, PitchFine, PitchGrain,
    Duck, DuckDry, DuckSource, DuckThreshold, DuckRelease, Bypass,
    Count
};
inline constexpr std::size_t kCount = static_cast<std::size_t> (Id::Count);

enum class Kind { Float, Integer, Choice, Toggle };
enum class Curve { Linear, Log, SignedCubic, FeedbackSegments };
enum class Format { Milliseconds, Percent, Feedback, Hertz, LowCut, HighCut, Frequency, SignedHertz, Decibels, Semitones, Cents, Choice, Toggle };

inline constexpr std::array<std::string_view, 5> kModeNames { "Clean", "Bucket", "Tape", "Digital", "Diffuse" };
inline constexpr std::array<std::string_view, 3> kStereoNames { "Straight", "Wide", "Ping-pong" };
inline constexpr std::array<std::string_view, 5> kMotionNames { "Off", "Phaser", "Filter", "Shift", "Pitch" };
inline constexpr std::array<std::string_view, 2> kPlaceNames { "Loop", "Post" };
inline constexpr std::array<std::string_view, 3> kFilterNames { "LP", "BP", "Notch" };
inline constexpr std::array<std::string_view, 2> kDuckSourceNames { "Input", "Sidechain" };
// Sorted by duration, so that turning right always lengthens. T: triplet, dot: dotted.
inline constexpr std::array<std::string_view, 22> kTimeSyncNames {
    "Off", "1/64T", "1/64", "1/32T", "1/64.", "1/32", "1/16T", "1/32.", "1/16", "1/8T", "1/16.", "1/8",
    "1/4T", "1/8.", "1/4", "1/2T", "1/4.", "1/2", "1/1T", "1/2.", "1/1", "1/1."
};
// From the slowest movement to the fastest.
inline constexpr std::array<std::string_view, 14> kMotionSyncNames {
    "Off", "4/1", "2/1", "1/1", "1/2.", "1/2", "1/4.", "1/2T", "1/4", "1/8.", "1/4T", "1/8", "1/8T", "1/16"
};

struct Info
{
    std::string_view id;
    std::string_view name;
    Kind kind;
    Curve curve;
    Format format;
    double min;
    double max;
    double def;
    std::span<const std::string_view> choices {};
    int since = kVersionHint;
};

inline constexpr std::array<Info, kCount> kAll { {
    { "mode",           "Mode",             Kind::Choice,  Curve::Linear,           Format::Choice,       0.0,     4.0,     2.0, kModeNames },
    { "time",           "Time",             Kind::Float,   Curve::Log,              Format::Milliseconds, 20.0,    2000.0,  375.0 },
    { "time_sync",      "Time sync",        Kind::Choice,  Curve::Linear,           Format::Choice,       0.0,     21.0,    0.0, kTimeSyncNames },
    { "feedback",       "Feedback",         Kind::Float,   Curve::FeedbackSegments, Format::Feedback,     0.0,     110.0,   68.0 },
    { "mix",            "Mix",              Kind::Float,   Curve::Linear,           Format::Percent,      0.0,     100.0,   35.0 },
    { "drive",          "Drive",            Kind::Float,   Curve::Linear,           Format::Percent,      0.0,     100.0,   30.0 },
    { "wear",           "Wear",             Kind::Float,   Curve::Linear,           Format::Percent,      0.0,     100.0,   55.0 },
    { "wobble",         "Wobble",           Kind::Float,   Curve::Linear,           Format::Percent,      0.0,     100.0,   35.0 },
    { "low_cut",        "Low cut",          Kind::Float,   Curve::Log,              Format::LowCut,       20.0,    1000.0,  20.0 },
    { "high_cut",       "High cut",         Kind::Float,   Curve::Log,              Format::HighCut,      1000.0,  20000.0, 20000.0 },
    { "stereo",         "Stereo",           Kind::Choice,  Curve::Linear,           Format::Choice,       0.0,     2.0,     0.0, kStereoNames },
    { "width",          "Width",            Kind::Float,   Curve::Linear,           Format::Percent,      0.0,     200.0,   100.0 },
    { "output",         "Output",           Kind::Float,   Curve::Linear,           Format::Decibels,     -24.0,   12.0,    0.0 },
    { "motion_type",    "Motion effect",    Kind::Choice,  Curve::Linear,           Format::Choice,       0.0,     4.0,     0.0, kMotionNames },
    { "motion_place",   "Motion place",     Kind::Choice,  Curve::Linear,           Format::Choice,       0.0,     1.0,     0.0, kPlaceNames },
    { "motion_rate",    "Motion rate",      Kind::Float,   Curve::Log,              Format::Hertz,        0.02,    12.0,    0.30 },
    { "motion_sync",    "Motion sync",      Kind::Choice,  Curve::Linear,           Format::Choice,       0.0,     13.0,    0.0, kMotionSyncNames },
    { "phaser_depth",   "Phaser depth",     Kind::Float,   Curve::Linear,           Format::Percent,      0.0,     100.0,   60.0 },
    { "phaser_res",     "Phaser resonance", Kind::Float,   Curve::Linear,           Format::Percent,      0.0,     100.0,   30.0 },
    { "filter_type",    "Filter type",      Kind::Choice,  Curve::Linear,           Format::Choice,       0.0,     2.0,     0.0, kFilterNames },
    { "filter_freq",    "Filter frequency", Kind::Float,   Curve::Log,              Format::Frequency,    80.0,    8000.0,  900.0 },
    { "filter_res",     "Filter resonance", Kind::Float,   Curve::Linear,           Format::Percent,      0.0,     100.0,   45.0 },
    { "shift_hz",       "Shift",            Kind::Float,   Curve::SignedCubic,      Format::SignedHertz,  -1000.0, 1000.0,  35.0 },
    { "shift_depth",    "Shift depth",      Kind::Float,   Curve::Linear,           Format::Percent,      0.0,     100.0,   0.0 },
    { "pitch_semi",     "Pitch semitones",  Kind::Integer, Curve::Linear,           Format::Semitones,    -12.0,   12.0,    12.0 },
    { "pitch_fine",     "Pitch fine",       Kind::Float,   Curve::Linear,           Format::Cents,        -100.0,  100.0,   0.0 },
    { "pitch_grain",    "Pitch grain",      Kind::Float,   Curve::Log,              Format::Milliseconds, 10.0,    120.0,   45.0 },
    { "duck",           "Duck effect",      Kind::Float,   Curve::Linear,           Format::Percent,      0.0,     100.0,   0.0 },
    { "duck_dry",       "Duck dry",         Kind::Float,   Curve::Linear,           Format::Percent,      0.0,     100.0,   0.0 },
    { "duck_source",    "Duck source",      Kind::Choice,  Curve::Linear,           Format::Choice,       0.0,     1.0,     0.0, kDuckSourceNames },
    { "duck_threshold", "Threshold",        Kind::Float,   Curve::Linear,           Format::Decibels,     -60.0,   0.0,     -18.0 },
    { "duck_release",   "Release",          Kind::Float,   Curve::Log,              Format::Milliseconds, 10.0,    3000.0,  150.0 },
    { "bypass",         "Bypass",           Kind::Toggle,  Curve::Linear,           Format::Toggle,       0.0,     1.0,     0.0 },
} };

constexpr std::size_t index (Id id) noexcept { return static_cast<std::size_t> (id); }
constexpr const Info& info (Id id) noexcept { return kAll[index (id)]; }

const Info* find (std::string_view id) noexcept;
std::optional<Id> idOf (std::string_view id) noexcept;

// Clamped to the range; choices, integers and toggles are rounded to the nearest step.
double sanitise (const Info&, double value) noexcept;

double toNormalized (const Info&, double value) noexcept;
double fromNormalized (const Info&, double normalized) noexcept;

// Display text, as in docs/ui/mockup.html.
std::string toText (const Info&, double value);

// Reads what the user typed: unit optional, decimal comma or point. nullopt when the text means nothing.
std::optional<double> fromText (const Info&, std::string_view text);

} // namespace converse::params
