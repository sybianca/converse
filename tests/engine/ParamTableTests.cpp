// SPDX-License-Identifier: AGPL-3.0-only
#include "ParamTable.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
#include <string>
#include <vector>

using namespace converse::params;

namespace
{
struct Row
{
    const char* id;
    const char* name;
    double min, max, def;
    Curve curve;
};

// Copied by hand from the table of docs/SPEC.md, not from ParamTable.h.
constexpr Curve lin = Curve::Linear, lg = Curve::Log;
const Row kSpec[] = {
    { "mode", "Mode", 0, 4, 2, lin },
    { "time", "Time", 20, 2000, 375, lg },
    { "time_sync", "Time sync", 0, 21, 0, lin },
    { "feedback", "Feedback", 0, 110, 68, Curve::FeedbackSegments },
    { "mix", "Mix", 0, 100, 35, lin },
    { "drive", "Drive", 0, 100, 30, lin },
    { "wear", "Wear", 0, 100, 55, lin },
    { "wobble", "Wobble", 0, 100, 35, lin },
    { "low_cut", "Low cut", 20, 1000, 20, lg },
    { "high_cut", "High cut", 1000, 20000, 20000, lg },
    { "stereo", "Stereo", 0, 2, 0, lin },
    { "width", "Width", 0, 200, 100, lin },
    { "output", "Output", -24, 12, 0, lin },
    { "motion_type", "Motion effect", 0, 4, 0, lin },
    { "motion_place", "Motion place", 0, 1, 0, lin },
    { "motion_rate", "Motion rate", 0.02, 12, 0.30, lg },
    { "motion_sync", "Motion sync", 0, 13, 0, lin },
    { "phaser_depth", "Phaser depth", 0, 100, 60, lin },
    { "phaser_res", "Phaser resonance", 0, 100, 30, lin },
    { "filter_type", "Filter type", 0, 2, 0, lin },
    { "filter_freq", "Filter frequency", 80, 8000, 900, lg },
    { "filter_res", "Filter resonance", 0, 100, 45, lin },
    { "shift_hz", "Shift", -1000, 1000, 35, Curve::SignedCubic },
    { "shift_depth", "Shift depth", 0, 100, 0, lin },
    { "pitch_semi", "Pitch semitones", -12, 12, 12, lin },
    { "pitch_fine", "Pitch fine", -100, 100, 0, lin },
    { "pitch_grain", "Pitch grain", 10, 120, 45, lg },
    { "duck", "Duck effect", 0, 100, 0, lin },
    { "duck_dry", "Duck dry", 0, 100, 0, lin },
    { "duck_source", "Duck source", 0, 1, 0, lin },
    { "duck_threshold", "Threshold", -60, 0, -18, lin },
    { "duck_release", "Release", 10, 3000, 150, lg },
    { "bypass", "Bypass", 0, 1, 0, lin },
};

const Info& get (const char* id)
{
    const Info* p = find (id);
    REQUIRE (p != nullptr);
    return *p;
}

std::string show (const char* id, double v) { return toText (get (id), v); }
std::optional<double> read (const char* id, const char* text) { return fromText (get (id), text); }

double value (const char* id, const char* text)
{
    const auto r = read (id, text);
    INFO (id << " <- '" << text << "'");
    REQUIRE (r.has_value());
    return *r;
}

// "1/8T" in whole notes.
double noteLength (std::string_view s)
{
    const std::string name (s);
    const auto slash = name.find ('/');
    REQUIRE (slash != std::string::npos);
    double length = std::stod (name.substr (0, slash)) / std::stod (name.substr (slash + 1));
    if (name.back() == 'T')
        length *= 2.0 / 3.0;
    if (name.back() == '.')
        length *= 1.5;
    return length;
}

std::vector<double> grid (const Info& p)
{
    std::vector<double> values { p.min, p.max, p.def };
    constexpr int kSteps = 2000;
    for (int i = 0; i <= kSteps; ++i)
        values.push_back (fromNormalized (p, static_cast<double> (i) / kSteps));
    return values;
}

// Half a unit of the last digit shown, read off the text itself.
double displayTolerance (const std::string& text)
{
    double unit = text.find ("kHz") != std::string::npos || (text.size() > 2 && text.ends_with (" s")) ? 1000.0 : 1.0;
    const auto dot = text.find ('.');
    if (dot != std::string::npos)
        for (auto i = dot + 1; i < text.size() && text[i] >= '0' && text[i] <= '9'; ++i)
            unit /= 10.0;
    return 0.5 * unit + 1.0e-9;
}

#define MINUS "\xE2\x88\x92"
} // namespace

