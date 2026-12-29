// SPDX-License-Identifier: AGPL-3.0-only
// The echo: conversions, two heads on one line per channel, and everything that wears the sound at each pass.
// Order of a pass: input + return, Low cut, High cut, what the mode does (Drive, Wear), Motion if in the loop,
// DC blocker, soft clip, line. Motion after the loop comes on what the output head reads.
// Between the channels (docs/adr/0007): in Ping-pong the input goes left in mono and each return comes from the other
// channel. In Wide the two channels wear and move apart, and the right one is heard a little later.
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

enum class Stereo { Straight, Wide, PingPong };

class EchoLoop
{
public:
    static constexpr int kChannels = 2;
    static constexpr double kWideDelayMs = 11.0, kLongestWideDelayMs = 40.0;

    struct Settings
    {
        Mode mode = Mode::Clean;
        double timeMs = 375.0;
        double feedback = 0.0; // linear gain
        double drive = 0.0, wear = 0.0, wobble = 0.0; // 0 to 1
        double lowCutHz = 0.0;  // 0: off
        double highCutHz = 0.0; // 0: off
        Stereo stereo = Stereo::Straight;
        MotionSettings motion;
    };

    void prepare (double hostRate, double longestTimeMs);
    void reset() noexcept;
    void settle() noexcept; // the settings at once, without a move: only while no sound has come in since reset()
    void set (const Settings&) noexcept;

    // The output heads, as delays between the input and what is heard, in host samples.
    struct Heard { double from, to, fade; };
    Heard heard() const noexcept
    {
        const auto& p = path_.now();
        return { p.from / factor_, p.to / factor_, p.fade };
    }

    // How late the right channel is in Wide. For listening tests: jumps if the echo is playing.
    void setWideDelayMs (double) noexcept;

    // One host sample per channel, in and out. The input must be finite. With one channel, Stereo has no effect.
    void process (const float* in, float* out, int channels) noexcept;

    // The loudest value that the last process() wrote in the lines, and whether every move is over: for the sleep of the engine.
    float loudest() const noexcept { return loudest_; }
    bool settled() const noexcept { return turnLeft_ == 0 && ! moving_ && path_.settled() && worn_[chain_].settled() && motion_.settled(); }
    // Time passes without a sound, only while settled: everything that moves goes to where it would be.
    void skip (std::int64_t hostSamples) noexcept;

private:
    // A cutoff that can be off: the filter then leaves the signal path through a short fade.
    struct Cutoff
    {
        LinearRamp<double> octave, amount;
        void set (double hz, int ramp) noexcept;
        void reset() noexcept;
        bool advance() noexcept; // true while the frequency moves
        double hz() const noexcept;
        bool moving() const noexcept { return octave.moving() || amount.moving(); }
        bool active() const noexcept { return amount.value() > 0.0; }
    };

    struct Channel
    {
        Converter converter;
        DelayLine line;
        SecondOrderFilter lowCut, highCut;
        FirstOrderFilter wearLow, wearHigh;
        std::array<WornChannel, 2> worn; // one for each chain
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

    void setChains() noexcept;
    void changeMode() noexcept;
    void advanceControls() noexcept;
    void advanceRamps() noexcept;
    void updateCoefficients() noexcept;
    static Heads aim (const HeadPath::Position&, double lag, double most, double taken) noexcept; // `most`: as a share of the delay
    void pass (std::array<double, kChannels>& x, int channels) noexcept; // x: input and return, then what the lines take
    static float bound (Channel&, double x) noexcept;
    double clean (Channel&, double x) const noexcept;
    void wear (std::array<double, kChannels>& x, std::size_t count, std::size_t chain, Mode) noexcept;
    double cut (Channel&, double x) const noexcept;

    std::array<Channel, kChannels> channels_;
    // A change of mode: for a while two chains wear the same sound, the one of `mode_` and the one of `leaving_`. The new
    // one first fills its filters unheard, then comes in. A change that comes meanwhile waits, and only the last one.
    std::array<WornShape, 2> worn_;
    std::size_t chain_ = 0; // that of `mode_`
    Mode mode_ = Mode::Clean, leaving_ = Mode::Clean;
    int turnLeft_ = 0, turnFade_ = 1, turnLength_ = 1; // samples
    Settings settings_;
    MotionShape motion_;
    HeadPath path_;
    double rate_ = 96000.0; // internal
    int factor_ = 2;
    double headStart_ = 0.0; // D, in internal samples
    int rampLength_ = 1;
    std::uint32_t tick_ = 0;
    float loudest_ = 0.0f;
    bool stale_ = true, moving_ = true; // coefficients to compute again; some ramp on its way

    LinearRamp<double> feedback_, drive_;
    LinearRamp<double> cross_; // Ping-pong: 0, each channel feeds itself; 1, each feeds the other
    LinearRamp<double> late_;  // Wide: share of the right channel that is heard late
    DelayLine rightLine_;
    ReadPoint wideTap_;
    int stereoRamp_ = 1;
    Cutoff lowCut_, highCut_, wearLow_, wearHigh_;
    LinearRamp<double> pushGlide_; // joins the values that updateCoefficients() finds
    double push_ = 0.0; // Drive as a gain minus 1
    SecondOrderCoefficients lowCutShape_, highCutShape_;
    FirstOrderCoefficients wearLowShape_, wearHighShape_;
};

// Level given back after the loop for what Drive takes from it. A fixed function of the setting: nothing learns.
double driveMakeup (double drive) noexcept;

} // namespace converse
