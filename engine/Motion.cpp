// SPDX-License-Identifier: AGPL-3.0-only
#include "Motion.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace converse
{
namespace
{
constexpr double kRampMs = 20.0;
constexpr double kTurn = 2.0 * std::numbers::pi;
constexpr int kPitchBase = DelayLine::kMargin; // the shortest delay a head can read, once the sample is written
constexpr double kShortestHalf = 8.0;          // samples

// Two chains of first-order all-passes, 90 degrees apart within 0.08 degree from 20 Hz to 27 kHz: the other side
// band stays 63 dB down. In Hz, taken in turn by each chain. Computed for Converse by a minimax fit.
constexpr std::array<double, kShiftPoles> kShiftPolesHz {
    6.2352, 21.1242, 44.2100, 84.4648, 157.5596, 291.9636, 540.0293,
    998.5085, 1847.0354, 3423.1349, 6386.7373, 12204.7178, 25547.4258, 86561.9894
};

constexpr std::size_t at (MotionPlace p) noexcept { return static_cast<std::size_t> (p); }
constexpr std::size_t at (MotionEffect e) noexcept { return static_cast<std::size_t> (e) - 1; }

int samplesOf (double ms, double rate) noexcept { return std::max (1, static_cast<int> (std::lround (ms * rate / 1000.0))); }

// Peak of a low-pass of second order, relative to its level at 0 Hz.
double peakOf (double q) noexcept { return q <= MotionShape::kGentlestQ ? 1.0 : q / std::sqrt (1.0 - 1.0 / (4.0 * q * q)); }
} // namespace

void MotionShape::prepare (double internalRate, double inputDelay) noexcept
{
    rate_ = internalRate;
    inputDelay_ = inputDelay;
    ramp_ = samplesOf (kRampMs, rate_);
    fade_ = samplesOf (kFadeMs, rate_);
    offsetRamp_ = samplesOf (kOffsetRampMs, rate_);
    shiftLow_ = SecondOrderCoefficients::highPass (kShiftLowHz, rate_);
    pitchLow_ = SecondOrderCoefficients::highPass (kPitchLowHz, rate_);
    floorLow_ = SecondOrderCoefficients::lowPass (kFloorHz, rate_);
    floorHigh_ = SecondOrderCoefficients::highPass (0.5 * kFloorHz, rate_);
    // No correction of the frequency: the poles were fitted on the bent scale, up to 27 kHz.
    for (std::size_t i = 0; i < shiftPoles_.size(); ++i)
    {
        const double g = std::numbers::pi * kShiftPolesHz[i] / rate_;
        shiftPoles_[i] = (g - 1.0) / (g + 1.0);
    }
}

int MotionShape::pitchMemory (double internalRate) noexcept
{
    const double span = std::exp2 (kHighestSemitones / 12.0) - 1.0;
    return static_cast<int> (std::ceil (span * (kLongestGrainMs * internalRate / 1000.0 + 2.0))) + 2 * kPitchBase;
}

void MotionShape::reset() noexcept
{
    for (auto& place : slots_)
        for (auto& slot : place)
        {
            slot.running = slot.wanted;
            slot.wait = 0;
            slot.amount.reset (slot.wanted ? 1.0 : 0.0);
        }
    for (auto& offset : offsets_)
        offset.reset (offset.target());
    for (auto* r : { &phaserDepth_, &phaserSharp_, &filterOctave_, &filterSharp_, &shiftHz_, &shiftDepth_, &topOctave_, &semitones_, &filterMix_[0], &filterMix_[1], &filterMix_[2] })
        r->reset (r->target());
    // Every movement starts when the first sample comes out of the conversion.
    phase_ = -inputDelay_ * settings_.rateHz / rate_;
    shiftPhase_ = 0.0;
    wasUsed_ = false;
    half_ = nextHalf_ = wantedHalf();
    step_ = half_ - std::fmod (inputDelay_, half_);
    rising_ = 0;
    startGrain (0);
    startGrain (1);
    grains_[1].delay += grains_[1].slope * half_; // already one half older
}

void MotionShape::set (const MotionSettings& s) noexcept
{
    settings_ = s;
    phaserDepth_.setTarget (s.phaserDepth, ramp_);
    phaserSharp_.setTarget (kPhaserSharpest * s.phaserResonance, ramp_);
    filterOctave_.setTarget (std::log2 (s.filterHz), ramp_);
    filterSharp_.setTarget (std::log2 (kGentlestQ) + s.filterResonance * std::log2 (kSharpestQ / kGentlestQ), ramp_);
    for (std::size_t i = 0; i < filterMix_.size(); ++i)
        filterMix_[i].setTarget (static_cast<std::size_t> (s.filterType) == i ? 1.0 : 0.0, ramp_);
    shiftHz_.setTarget (s.shiftHz, ramp_);
    shiftDepth_.setTarget (s.shiftDepth, ramp_);
    topOctave_.setTarget (std::max (0.0, s.semitones / 12.0), ramp_);
    semitones_.setTarget (s.semitones, ramp_);

    for (std::size_t p = 0; p < slots_.size(); ++p)
    {
        for (std::size_t e = 0; e < slots_[p].size(); ++e)
        {
            auto& slot = slots_[p][e];
            slot.wanted = s.effect != MotionEffect::Off && at (s.effect) == e && at (s.place) == p;
            if (slot.wanted && ! slot.running)
            {
                slot.running = true;
                // Pitch first fills its memory: what it holds may be old.
                slot.wait = e == at (MotionEffect::Pitch) ? pitchMemory (rate_) : 0;
            }
        }
        offsets_[p].setTarget (slots_[p][at (MotionEffect::Pitch)].wanted ? pitchDelay() : 0.0, offsetRamp_);
    }
}

bool MotionShape::running (MotionPlace p, MotionEffect e) const noexcept { return slots_[at (p)][at (e)].running; }
double MotionShape::amount (MotionPlace p, MotionEffect e) const noexcept { return slots_[at (p)][at (e)].amount.value(); }
bool MotionShape::uses (MotionEffect e) const noexcept { return running (MotionPlace::Loop, e) || running (MotionPlace::Post, e); }

bool MotionShape::idle (MotionPlace p) const noexcept
{
    for (const auto& slot : slots_[at (p)])
        if (slot.running)
            return false;
    return true;
}

double MotionShape::wantedHalf() const noexcept
{
    const double grainMs = std::min ({ settings_.grainMs, settings_.timeMs, kLongestGrainMs });
    return std::max (kShortestHalf, 0.5 * grainMs * rate_ / 1000.0);
}

// Half of what a head travels in a grain. A whole number, where the heads of the echo lose no highs.
double MotionShape::pitchDelay() const noexcept
{
    const double ratio = std::exp2 (settings_.semitones / 12.0);
    return std::round (kPitchBase - 1 + std::abs (ratio - 1.0) * wantedHalf());
}

// A grain starts silent: the pitch and the length may change here, and nowhere else.
void MotionShape::startGrain (int which) noexcept
{
    const double ratio = std::exp2 (settings_.semitones / 12.0);
    auto& grain = grains_[static_cast<std::size_t> (which)];
    grain.slope = 1.0 - ratio;
    grain.delay = kPitchBase + std::max (0.0, ratio - 1.0) * (half_ + nextHalf_) + grain.slope * step_; // it began between two samples
}

void MotionShape::advancePitch() noexcept
{
    if (step_ >= half_)
    {
        step_ -= half_;
        rising_ = 1 - rising_;
        half_ = nextHalf_; // known one half ahead, so that a head always ends its travel in time
        nextHalf_ = wantedHalf();
        startGrain (rising_);
    }
    const double x = step_ / half_;
    risingWeight_ = x * x * (3.0 - 2.0 * x);
    for (std::size_t i = 0; i < grains_.size(); ++i)
    {
        grainHeads_[i] = ReadPoint::at (std::max<double> (kPitchBase, grains_[i].delay));
        grains_[i].delay += grains_[i].slope;
    }
    step_ += 1.0;
}

void MotionShape::aimCoefficients (bool jump, int samples) noexcept
{
    const double ahead = jump ? 0.0 : samples * settings_.rateHz / rate_;
    const double swing = std::sin (kTurn * (phase_ + ahead));
    const double highest = 0.45 * rate_;

    const double phaserHz = kPhaserHz * std::exp2 (kPhaserOctaves * phaserDepth_.value() * swing);
    const double g = std::tan (std::numbers::pi * phaserHz / rate_);
    phaserPole_.aim ((g - 1.0) / (g + 1.0), jump, samples);
    phaserSharpness_.aim (phaserSharp_.value(), jump, samples);

    const double q = std::exp2 (filterSharp_.value());
    const double filterHz = std::min ({ std::exp2 (filterOctave_.value() + kFilterOctaves * swing), kTopHz, highest });
    filterG_.aim (std::tan (std::numbers::pi * filterHz / rate_), jump, samples);
    filterK_.aim (1.0 / q, jump, samples);
    filterPeak_.aim (1.0 / peakOf (q), jump, samples);

    if (jump || topOctave_.moving() || uses (MotionEffect::Pitch) || uses (MotionEffect::Shift))
        top_ = TopCut::Coefficients::at (kTopHz / std::exp2 (uses (MotionEffect::Pitch) ? topOctave_.value() : 0.0), rate_);
}

void MotionShape::advance (double feedback, bool refresh, int refreshPeriod) noexcept
{
    for (auto& place : slots_)
        for (auto& slot : place)
        {
            if (slot.wait > 0)
                --slot.wait;
            slot.amount.setTarget (slot.wanted && slot.wait == 0 ? 1.0 : 0.0, fade_);
            slot.amount.next();
            slot.running = slot.wanted || slot.amount.value() > 0.0;
        }
    for (auto& offset : offsets_)
        offset.next();
    for (auto* r : { &phaserDepth_, &phaserSharp_, &filterOctave_, &filterSharp_, &shiftHz_, &shiftDepth_, &topOctave_, &semitones_, &filterMix_[0], &filterMix_[1], &filterMix_[2] })
        r->next();

    phase_ += settings_.rateHz / rate_;
    phase_ -= std::floor (phase_);
    const bool used = ! (idle (MotionPlace::Loop) && idle (MotionPlace::Post));
    if (used)
    {
        for (auto* glide : { &phaserPole_, &phaserSharpness_, &filterG_, &filterK_, &filterPeak_ })
            glide->next();
        if (refresh || ! wasUsed_)
            aimCoefficients (! wasUsed_, refreshPeriod);
    }
    wasUsed_ = used;

    if (uses (MotionEffect::Filter))
    {
        const double g = filterG_.value, k = filterK_.value;
        filter_.g = g;
        filter_.k = k;
        filter_.scale = 1.0 / (1.0 + g * (g + k));
        filter_.low = filterMix_[0].value() * filterPeak_.value + filterMix_[2].value();
        filter_.band = filterMix_[1].value() * k;
        filter_.high = filterMix_[2].value();
    }
    if (uses (MotionEffect::Shift))
    {
        shiftPhase_ += shiftHz_.value() * (1.0 + shiftDepth_.value() * std::sin (kTurn * phase_)) / rate_;
        shiftPhase_ -= std::floor (shiftPhase_);
        shiftCos_ = std::cos (kTurn * shiftPhase_);
        shiftSin_ = std::sin (kTurn * shiftPhase_);
    }
    if (uses (MotionEffect::Pitch))
    {
        advancePitch();
        floor_ = std::clamp ((feedback - kFloorFrom) / (kFloorTo - kFloorFrom), 0.0, 1.0)
               * std::clamp ((semitones_.value() - kNoFloorSemitones) / (kFullFloorSemitones - kNoFloorSemitones), 0.0, 1.0);
        still_ = ReadPoint::at (std::max<double> (kPitchBase, delay (MotionPlace::Loop)));
    }
}

void MotionChannel::prepare (double internalRate)
{
    memory_.prepare (MotionShape::pitchMemory (internalRate));
    clear();
}

void MotionChannel::clear() noexcept
{
    phaser_.fill (0.0);
    filter_.reset();
    shift_.fill (0.0);
    shiftTop_.reset();
    shiftLow_.reset();
    pitchTop_.reset();
    pitchLow_.reset();
    floorLow_.reset();
    floorHigh_.reset();
    used_ = false;
}

void MotionChannel::reset() noexcept
{
    clear();
    memory_.reset();
}

double MotionChannel::process (double x, const MotionShape& s, MotionPlace place) noexcept
{
    if (s.idle (place))
    {
        if (used_)
            clear(); // an effect that is off forgets its past
        return x;
    }
    used_ = true;
    // One at a time, two during a crossfade. Between the sound and an effect of gain 1 at most, the gain stays 1 at most.
    const auto through = [&] (MotionEffect e, auto&& effect)
    {
        if (s.running (place, e))
            x += s.amount (place, e) * (effect (x) - x);
    };
    through (MotionEffect::Phaser, [&] (double v) { return phaser (v, s); });
    through (MotionEffect::Filter, [&] (double v) { return filter_.process (v, s.filter_); });
    through (MotionEffect::Shift, [&] (double v) { return shift (v, s); });
    through (MotionEffect::Pitch, [&] (double v) { return pitch (v, s, place); });
    return x;
}

// Six all-passes in a row, A, and (1 + q) / 2 * (1 + A) / (1 + q A). It peaks at exactly 1, where A is 1, and is 0 where
// A is -1. More q only makes the notches narrower. One stage: y = c x + s, s' = x - c y, solved around the feedback.
double MotionChannel::phaser (double x, const MotionShape& s) noexcept
{
    const double c = s.phaserPole_.value, q = s.phaserSharpness_.value;
    double gain = 1.0, rest = 0.0;
    for (const double state : phaser_)
    {
        gain *= c;
        rest = c * rest + state;
    }
    const double u = (x - q * rest) / (1.0 + q * gain);
    double y = u;
    for (double& state : phaser_)
    {
        const double out = c * y + state;
        state = y - c * out;
        y = out;
    }
    return 0.5 * (1.0 + q) * (u + y);
}

double MotionChannel::shift (double x, const MotionShape& s) noexcept
{
    x = shiftTop_.process (shiftLow_.process (x, s.shiftLow_), s.top_);
    std::array<double, 2> chain { x, x };
    for (std::size_t i = 0; i < shift_.size(); ++i)
    {
        double& v = chain[i % 2];
        const double c = s.shiftPoles_[i];
        const double out = c * v + shift_[i];
        shift_[i] = v - c * out;
        v = out;
    }
    return chain[0] * s.shiftCos_ + chain[1] * s.shiftSin_;
}

double MotionChannel::pitch (double x, const MotionShape& s, MotionPlace place) noexcept
{
    if (place == MotionPlace::Loop)
        x = pitchLow_.process (x, s.pitchLow_);
    memory_.write (static_cast<float> (pitchTop_.process (x, s.top_)));
    const auto rising = static_cast<std::size_t> (s.rising_);
    const double a = memory_.read (s.grainHeads_[rising]), b = memory_.read (s.grainHeads_[1 - rising]);
    const double moved = b + s.risingWeight_ * (a - b);
    if (place == MotionPlace::Post)
        return moved;
    const double high = floorHigh_.process (moved, s.floorHigh_);
    const double low = floorLow_.process (memory_.read (s.still_), s.floorLow_);
    return s.floor_ > 0.0 ? moved + s.floor_ * (high + low - moved) : moved;
}

} // namespace converse