TEST_CASE ("The 33 parameters match the table of SPEC.md")
{
    STATIC_REQUIRE (kCount == 33);
    REQUIRE (std::size (kSpec) == 33);
    CHECK (kVersionHint == 1);

    std::set<std::string_view> ids;
    for (std::size_t i = 0; i < kCount; ++i)
    {
        const Info& p = kAll[i];
        const Row& r = kSpec[i];
        INFO (r.id);
        CHECK (p.id == r.id);
        CHECK (p.name == r.name);
        CHECK (p.min == r.min);
        CHECK (p.max == r.max);
        CHECK (p.def == r.def);
        CHECK (p.curve == r.curve);
        CHECK (p.since == 1);
        ids.insert (p.id);

        const bool isChoice = p.kind == Kind::Choice;
        CHECK (p.choices.size() == (isChoice ? static_cast<std::size_t> (p.max) + 1 : 0));
    }
    CHECK (ids.size() == 33);
}

TEST_CASE ("The Id enum follows the order of the table")
{
    const std::pair<Id, const char*> pairs[] = {
        { Id::Mode, "mode" }, { Id::Time, "time" }, { Id::TimeSync, "time_sync" }, { Id::Feedback, "feedback" },
        { Id::Mix, "mix" }, { Id::Drive, "drive" }, { Id::Wear, "wear" }, { Id::Wobble, "wobble" },
        { Id::LowCut, "low_cut" }, { Id::HighCut, "high_cut" }, { Id::Stereo, "stereo" }, { Id::Width, "width" },
        { Id::Output, "output" }, { Id::MotionType, "motion_type" }, { Id::MotionPlace, "motion_place" },
        { Id::MotionRate, "motion_rate" }, { Id::MotionSync, "motion_sync" }, { Id::PhaserDepth, "phaser_depth" },
        { Id::PhaserRes, "phaser_res" }, { Id::FilterType, "filter_type" }, { Id::FilterFreq, "filter_freq" },
        { Id::FilterRes, "filter_res" }, { Id::ShiftHz, "shift_hz" }, { Id::ShiftDepth, "shift_depth" },
        { Id::PitchSemi, "pitch_semi" }, { Id::PitchFine, "pitch_fine" }, { Id::PitchGrain, "pitch_grain" },
        { Id::Duck, "duck" }, { Id::DuckDry, "duck_dry" }, { Id::DuckSource, "duck_source" },
        { Id::DuckThreshold, "duck_threshold" }, { Id::DuckRelease, "duck_release" }, { Id::Bypass, "bypass" }
    };
    REQUIRE (std::size (pairs) == kCount);
    for (const auto& [id, text] : pairs)
    {
        INFO (text);
        CHECK (info (id).id == text);
        CHECK (idOf (text) == id);
        CHECK (find (text) == &info (id));
    }
    CHECK (find ("nope") == nullptr);
    CHECK_FALSE (idOf ("").has_value());
}

TEST_CASE ("Feedback follows its segments both ways")
{
    const Info& f = info (Id::Feedback);
    const std::pair<double, double> points[] = { { 0.0, 0.0 }, { 0.25, 40.0 }, { 0.5, 80.0 }, { 0.7, 91.0 },
                                                 { 0.9, 102.0 }, { 0.95, 106.0 }, { 1.0, 110.0 } };
    for (const auto& [travel, val] : points)
    {
        CHECK (fromNormalized (f, travel) == Catch::Approx (val).margin (1.0e-12));
        CHECK (toNormalized (f, val) == Catch::Approx (travel).margin (1.0e-12));
    }
    // 40 % of the travel covers 80 to 102 %.
    CHECK (toNormalized (f, 102.0) - toNormalized (f, 80.0) == Catch::Approx (0.4).margin (1.0e-12));
}

TEST_CASE ("Signed cubic and log laws")
{
    const Info& s = info (Id::ShiftHz);
    CHECK (fromNormalized (s, 0.5) == 0.0);
    CHECK (fromNormalized (s, 0.75) == Catch::Approx (125.0));
    CHECK (fromNormalized (s, 0.25) == Catch::Approx (-125.0));
    CHECK (toNormalized (s, -125.0) == Catch::Approx (0.25));
    CHECK (fromNormalized (info (Id::Time), 0.5) == Catch::Approx (200.0));
    CHECK (fromNormalized (info (Id::Output), 24.0 / 36.0) == Catch::Approx (0.0).margin (1.0e-12));
}

TEST_CASE ("Sync names are sorted by duration")
{
    CHECK (kTimeSyncNames[0] == "Off");
    for (std::size_t i = 2; i < kTimeSyncNames.size(); ++i)
    {
        INFO (kTimeSyncNames[i]);
        CHECK (noteLength (kTimeSyncNames[i]) > noteLength (kTimeSyncNames[i - 1]));
    }
    CHECK (std::set<std::string_view> (kTimeSyncNames.begin(), kTimeSyncNames.end()).size() == 22);

    CHECK (kMotionSyncNames[0] == "Off");
    for (std::size_t i = 2; i < kMotionSyncNames.size(); ++i)
    {
        INFO (kMotionSyncNames[i]);
        CHECK (noteLength (kMotionSyncNames[i]) < noteLength (kMotionSyncNames[i - 1]));
    }
    CHECK (kMotionSyncNames[1] == "4/1");
    CHECK (kMotionSyncNames.back() == "1/16");
}

