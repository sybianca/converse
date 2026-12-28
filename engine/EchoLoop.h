// SPDX-License-Identifier: AGPL-3.0-only
// The echo: conversions, two heads on one line per channel, and everything that wears the sound at each pass.
// Order of a pass: input + return, Low cut, High cut, what the mode does (Drive, Wear), Motion if in the loop,
// DC blocker, soft clip, line. Motion after the loop comes on what the output head reads.
// Every stage has a small-signal gain of 1 at most, so 100 % of Feedback is the exact limit.
#pragma once

#include <array>
#include <cstdint>

#include "Ceiling.h"
#include "Converter.h"
#include "DelayLine.h"
#include "HeadPath.h"
#include "LoopFilters.h"
#include "Motion.h"
#include "Ramp.h"
#include "WornModes.h"

namespace converse
{

class EchoLoop
{
public:
    static constexpr int kChannels = 2;

    struct Settings
    {
        Mode mode = Mode::Clean;
        double timeMs = 375.0;
        double feedback = 0.0; // linear gain
        double drive = 0.0, wear = 0.0, wobble = 0.0; // 0 to 1
        double lowCutHz = 0.0;  // 0: off
        double highCutHz = 0.0; // 0: off
        MotionSettings motion;
    };

    void prepare (double hostRate, double longestTimeMs);
    void reset() noexcept;
    void set (const Settings&) noexcept;

    // One host sample per channel, in and out. The input must be finite.
    void process (const float* in, float* out, int channels) noexcept;

private:
    // A cutoff that can be off: the filter then leaves the signal path through a short fade.
    struct Cutoff
    {
        LinearRamp<double> octave, amount;
        void set (double hz, int ramp) noexcept;
        void reset() noexcept;
        bool advance() noexcept; // true while the frequency moves
        double hz() const noexcept;
        bool active() const noexcept { return amount.value() > 0.0; }
    };

    struct Channel
    {
        Converter converter;
        DelayLine line;
        SecondOrderFilter lowCut, highCut;
        FirstOrderFilter wearLow, wearHigh;
        WornChannel worn;
        MotionChannel loopMotion, postMotion;
        DcBlocker dc;
        void clearFilters() noexcept;
    };

    struct Heads
    {
        ReadPoint from, to;
        double fade = 1.0;
        double read (const DelayLine&) const noexcept;
    };

    void advanceControls() noexcept;
    void updateCoefficients() noexcept;
    static Heads aim (const HeadPath::Position&, double lag, double most, double taken) noexcept; // `most`: as a share of the delay
    float pass (Channel&, double x) noexcept;

    std::array<Channel, kChannels> channels_;
    Mode mode_ = Mode::Clean;
    WornShape worn_;
    MotionShape motion_;
    HeadPath path_;
    double rate_ = 96000.0; // internal
    int factor_ = 2;
    double headStart_ = 0.0; // D, in internal samples
    int rampLength_ = 1;
    std::uint32_t tick_ = 0;
    bool stale_ = true;

    LinearRamp<double> feedback_, drive_;
    Cutoff lowCut_, highCut_, wearLow_, wearHigh_;
    double push_ = 0.0; // Drive as a gain minus 1
    SecondOrderCoefficients lowCutShape_, highCutShape_;
    FirstOrderCoefficients wearLowShape_, wearHighShape_;
};

// Level given back after the loop for what Drive takes from it. A fixed function of the setting: nothing learns.
double driveMakeup (Mode, double drive) noexcept;

} // namespace converse
