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
constexpr double kStereoFadeMs = 50.0;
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
    stereoRamp_ = std::max (1, static_cast<int> (std::lround (kStereoFadeMs * rate_ / 1000.0)));
    rightLine_.prepare (static_cast<int> (std::ceil (kLongestWideDelayMs * rate_ / 1000.0)));
    setWideDelayMs (kWideDelayMs);
    const int headStart = channels_[0].converter.roundTripLatency() * factor_;
    headStart_ = headStart;
    motion_.prepare (rate_, 0.5 * headStart);
    path_.prepare (rate_, headStart);
    worn_.prepare (rate_, 0.5 * headStart);
}

// A whole number of internal samples, so that the right channel loses no highs.
void EchoLoop::setWideDelayMs (double ms) noexcept
{
    wideTap_ = ReadPoint::at (std::max (1.0, std::round (std::clamp (ms, 0.0, kLongestWideDelayMs) * rate_ / 1000.0)));
}

void EchoLoop::reset() noexcept
{
    rightLine_.reset();
    cross_.reset (cross_.target());
    late_.reset (late_.target());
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
    const bool wide = s.stereo == Stereo::Wide;
    worn_.setWide (wide);
    motion_.setWide (wide);
    path_.setWide (wide);
    late_.setTarget (wide ? 1.0 : 0.0, stereoRamp_);
    cross_.setTarget (s.stereo == Stereo::PingPong ? 1.0 : 0.0, stereoRamp_);
    feedback_.setTarget (s.feedback, rampLength_);
    drive_.setTarget (s.drive, rampLength_);
    lowCut_.set (s.lowCutHz, rampLength_);
    highCut_.set (s.highCutHz, rampLength_);
    wearLow_.set (s.wear > 0.0 ? between (kWearLowFromHz, kWearLowToHz, s.wear) : 0.0, rampLength_);
    wearHigh_.set (s.wear > 0.0 ? between (kWearHighFromHz, kWearHighToHz, s.wear) : 0.0, rampLength_);
    stale_ = moving_ = true;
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

void EchoLoop::advanceRamps() noexcept
{
    feedback_.next();
    cross_.next();
    late_.next();
    const bool driveMoves = drive_.moving();
    drive_.next();
    bool moved = driveMoves;
    for (auto* cutoff : { &lowCut_, &highCut_, &wearLow_, &wearHigh_ })
        moved = cutoff->advance() || moved;
    stale_ = stale_ || moved;
    moving_ = feedback_.moving() || cross_.moving() || late_.moving() || drive_.moving() || lowCut_.moving() || highCut_.moving()
              || wearLow_.moving() || wearHigh_.moving();
}

void EchoLoop::advanceControls() noexcept
{
    if (moving_)
        advanceRamps();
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

// Low cut and High cut. A filter that is off is skipped and forgets its past.
double EchoLoop::cut (Channel& c, double x) const noexcept
{
    if (lowCut_.active())
        x = blend (x, c.lowCut, lowCutShape_, lowCut_.amount.value());
    else
        c.lowCut.reset();
    if (highCut_.active())
        x = blend (x, c.highCut, highCutShape_, highCut_.amount.value());
    else
        c.highCut.reset();
    return x;
}

double EchoLoop::clean (Channel& c, double x) const noexcept
{
    x = saturate (x, push_);
    if (wearLow_.active())
    {
        x = blend (x, c.wearLow, wearLowShape_, wearLow_.amount.value());
        return blend (x, c.wearHigh, wearHighShape_, wearHigh_.amount.value());
    }
    c.wearLow.reset();
    c.wearHigh.reset();
    return x;
}

float EchoLoop::bound (Channel& c, double x) noexcept
{
    const float y = softClip (static_cast<float> (c.dc.process (static_cast<float> (x))), kLineKnee, kLineCeiling);
    if (std::isfinite (y))
        return y;
    c.clearFilters(); // this channel alone starts again
    return 0.0f;
}

void EchoLoop::pass (std::array<double, kChannels>& x, int channels) noexcept
{
    const auto count = static_cast<std::size_t> (channels);
    auto& [left, right] = channels_;
    for (std::size_t c = 0; c < count; ++c)
        x[c] = cut (channels_[c], x[c]);

    if (mode_ == Mode::Clean)
        for (std::size_t c = 0; c < count; ++c)
            x[c] = clean (channels_[c], x[c]);
    else
        for (std::size_t c = 0; c < count; ++c)
            x[c] = channels_[c].worn.process (x[c], worn_, static_cast<int> (c));

    if (channels == 2)
        MotionChannel::processBoth (left.loopMotion, right.loopMotion, x, motion_, MotionPlace::Loop);
    else
        x[0] = left.loopMotion.process (x[0], motion_, MotionPlace::Loop);

    for (std::size_t c = 0; c < count; ++c)
        channels_[c].line.write (bound (channels_[c], x[c]));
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
        const auto& now = path_.now();
        const auto& late = path_.late();
        const auto aimOutput = [&] (const HeadPath::Position& p) { return aim (p, headStart_, 1.0, motion_.delay (MotionPlace::Loop) + motion_.delay (MotionPlace::Post)); };
        const auto aimLoop = [&] (const HeadPath::Position& p) { return aim (p, worn_.lag(), kLagOfTime, motion_.delay (MotionPlace::Loop)); };
        const Heads output = aimOutput (now), loop = aimLoop (late);
        // The right channel reads at the same places, but in Wide.
        const bool outputApart = channels == 2 && now.apart(), loopApart = channels == 2 && late.apart();
        const Heads outputRight = outputApart ? aimOutput (now.right()) : Heads {}, loopRight = loopApart ? aimLoop (late.right()) : Heads {};
        const std::array outputs { &output, outputApart ? &outputRight : &output }, loops { &loop, loopApart ? &loopRight : &loop };

        std::array<double, kChannels> fed {}, heard {}, back {};
        for (int ch = 0; ch < channels; ++ch)
        {
            const auto c = static_cast<std::size_t> (ch);
            auto& channel = channels_[c];
            fed[c] = static_cast<double> (inner[c][static_cast<std::size_t> (i)]);
            heard[c] = outputs[c]->read (channel.line);
            back[c] = feedback_.value() * loops[c]->read (channel.line);
        }
        if (channels == 1)
            heard[0] = channels_[0].postMotion.process (heard[0], motion_, MotionPlace::Post);
        else
        {
            MotionChannel::processBoth (channels_[0].postMotion, channels_[1].postMotion, heard, motion_, MotionPlace::Post);
            if (const double cross = cross_.value(); cross > 0.0)
            {
                // The loop takes the mean of the two inputs, so that it wears a mono sound as it does in Straight. Only one
                // side speaks at a time: twice as loud there, the mono sum keeps its level.
                fed = { fed[0] + cross * 0.5 * (fed[1] - fed[0]), fed[1] - cross * fed[1] };
                back = { back[0] + cross * (back[1] - back[0]), back[1] + cross * (back[0] - back[1]) };
                for (double& x : heard)
                    x *= 1.0 + cross;
            }
            const double later = late_.value() > 0.0 ? rightLine_.read (wideTap_) : 0.0;
            rightLine_.write (static_cast<float> (heard[1]));
            if (late_.value() > 0.0)
                heard[1] += late_.value() * (later - heard[1]);
        }
        for (int ch = 0; ch < channels; ++ch)
        {
            const auto c = static_cast<std::size_t> (ch);
            fed[c] += back[c];
            inner[c][static_cast<std::size_t> (i)] = static_cast<float> (heard[c]);
        }
        pass (fed, channels);
    }

    for (int ch = 0; ch < channels; ++ch)
        out[ch] = channels_[static_cast<std::size_t> (ch)].converter.down (inner[static_cast<std::size_t> (ch)].data());
}

} // namespace converse
