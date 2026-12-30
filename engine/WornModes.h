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
// In Wide the right channel gets a side of its own: other draws for the hiss and the losses, and the opposite Wobble.
class WornShape
{
public:
    double linearGainAt (double hz) const noexcept;
    void prepare (double internalRate, double inputDelay) noexcept; // delay of the conversion, in internal samples
    void reset() noexcept;
    void set (Mode, double wear, double wobble, double timeMs) noexcept;
    void setWide (bool) noexcept;
    void updateCoefficients() noexcept; // at once, without waiting for `refresh`
    void advance (double push, double feedback, bool refresh) noexcept; // `refresh`: time to follow the settings that move

    // As many steps of advance(), once settled, but for the sampling clock of Digital: where it stands is not a rhythm, and
    // its jitter would have to be played again draw by draw.
    void skip (std::int64_t steps) noexcept;
    bool settled() const noexcept { return ! moving_ && ! spread_.moving(); }

    // Diffuse returns its sound late by the sum of its stages, on average. The loop head reads that much earlier,
    // so that the lag of the first repeat never adds up and the beat holds.
    double lag() const noexcept { return lag_.value(); } // internal samples

private:
    friend class WornChannel;
    void shapeTape (double wear) noexcept;
    void updateLengths (int glide) noexcept; // 0: at once

    // What the two channels need not share.
    struct Side
    {
        double noise = 0.0; // hiss of this sample
        // Tape
        double loss = 1.0;
        // Digital
        int sampleAt = 0;
        double clockPhase = 0.0;
        bool tick = false;
        double edgeAge = 0.0;
        std::array<double, ReadPoint::kPoints> sampleWeights {};
        // Diffuse
        std::array<ReadPoint, kDiffuserStages> taps;
    };
    const Side& side (int channel) const noexcept { return sides_[apart_ ? static_cast<std::size_t> (channel) : 0]; }
    void splitClocks() noexcept;
    void advanceSide (Side&, double way) noexcept; // `way` of Wobble: 1, or towards -1 on the right in Wide
    double lossOf (const Clocked&, std::uint32_t streams) const noexcept;

    std::array<Side, 2> sides_;
    LinearRamp<double> spread_; // 0: the right channel does what the left one does, 1: fully on its own
    bool apart_ = false;
    Clocked rightBucketHiss_ { kRightStream + 1 }, rightTapeHiss_ { kRightStream + 2 }, rightLosses_ { kRightStream + 3 };

    Mode mode_ = Mode::Clean;
    double rate_ = 96000.0, inputDelay_ = 0.0;
    double timeMs_ = 375.0;
    double push_ = 0.0; // Drive as a gain minus 1
    LinearRamp<double> wear_, wobble_;
    int rampLength_ = 1, glideLength_ = 1, slowGlideLength_ = 1;
    bool stale_ = true, moving_ = true; // coefficients to compute again; some ramp on its way

    // Bucket
    double levelFall_ = 0.0;
    SteepLowPass<2>::Coefficients bucketHigh_;
    FirstOrderCoefficients bucketLow_;

    // Tape
    FirstOrderCoefficients emphasis_, deemphasis_, tapeLow_;
    SecondOrderCoefficients tapeHigh_, tapeBump_;
    Clocked losses_ { 3 };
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
    double leak_ = 0.0, foldRoom_ = 1.0;
    ReadPoint bareTap_;   // the same for the bare steps of the clock, beside the smoothed ones
    ReadPoint gentleTap_; // how much later the steep filter speaks: the gentle one waits a part of it, or the two would cancel out
    double edges_ = 0.0; // share of the held signal that skips the output filter
    double clockStep_ = 0.0;
    double quantum_ = 0.0; // steps of the companded converter
    double edgeStep_ = 0.0;

    // Diffuse
    FirstOrderCoefficients diffuseHigh_;
    LinearRamp<double> keep_; // share of the sound that each stage lets through at once
    LinearRamp<double> diffused_; // 0 at Wear 0: the stages run unheard, so that their memory is ready when Wear comes back
    double turn_ = 0.0;
    LinearRamp<double> lag_;
    std::array<LinearRamp<double>, kDiffuserStages> lengths_;
};

// One channel of it.
class WornChannel
{
public:
    void prepare (double internalRate);
    void reset() noexcept;
    double process (double x, const WornShape&, int channel = 0) noexcept;

    static constexpr double kLongestStageMs = 40.0;
    static constexpr double kStageSwingMs = 1.5; // Wobble in Diffuse

private:
    double bucket (double x, const WornShape&, const WornShape::Side&) noexcept;
    double tape (double x, const WornShape&, const WornShape::Side&) noexcept;
    double digital (double x, const WornShape&, const WornShape::Side&) noexcept;
    double diffuse (double x, const WornShape&, const WornShape::Side&) noexcept;
    double withHiss (double x, double noise, const WornShape&) noexcept;

    double level_ = 0.0; // peak, held then falling
    double power_ = 0.0; // mean square
    double raised_ = 0.0, area_ = 0.0, areaPush_ = 0.0; // the last raised sample, and its area under that push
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