TEST_CASE ("Normalised values round trip and the ends are exact")
{
    for (const Info& p : kAll)
    {
        INFO (p.id);
        CHECK (fromNormalized (p, 0.0) == p.min);
        CHECK (fromNormalized (p, 1.0) == p.max);
        CHECK (toNormalized (p, p.min) == Catch::Approx (0.0).margin (1.0e-12));
        CHECK (toNormalized (p, p.max) == Catch::Approx (1.0).margin (1.0e-12));
        CHECK (std::abs (fromNormalized (p, toNormalized (p, p.def)) - p.def) <= 1.0e-9 * std::max (1.0, std::abs (p.def)));

        double previous = p.min;
        for (int i = 0; i <= 1000; ++i)
        {
            const double v = fromNormalized (p, i / 1000.0);
            CHECK (v >= previous); // monotonic and therefore inside the range
            CHECK (v <= p.max);
            previous = v;
            if (p.kind != Kind::Float)
                CHECK (v == std::round (v));
            CHECK (std::abs (fromNormalized (p, toNormalized (p, v)) - v) <= 1.0e-9 * std::max (1.0, std::abs (v)));
        }
    }
}

TEST_CASE ("Out of range and non-finite values are made safe")
{
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    for (const Info& p : kAll)
    {
        INFO (p.id);
        CHECK (sanitise (p, nan) == p.def);
        CHECK (sanitise (p, inf) == p.def);
        CHECK (sanitise (p, -inf) == p.def);
        CHECK (sanitise (p, p.min - 1.0) == p.min);
        CHECK (sanitise (p, p.max + 1.0) == p.max);
        CHECK (fromNormalized (p, nan) == p.def);
        CHECK (fromNormalized (p, -3.0) == p.min);
        CHECK (fromNormalized (p, 3.0) == p.max);
        CHECK (std::isfinite (toNormalized (p, nan)));
    }
    CHECK (sanitise (info (Id::Bypass), 0.49) == 0.0);
    CHECK (sanitise (info (Id::Bypass), 0.5) == 1.0);
    CHECK (sanitise (info (Id::Mode), 2.4) == 2.0);
    CHECK (sanitise (info (Id::PitchSemi), -3.6) == -4.0);
    CHECK (sanitise (info (Id::Time), 123.456) == 123.456);
}

TEST_CASE ("Display texts")
{
    CHECK (show ("time", 375.0) == "375 ms");
    CHECK (show ("time", 20.0) == "20.0 ms");
    CHECK (show ("time", 99.94) == "99.9 ms");
    CHECK (show ("time", 99.96) == "100 ms");
    CHECK (show ("time", 999.4) == "999 ms");
    CHECK (show ("time", 999.7) == "1.00 s");
    CHECK (show ("time", 2000.0) == "2.00 s");
    CHECK (show ("mix", 35.0) == "35 %");
    CHECK (show ("feedback", 68.0) == "68 %");
    CHECK (show ("feedback", 80.0) == "80 %");
    CHECK (show ("feedback", 80.04) == "80 %");
    CHECK (show ("feedback", 80.06) == "80.1 %");
    CHECK (show ("feedback", 97.0) == "97.0 %");
    CHECK (show ("motion_rate", 0.3) == "0.30 Hz");
    CHECK (show ("filter_freq", 900.0) == "900 Hz");
    CHECK (show ("filter_freq", 999.7) == "1.0 kHz");
    CHECK (show ("low_cut", 20.0) == "Off");
    CHECK (show ("low_cut", 20.99) == "Off");
    CHECK (show ("low_cut", 21.0) == "21 Hz");
    CHECK (show ("high_cut", 20000.0) == "Off");
    CHECK (show ("high_cut", 19501.0) == "Off");
    CHECK (show ("high_cut", 19500.0) == "19.5 kHz");
    CHECK (show ("shift_hz", 35.0) == "+35 Hz");
    CHECK (show ("shift_hz", 2.5) == "+2.5 Hz");
    CHECK (show ("shift_hz", -2.5) == MINUS "2.5 Hz");
    CHECK (show ("shift_hz", 9.96) == "+10 Hz");
    CHECK (show ("shift_hz", 0.0) == "0 Hz");
    CHECK (show ("shift_hz", -0.01) == "0 Hz");
    CHECK (show ("output", 3.0) == "+3.0 dB");
    CHECK (show ("output", 0.0) == "0.0 dB");
    CHECK (show ("output", -0.01) == "0.0 dB");
    CHECK (show ("output", 0.01) == "0.0 dB");
    CHECK (show ("duck_threshold", -18.0) == MINUS "18.0 dB");
    CHECK (show ("pitch_semi", 12.0) == "+12 st");
    CHECK (show ("pitch_semi", 0.0) == "0 st");
    CHECK (show ("pitch_semi", -5.0) == MINUS "5 st");
    CHECK (show ("pitch_fine", 7.0) == "+7 ct");
    CHECK (show ("pitch_fine", -0.2) == "0 ct");
    CHECK (show ("mode", 2.0) == "Tape");
    CHECK (show ("time_sync", 13.0) == "1/8.");
    CHECK (show ("bypass", 0.0) == "No");
    CHECK (show ("bypass", 1.0) == "Yes");
}

