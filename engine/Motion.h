// SPDX-License-Identifier: AGPL-3.0-only
// Motion: one effect on the repeats, inside the loop (each repeat is changed again) or after it (each is changed once).
// Same rules as the rest of the loop: a gain of 1 at most at any setting, nothing out of silence, times and
// frequencies in ms and Hz (docs/ARCHITECTURE.md, Motion; docs/adr/0005).
#pragma once

#include <array>
#include <cstdint>

#include "DelayLine.h"
#include "LoopFilters.h"
#include "Ramp.h"

namespace converse
{

enum class MotionEffect { Off, Phaser, Filter, Shift, Pitch };
enum class MotionPlace { Loop, Post };
enum class FilterType { LowPass, BandPass, Notch };

inline constexpr int kMotionPlaces = 2, kMotionEffects = 4; // Off is not one
inline constexpr int kPhaserStages = 6;
inline constexpr int kShiftPoles = 14;

struct MotionSettings
{
    MotionEffect effect = MotionEffect::Off;
    MotionPlace place = MotionPlace::Loop;
    double rateHz = 0.3;
    double phaserDepth = 0.6, phaserResonance = 0.3; // 0 to 1
    FilterType filterType = FilterType::LowPass;
    double filterHz = 900.0, filterResonance = 0.2;
    double shiftHz = 35.0, shiftDepth = 0.0;
    double semitones = 12.0, grainMs = 45.0;
    double timeMs = 375.0; // a grain is never longer
};

// Shared by both channels and both places: movement, coefficients and heads. One step per internal sample.
// In Wide the right channel gets a side of its own: the opposite sweep, and grains that start halfway between.
class MotionShape
{
public:
    using TopCut = SteepLowPass<4, true>;

    static constexpr double kFadeMs = 50.0;       // from one effect or place to another
    static constexpr double kPhaserHz = 800.0;    // the middle of its sweep
    static constexpr double kPhaserOctaves = 2.0; // on each side, at Depth 100 %
    static constexpr double kPhaserSharpest = 0.9;
    static constexpr double kFilterOctaves = 1.5; // on each side
    static constexpr double kGentlestQ = 0.7071067811865476, kSharpestQ = 20.0;
    static constexpr double kTopHz = 20000.0;     // nothing may climb higher in the loop: it would fold back
    // Shift: under 20 Hz the two side bands no longer part. A sound that falls there and comes back would add up at
    // each pass.
    static constexpr double kShiftLowHz = 25.0;
    // Pitch in the loop: a sound going down would pile up under what can be heard, and take the room of the rest.
    static constexpr double kPitchLowHz = 40.0;
    // Above 100 % of Feedback, a sound going down stops on a floor: what is under it goes round without moving, instead
    // of leaving the audible range within a few passes. Linear gains between which the floor comes in.
    static constexpr double kFloorHz = 150.0, kFloorFrom = 1.0, kFloorTo = 1.02;
    static constexpr double kNoFloorSemitones = -5.0, kFullFloorSemitones = -7.0; // a small fall does without
    static constexpr double kSpreadMs = 1000.0;    // the right channel leaves the left one in Wide, or comes back to it
    static constexpr double kOffsetRampMs = 500.0; // the heads make up for the delay of Pitch: faster would bend the echo
    static constexpr double kLongestGrainMs = 120.0, kHighestSemitones = 13.0;

    void prepare (double internalRate, double inputDelay) noexcept; // delay of the conversion, in internal samples
    void reset() noexcept;
    void set (const MotionSettings&) noexcept;
    void setWide (bool) noexcept;
    void advance (double feedback, bool refresh, int refreshPeriod) noexcept;

    // As many steps of advance(), once settled: a synced movement stays on its beat.
    void skip (std::int64_t steps) noexcept;
    bool settled() const noexcept { return ! moving_ && ! spread_.moving() && ! rejoin_.moving(); }

    bool running (MotionPlace, MotionEffect) const noexcept; // heard, or getting ready to be
    bool idle (MotionPlace p) const noexcept { return idle_[static_cast<std::size_t> (p)]; }
    double amount (MotionPlace, MotionEffect) const noexcept;
    bool alone (MotionPlace p, MotionEffect e) const noexcept { return alone_[static_cast<std::size_t> (p)] == e; } // nothing else runs there
    double delay (MotionPlace p) const noexcept { return offsets_[static_cast<std::size_t> (p)].value(); } // of Pitch, in internal samples
    static int pitchMemory (double internalRate) noexcept; // longest delay of a Pitch head

private:
    friend class MotionChannel;

    struct Slot
    {
        LinearRamp<double> amount;
        int wait = 0;
        bool wanted = false, running = false;
    };

    // A value computed now and then, and followed in a straight line in between.
    struct Glide
    {
        double value = 0.0, step = 0.0;
        void aim (double target, bool jump, int samples) noexcept
        {
            step = jump ? 0.0 : (target - value) / samples;
            if (jump)
                value = target;
        }
        void next() noexcept { value += step; }
    };

    struct Grain
    {
        double delay = 0.0, slope = 0.0;
    };

