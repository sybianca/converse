// SPDX-License-Identifier: AGPL-3.0-only
// What Bucket, Tape, Digital and Diffuse do to the sound at each pass, before it is written in the line.
// Clean keeps its own two stages in EchoLoop. Rules of every stage (docs/ARCHITECTURE.md, Stabilite):
// a small-signal gain of 1 at most, nothing out of silence, and nothing that depends on the sample rate.
#pragma once

#include <array>
#include <cstdint>

#include "Clocked.h"
#include "DelayLine.h"
#include "LoopFilters.h"
#include "Ramp.h"

namespace converse
{

enum class Mode { Clean, Bucket, Tape, Digital, Diffuse };

inline constexpr int kDiffuserStages = 4;

// Shared by both channels: coefficients, clocks and draws. One step per internal sample.
class WornShape
{
public:
    void prepare (double internalRate, double inputDelay) noexcept; // delay of the conversion, in internal samples
    void reset() noexcept;
    void set (Mode, double wear, double wobble, double timeMs) noexcept;
    void advance (double push, double feedback, bool refresh) noexcept; // `refresh`: time to follow the settings that move

    // Diffuse returns its sound late by the sum of its stages, on average. The loop head reads that much earlier,
    // so that the lag of the first repeat never adds up and the beat holds.
    double lag() const noexcept { return lag_.value(); } // internal samples

private:
    friend class WornChannel;
    void updateCoefficients() noexcept;
    void shapeTape (double wear) noexcept;
    void updateLengths (int glide) noexcept; // 0: at once

    Mode mode_ = Mode::Clean;
    double rate_ = 96000.0, inputDelay_ = 0.0;
    double timeMs_ = 375.0;
    double push_ = 0.0; // Drive as a gain minus 1
    LinearRamp<double> wear_, wobble_;
    int rampLength_ = 1, glideLength_ = 1, slowGlideLength_ = 1;
    bool stale_ = true;

    // Bucket
    double levelFall_ = 0.0;
    SteepLowPass<2>::Coefficients bucketHigh_;
    FirstOrderCoefficients bucketLow_;

    // Tape
    FirstOrderCoefficients emphasis_, deemphasis_, tapeLow_;
    SecondOrderCoefficients tapeHigh_, tapeBump_;
    Clocked losses_ { 3 };
    double loss_ = 1.0;
    // The filters take a little from every frequency, the best kept one included: this gives that much back, so that
    // their highest gain is exactly 1. By Wear, computed in prepare().
    static constexpr int kTapeRooms = 65;
    std::array<double, kTapeRooms> tapeRooms_ {};
    double tapeRoom_ = 1.0, tapeFlatRoom_ = 1.0;
    std::array<double, kTapeRooms> tapeFlatRooms_ {}; // the same without the bump
    double flat_ = 0.0; // Tape and Digital running away: how much of what darkens them is gone

    // Tape and Digital running away: the lows give way at each pass, so that they no longer hide everything else.
    double lowsTaken_ = 0.0;
    FirstOrderCoefficients lows_;

    // Bucket and Tape
    Clocked bucketHiss_ { 1 }, tapeHiss_ { 2 };
    double hiss_ = 0.0;     // of the signal's own level
    double hissRoom_ = 1.0; // what the stage gives up for it
    double followed_ = 0.0;

    // Digital
    static constexpr int kSteepSections = 7;
    Clocked jitter_ { 4 };
    SteepLowPass<kSteepSections, true>::Coefficients steep_;
    SecondOrderCoefficients leaky_;
    FirstOrderCoefficients digitalLow_;
    double leak_ = 0.0, foldRoom_ = 1.0;
    ReadPoint bareTap_;   // the same for the bare steps of the clock, beside the smoothed ones
    ReadPoint gentleTap_; // how much later the steep filter speaks: the gentle one waits, or the two would cancel out
    double edges_ = 0.0; // share of the held signal that skips the output filter
    int sampleAt_ = 0;
    double clockPhase_ = 0.0, clockStep_ = 0.0;
    double quantum_ = 0.0; // steps of the companded converter
    double edgeStep_ = 0.0;
    bool tick_ = false;
    double edgeAge_ = 0.0;
    std::array<double, ReadPoint::kPoints> sampleWeights_ {};

    // Diffuse
    FirstOrderCoefficients diffuseHigh_;
    double keep_ = 1.0; // share of the sound that each stage lets through at once
    double turn_ = 0.0;
    LinearRamp<double> lag_;
    std::array<LinearRamp<double>, kDiffuserStages> lengths_;
    std::array<ReadPoint, kDiffuserStages> taps_;
};

// One channel of it.
class WornChannel
{
public:
    void prepare (double internalRate);
    void reset() noexcept;
    double process (double x, const WornShape&) noexcept;

    static constexpr double kLongestStageMs = 40.0;
    static constexpr double kStageSwingMs = 1.5; // Wobble in Diffuse

private:
    double bucket (double x, const WornShape&) noexcept;
    double tape (double x, const WornShape&) noexcept;
    double digital (double x, const WornShape&) noexcept;
    double diffuse (double x, const WornShape&) noexcept;
    double withHiss (double x, double noise, const WornShape&) noexcept;

    double level_ = 0.0; // peak, held then falling
    double power_ = 0.0; // mean square
    double raised_ = 0.0;
    SteepLowPass<2> bucketHigh_;
    FirstOrderFilter bucketLow_;

    double lighten (double x, const WornShape&) noexcept;

    FirstOrderFilter lows_;
    FirstOrderFilter emphasis_, deemphasis_, tapeLow_;
    SecondOrderFilter tapeHigh_, tapeBump_;

    // An edge of the held signal, on its way from one level to the next.
    struct Edge { double height = 0.0, age = 0.0; };
    static constexpr int kEdges = 4;
    SteepLowPass<WornShape::kSteepSections, true> steep_, rebuilt_;
    SecondOrderFilter leaky_;
    DelayLine gentle_, bare_;
    FirstOrderFilter digitalLow_;
    static constexpr int kPast = 20; // 45 microseconds at 192 kHz, and the points of the interpolation
    std::array<double, kPast> past_ {};
    int newest_ = 0;
    double held_ = 0.0;
    std::array<Edge, kEdges> edges_ {};
    int nextEdge_ = 0;

    std::array<DelayLine, kDiffuserStages> stages_;
    FirstOrderFilter diffuseHigh_;
};

} // namespace converse