TEST_CASE ("What the user types")
{
    CHECK (value ("time", "  375 MS ") == 375.0);
    CHECK (value ("time", "1,5 s") == 1500.0);
    CHECK (value ("time", "1.5s") == 1500.0);
    CHECK (value ("time", "0,25 S") == 250.0);
    CHECK (value ("time", "5 s") == 2000.0);
    CHECK (value ("time", "1") == 20.0);
    CHECK (value ("duck_release", "3 s") == 3000.0);
    CHECK (value ("duck_release", "9000") == 3000.0);
    CHECK (value ("filter_freq", "1,2 kHz") == Catch::Approx (1200.0));
    CHECK (value ("filter_freq", "1.2k") == Catch::Approx (1200.0));
    CHECK (value ("shift_hz", MINUS "35 Hz") == -35.0);
    CHECK (value ("shift_hz", "-35") == -35.0);
    CHECK (value ("output", MINUS "3,5 dB") == -3.5);
    CHECK (value ("output", "+3") == 3.0);
    CHECK (value ("mix", "50%") == 50.0);
    CHECK (value ("feedback", "102,5 %") == 102.5);
    CHECK (value ("pitch_fine", "7 cents") == 7.0);
    CHECK (value ("pitch_fine", "7 cent") == 7.0);
    CHECK (value ("pitch_fine", "7ct") == 7.0);
    CHECK (value ("pitch_semi", "3,6 st") == 4.0);
    CHECK (value ("pitch_semi", "40") == 12.0);
    CHECK (value ("low_cut", "OFF") == 20.0);
    CHECK (value ("high_cut", "off") == 20000.0);
    CHECK (value ("mode", "tape") == 2.0);
    CHECK (value ("stereo", " ping-PONG ") == 2.0);
    CHECK (value ("time_sync", "Off") == 0.0);
    CHECK (value ("motion_type", "off") == 0.0);
    CHECK (value ("time_sync", "1/8t") == 9.0);
    CHECK (value ("bypass", "yes") == 1.0);
    CHECK (value ("bypass", "No") == 0.0);

    const std::pair<const char*, const char*> refused[] = {
        { "time", "" }, { "time", "   " }, { "time", "abc" }, { "time", "ms" }, { "time", "375 Hz" },
        { "time", "375 ms x" }, { "time", "1,000.5" }, { "time", "off" }, { "time", "nan" }, { "time", "inf" },
        { "time", "1e999" }, { "mix", "50 dB" }, { "output", "3 %" }, { "shift_hz", "off" },
        { "shift_hz", "--3" }, { "pitch_semi", "3 ct" }, { "pitch_fine", "3 st" }, { "motion_rate", "2 ms" },
        { "mode", "2" }, { "mode", "tapes" }, { "bypass", "maybe" }
    };
    for (const auto& [id, text] : refused)
    {
        INFO (id << " <- '" << text << "'");
        CHECK_FALSE (read (id, text).has_value());
    }
}

TEST_CASE ("Every displayed text reads back to the same value and the same text")
{
    for (const Info& p : kAll)
    {
        for (const double v : grid (p))
        {
            const std::string text = toText (p, v);
            INFO (p.id << " " << v << " '" << text << "'");
            const auto back = fromText (p, text);
            REQUIRE (back.has_value());
            REQUIRE (toText (p, *back) == text);

            if (p.format == Format::Choice || p.format == Format::Toggle)
                REQUIRE (*back == v);
            else if (text == "Off")
                REQUIRE (*back == (p.format == Format::LowCut ? p.min : p.max));
            else
                REQUIRE (std::abs (*back - v) <= displayTolerance (text));

            // A decimal comma reads the same as a point.
            std::string comma = text;
            for (char& c : comma)
                if (c == '.' && p.format != Format::Choice)
                    c = ',';
            REQUIRE (fromText (p, comma) == back);
        }
    }
}