    // What the two channels need not share.
    struct Side
    {
        Glide phaserPole, filterG;
        SecondOrderCoefficients filter;
        double shiftCos = 1.0, shiftSin = 0.0;
        std::array<Grain, 2> grains;
        std::array<ReadPoint, 2> grainHeads;
        double half = 1.0, nextHalf = 1.0, step = 0.0; // samples, never rounded: the same grains at every rate
        int rising = 0;
        double risingWeight = 1.0;
        bool skips = false; // one half of a grain lasts half as long: moves all the next ones by a quarter of a grain
    };
    const Side& side (int channel) const noexcept { return sides_[apart_ ? static_cast<std::size_t> (channel) : 0]; }

    bool uses (MotionEffect e) const noexcept { return used_[static_cast<std::size_t> (e) - 1]; }
    void noteRunning() noexcept;
    void advanceRamps() noexcept;
    void aimCoefficients (bool jump, int samples) noexcept;
    void aimSweep (Side&, double swing, bool jump, int samples) noexcept;
    void shapeFilter (Side&) noexcept;
    void turnShift (Side&, double turns) noexcept;
    void resetGrains (Side&, double late) noexcept;
    void startGrain (Side&, int which) noexcept;
    double wantedHalf() const noexcept;
    double pitchDelay() const noexcept;
    bool sameGrains() const noexcept;
    void comeBack() noexcept;
    void advancePitch (Side&) noexcept;
    void skipPitch (Side&, std::int64_t steps) noexcept;

    double rate_ = 96000.0, inputDelay_ = 0.0;
    int ramp_ = 1, fade_ = 1, offsetRamp_ = 1;
    MotionSettings settings_;
    std::array<std::array<Slot, kMotionEffects>, kMotionPlaces> slots_;
    std::array<LinearRamp<double>, kMotionPlaces> offsets_;
    bool moving_ = true; // some ramp or slot is on its way; otherwise there is nothing to advance in them
    std::array<bool, kMotionPlaces> idle_ { true, true }; // from what runs in slots_
    std::array<bool, kMotionEffects> used_ {};
    std::array<MotionEffect, kMotionPlaces> alone_ {}; // Off when none runs, or several
    double phase_ = 0.0, shiftPhase_ = 0.0; // turns
    bool wasUsed_ = false;

    LinearRamp<double> phaserDepth_, phaserSharp_, filterOctave_, filterSharp_, shiftHz_, shiftDepth_, topOctave_, semitones_;
    std::array<LinearRamp<double>, 3> filterMix_;

    std::array<Side, 2> sides_;
    LinearRamp<double> spread_; // 0: the right channel does what the left one does, 1: fully on its own
    LinearRamp<double> rejoin_; // Pitch back from Wide, when its grains no longer fall together: 1, those of the left channel
    int spreadRamp_ = 1;
    bool apart_ = false;
    double shiftApart_ = 0.0; // turns between the two carriers of Shift

    Glide phaserSharpness_; // how much of the six stages is taken off the input
    Glide filterK_, filterPeak_;
    std::array<double, kShiftPoles> shiftPoles_ {};
    TopCut::Coefficients top_;
    double topAt_ = 0.0; // what top_ was computed for, in octaves
    SecondOrderCoefficients shiftLow_, pitchLow_, floorLow_, floorHigh_;
    double floor_ = 0.0;
    ReadPoint still_;
};

// The memory of one channel at one place.
class MotionChannel
{
public:
    void prepare (double internalRate);
    void reset() noexcept;       // the memory of Pitch included
    void clear() noexcept;       // the filters alone
    double process (double x, const MotionShape& s, MotionPlace place, int channel = 0) noexcept
    {
        if (! s.idle (place))
            return apply (x, s, place, channel);
        if (used_)
            clear(); // an effect that is off forgets its past
        return x;
    }

    // The same on both channels, faster for Shift, a long chain of filters.
    static void processBoth (MotionChannel& left, MotionChannel& right, std::array<double, 2>& x, const MotionShape& s, MotionPlace place) noexcept
    {
        if (s.alone (place, MotionEffect::Shift))
            shiftBoth (left, right, x, s, place);
        else
            x = { left.process (x[0], s, place, 0), right.process (x[1], s, place, 1) };
    }

private:
    static void shiftBoth (MotionChannel& left, MotionChannel& right, std::array<double, 2>& x, const MotionShape&, MotionPlace) noexcept;
    double carry (double x, const MotionShape&, const MotionShape::Side&) noexcept; // from the filters of Shift to its output
    double apply (double x, const MotionShape&, MotionPlace, int channel) noexcept;
    double phaser (double x, const MotionShape&, const MotionShape::Side&) noexcept;
    double shift (double x, const MotionShape&, const MotionShape::Side&) noexcept;
    double pitch (double x, const MotionShape&, const MotionShape::Side&, MotionPlace) noexcept;

    std::array<double, kPhaserStages> phaser_ {};
    SecondOrderFilter filter_, shiftLow_, pitchLow_, floorLow_, floorHigh_;
    std::array<double, kShiftPoles> shift_ {};
    MotionShape::TopCut shiftTop_, pitchTop_;
    DelayLine memory_;
    bool used_ = false;
};

} // namespace converse
