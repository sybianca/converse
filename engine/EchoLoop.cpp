// SPDX-License-Identifier: AGPL-3.0-only
#include "EchoLoop.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace converse
{
namespace
{
constexpr double kRampMs = 20.0;
constexpr int kCoefficientPeriod = 16; // internal samples between two updates of a moving filter
constexpr double kLagOfTime = 0.1; // Diffuse needs half of it at rest; its lag is slower than Time to come down
constexpr double kDcCornerHz = 5.0;

constexpr double kDrivePushDb = 30.0;     // at Drive 100 %
constexpr std::array kDriveMakeupShare { 0.5, 0.5, 0.5, 0.5, 0.5 }; // of the push, given back after the loop, for each mode

// Wear in Clean: one pole on each side, sliding towards the middle.
constexpr double kWearLowFromHz = 10.0, kWearLowToHz = 220.0;
constexpr double kWearHighFromHz = 40000.0, kWearHighToHz = 4500.0;

double between (double from, double to, double amount) noexcept { return from * std::pow (to / from, amount); }

// Slope 1 at the origin and concave: never adds gain, and exactly the input at 0.
double saturate (double x, double push) noexcept { return push < 1e-6 ? x : std::tanh (push * x) / push; }

template <typename Filter, typename Shape>
double blend (double x, Filter& filter, const Shape& shape, double amount) noexcept
{
    return x + amount * (filter.process (x, shape) - x);
}
} // namespace

double driveMakeup (Mode mode, double drive) noexcept
{
    return std::pow (10.0, kDriveMakeupShare[static_cast<std::size_t> (mode)] * kDrivePushDb * drive / 20.0);
}

void EchoLoop::Cutoff::set (double hz, int ramp) noexcept
{
    if (hz > 0.0)
    {
        const double target = std::log2 (hz);
        if (amount.value() == 0.0 && amount.target() == 0.0)
            octave.reset (target); // coming in: nothing to slide from
        else
            octave.setTarget (target, ramp);
    }
    amount.setTarget (hz > 0.0 ? 1.0 : 0.0, ramp);
}

void EchoLoop::Cutoff::reset() noexcept
{
    octave.reset (octave.target());
    amount.reset (amount.target());
}

bool EchoLoop::Cutoff::advance() noexcept
{
    amount.next();
    const bool moving = octave.moving();
    octave.next();
    return moving;
}

double EchoLoop::Cutoff::hz() const noexcept { return std::exp2 (octave.value()); }

void EchoLoop::Channel::clearFilters() noexcept
{
    lowCut.reset();
    highCut.reset();
    wearLow.reset();
    wearHigh.reset();
    worn.reset();
    loopMotion.clear();
    dc.reset();
}

void EchoLoop::prepare (double hostRate, double longestTimeMs)
{
    factor_ = Converter::factorFor (hostRate);
    rate_ = hostRate * factor_;
    rampLength_ = std::max (1, static_cast<int> (std::lround (kRampMs * rate_ / 1000.0)));
    const int longest = static_cast<int> (std::ceil ((longestTimeMs + HeadPath::kLongestSwingMs) * rate_ / 1000.0));
    for (auto& channel : channels_)
    {
        channel.converter.prepare (factor_);
        channel.line.prepare (longest);
        channel.worn.prepare (rate_);
        channel.loopMotion.prepare (rate_);
        channel.postMotion.prepare (rate_);
        channel.dc.prepare (rate_, kDcCornerHz);
    }
    const int headStart = channels_[0].converter.roundTripLatency() * factor_;
    headStart_ = headStart;
    motion_.prepare (rate_, 0.5 * headStart);
    path_.prepare (rate_, headStart);
    worn_.prepare (rate_, 0.5 * headStart);
}

void EchoLoop::reset() noexcept
{
    for (auto& channel : channels_)
    {
        channel.converter.reset();
        channel.line.reset();
        channel.clearFilters();
        channel.loopMotion.reset();
        channel.postMotion.reset();
    }
    feedback_.reset (feedback_.target());
    drive_.reset (drive_.target());
    for (auto* cutoff : { &lowCut_, &highCut_, &wearLow_, &wearHigh_ })
        cutoff->reset();
    path_.reset();
    worn_.reset();
    motion_.reset();
    tick_ = 0;
    updateCoefficients();
}

void EchoLoop::set (const Settings& s) noexcept
{
    if (s.mode != mode_)
    {
        // The line keeps its content. The crossfade between two chains comes with CNVS-22.
        mode_ = s.mode;
        for (auto& channel : channels_)
        {
            channel.wearLow.reset();
            channel.wearHigh.reset();
            channel.worn.reset();
        }
    }
    worn_.set (s.mode, s.wear, s.wobble, s.timeMs);
    motion_.set (s.motion);
    path_.setMode (s.mode);
    path_.setTimeMs (s.timeMs);
    path_.setWobble (s.wobble);
    feedback_.setTarget (s.feedback, rampLength_);
    drive_.setTarget (s.drive, rampLength_);
    lowCut_.set (s.lowCutHz, rampLength_);
    highCut_.set (s.highCutHz, rampLength_);
    wearLow_.set (s.wear > 0.0 ? between (kWearLowFromHz, kWearLowToHz, s.wear) : 0.0, rampLength_);
    wearHigh_.set (s.wear > 0.0 ? between (kWearHighFromHz, kWearHighToHz, s.wear) : 0.0, rampLength_);
    stale_ = true;
}

void EchoLoop::updateCoefficients() noexcept
{
    push_ = std::pow (10.0, kDrivePushDb * drive_.value() / 20.0) - 1.0;
    lowCutShape_ = SecondOrderCoefficients::highPass (lowCut_.hz(), rate_);
    highCutShape_ = SecondOrderCoefficients::lowPass (highCut_.hz(), rate_);
    wearLowShape_ = FirstOrderCoefficients::highPass (wearLow_.hz(), rate_);
    wearHighShape_ = FirstOrderCoefficients::lowPass (wearHigh_.hz(), rate_);
    stale_ = false;
}

void EchoLoop::advanceControls() noexcept
{
    feedback_.next();
    const bool driveMoves = drive_.moving();
    drive_.next();
    bool moved = driveMoves;
    for (auto* cutoff : { &lowCut_, &highCut_, &wearLow_, &wearHigh_ })
        moved = cutoff->advance() || moved;
    stale_ = stale_ || moved;
    // Counted from reset(), not from the block, so that the block size changes nothing.
    const bool refresh = tick_ % static_cast<std::uint32_t> (kCoefficientPeriod) == 0;
    if (stale_ && refresh)
        updateCoefficients();
    worn_.advance (push_, feedback_.value(), refresh);
    motion_.advance (feedback_.value(), refresh, kCoefficientPeriod);
    ++tick_;
}

EchoLoop::Heads EchoLoop::aim (const HeadPath::Position& p, double lag, double most, double taken) noexcept
{
    const auto place = [&] (double delay) { return ReadPoint::at (std::max<double> (DelayLine::kMargin, delay - std::min (lag, most * delay) - taken)); };
    Heads heads;
    heads.fade = p.fade;
    heads.to = place (p.to);
    if (p.fade < 1.0)
        heads.from = place (p.from);
    return heads;
}

double EchoLoop::Heads::read (const DelayLine& line) const noexcept
{
    const double b = line.read (to);
    if (fade >= 1.0)
        return b;
    const double a = line.read (from);
    return a + fade * (b - a);
}

float EchoLoop::pass (Channel& c, double x) noexcept
{
    // A filter that is off is skipped and forgets its past.
    if (lowCut_.active())
        x = blend (x, c.lowCut, lowCutShape_, lowCut_.amount.value());
    else
        c.lowCut.reset();
    if (highCut_.active())
        x = blend (x, c.highCut, highCutShape_, highCut_.amount.value());
    else
        c.highCut.reset();

    if (mode_ != Mode::Clean)
        x = c.worn.process (x, worn_);
    else
        x = saturate (x, push_);

    if (mode_ == Mode::Clean && wearLow_.active())
    {
        x = blend (x, c.wearLow, wearLowShape_, wearLow_.amount.value());
        x = blend (x, c.wearHigh, wearHighShape_, wearHigh_.amount.value());
    }
    else
    {
        c.wearLow.reset();
        c.wearHigh.reset();
    }

    x = c.loopMotion.process (x, motion_, MotionPlace::Loop);

    const float y = softClip (static_cast<float> (c.dc.process (static_cast<float> (x))), kLineKnee, kLineCeiling);
    if (std::isfinite (y))
        return y;
    c.clearFilters(); // this channel alone starts again
    return 0.0f;
}

void EchoLoop::process (const float* in, float* out, int channels) noexcept
{
    std::array<std::array<float, 2>, kChannels> inner {};
    for (int ch = 0; ch < channels; ++ch)
        channels_[static_cast<std::size_t> (ch)].converter.up (in[ch], inner[static_cast<std::size_t> (ch)].data());

    for (int i = 0; i < factor_; ++i)
    {
        advanceControls();
        path_.advance();
        const Heads output = aim (path_.now(), headStart_, 1.0, motion_.delay (MotionPlace::Loop) + motion_.delay (MotionPlace::Post));
        const Heads loop = aim (path_.late(), worn_.lag(), kLagOfTime, motion_.delay (MotionPlace::Loop));
        for (int ch = 0; ch < channels; ++ch)
        {
            auto& channel = channels_[static_cast<std::size_t> (ch)];
            float& sample = inner[static_cast<std::size_t> (ch)][static_cast<std::size_t> (i)];
            const double heard = channel.postMotion.process (output.read (channel.line), motion_, MotionPlace::Post);
            const double back = feedback_.value() * loop.read (channel.line);
            channel.line.write (pass (channel, static_cast<double> (sample) + back));
            sample = static_cast<float> (heard);
        }
    }

    for (int ch = 0; ch < channels; ++ch)
        out[ch] = channels_[static_cast<std::size_t> (ch)].converter.down (inner[static_cast<std::size_t> (ch)].data());
}

} // namespace converse
