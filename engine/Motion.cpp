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
    spreadRamp_ = samplesOf (kSpreadMs, rate_);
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
    moving_ = true;
    noteRunning();
    // Every movement starts when the first sample comes out of the conversion.
    phase_ = -inputDelay_ * settings_.rateHz / rate_;
    shiftPhase_ = 0.0;
    wasUsed_ = false;
    spread_.reset (spread_.target());
    apart_ = spread_.value() > 0.0;
    rejoin_.reset (0.0);
    shiftApart_ = 0.0;
    resetGrains (sides_[0], 0.0);
    resetGrains (sides_[1], apart_ ? 0.5 : 0.0);
}

// `late`: as a share of half a grain.
void MotionShape::resetGrains (Side& s, double late) noexcept
{
    s.half = s.nextHalf = wantedHalf();
    s.step = s.half - std::fmod (inputDelay_ + late * s.half, s.half);
    s.rising = 0;
    s.skips = false;
    startGrain (s, 0);
    startGrain (s, 1);
    s.grains[1].delay += s.grains[1].slope * s.half; // already one half older
}

// The right channel leaves the left one, or comes back to it, without a jump: the sweep and the carrier of Shift slide,
// and the grains move by a quarter of a grain, once, at the start of one of them.
void MotionShape::setWide (bool wide) noexcept
{
    const double target = wide ? 1.0 : 0.0;
    if (target == spread_.target())
        return;
    if (! apart_)
    {
        sides_[1] = sides_[0];
        shiftApart_ = 0.0;
        apart_ = true;
    }
    sides_[1].skips = ! sides_[1].skips; // twice: back where it was
    shiftApart_ -= std::round (shiftApart_); // whole turns make no difference, and would take time to undo
    spread_.setTarget (target, spreadRamp_);
}

bool MotionShape::sameGrains() const noexcept
{
    const auto &a = sides_[0], &b = sides_[1];
    const auto same = [] (const Grain& x, const Grain& y) { return x.delay == y.delay && x.slope == y.slope; };
    return a.half == b.half && a.nextHalf == b.nextHalf && a.step == b.step && a.rising == b.rising && same (a.grains[0], b.grains[0]) && same (a.grains[1], b.grains[1]);
}

// The end of Wide. If Grain moved meanwhile, the grains of both channels do not meet by themselves: a crossfade joins them.
void MotionShape::comeBack() noexcept
{
    const bool back = spread_.value() == 0.0 && spread_.target() == 0.0;
    if (back && (! uses (MotionEffect::Pitch) || rejoin_.value() == 1.0 || (rejoin_.value() == 0.0 && sameGrains())))
    {
        apart_ = false;
        rejoin_.reset (0.0);
        return;
    }
    rejoin_.setTarget (back ? 1.0 : 0.0, fade_);
    rejoin_.next();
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
    moving_ = true;
    noteRunning();
}

bool MotionShape::running (MotionPlace p, MotionEffect e) const noexcept { return slots_[at (p)][at (e)].running; }
double MotionShape::amount (MotionPlace p, MotionEffect e) const noexcept { return slots_[at (p)][at (e)].amount.value(); }

void MotionShape::noteRunning() noexcept
{
    used_.fill (false);
    for (std::size_t p = 0; p < slots_.size(); ++p)
    {
        idle_[p] = true;
        alone_[p] = MotionEffect::Off;
        for (std::size_t e = 0; e < slots_[p].size(); ++e)
            if (slots_[p][e].running)
            {
                alone_[p] = idle_[p] ? static_cast<MotionEffect> (e + 1) : MotionEffect::Off;
                idle_[p] = false;
                used_[e] = true;
            }
    }
}

void MotionShape::advanceRamps() noexcept
{
    moving_ = false;
    for (auto& place : slots_)
        for (auto& slot : place)
        {
            if (slot.wait > 0)
                --slot.wait;
            slot.amount.setTarget (slot.wanted && slot.wait == 0 ? 1.0 : 0.0, fade_);
            slot.amount.next();
            slot.running = slot.wanted || slot.amount.value() > 0.0;
            moving_ = moving_ || slot.wait > 0 || slot.amount.moving();
        }
    const auto step = [this] (LinearRamp<double>& r)
    {
        r.next();
        moving_ = moving_ || r.moving();
    };
    for (auto& offset : offsets_)
        step (offset);
    for (auto* r : { &phaserDepth_, &phaserSharp_, &filterOctave_, &filterSharp_, &shiftHz_, &shiftDepth_, &topOctave_, &semitones_, &filterMix_[0], &filterMix_[1], &filterMix_[2] })
        step (*r);
    noteRunning();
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
void MotionShape::startGrain (Side& s, int which) noexcept
{
    const double ratio = std::exp2 (settings_.semitones / 12.0);
    auto& grain = s.grains[static_cast<std::size_t> (which)];
    grain.slope = 1.0 - ratio;
    grain.delay = kPitchBase + std::max (0.0, ratio - 1.0) * (s.half + s.nextHalf) + grain.slope * s.step; // it began between two samples
}

void MotionShape::advancePitch (Side& s) noexcept
{
    if (s.step >= s.half)
    {
        s.step -= s.half;
        s.rising = 1 - s.rising;
        s.half = s.nextHalf; // known one half ahead, so that a head always ends its travel in time
        s.nextHalf = wantedHalf();
        if (s.skips)
        {
            s.nextHalf *= 0.5;
            s.skips = false;
        }
        startGrain (s, s.rising);
    }
    const double x = s.step / s.half;
    s.risingWeight = x * x * (3.0 - 2.0 * x);
    for (std::size_t i = 0; i < s.grains.size(); ++i)
    {
        s.grainHeads[i] = ReadPoint::at (std::max<double> (kPitchBase, s.grains[i].delay));
        s.grains[i].delay += s.grains[i].slope;
    }
    s.step += 1.0;
}

void MotionShape::skipPitch (Side& s, std::int64_t steps) noexcept
{
    const double place = s.step + static_cast<double> (steps), halves = std::floor (place / s.half);
    s.step = std::max (0.0, place - halves * s.half);
    if (std::fmod (halves, 2.0) != 0.0)
        s.rising = 1 - s.rising;
    startGrain (s, 0);
    startGrain (s, 1);
    auto& older = s.grains[static_cast<std::size_t> (1 - s.rising)];
    older.delay += older.slope * s.half;
}

void MotionShape::skip (std::int64_t steps) noexcept
{
    const double turn = settings_.rateHz / rate_, count = static_cast<double> (steps);
    if (uses (MotionEffect::Shift))
    {
        // The sum of the sines that advance() would have added up one by one.
        const double sweep = std::sin (0.5 * kTurn * count * turn) / std::sin (0.5 * kTurn * turn) * std::sin (kTurn * (phase_ + 0.5 * (count + 1.0) * turn));
        const double hz = shiftHz_.value(), swung = hz * shiftDepth_.value() * sweep / rate_;
        shiftPhase_ += hz * count / rate_ + swung;
        shiftPhase_ -= std::floor (shiftPhase_);
        if (apart_)
            shiftApart_ -= 2.0 * swung;
    }
    phase_ += count * turn;
    phase_ -= std::floor (phase_);
    if (uses (MotionEffect::Pitch))
        for (std::size_t i = 0; i < (apart_ ? 2u : 1u); ++i)
            skipPitch (sides_[i], steps);
    wasUsed_ = false; // the filters go straight to where the sweep is
}

void MotionShape::aimSweep (Side& s, double swing, bool jump, int samples) noexcept
{
    const double phaserHz = kPhaserHz * std::exp2 (kPhaserOctaves * phaserDepth_.value() * swing);
    const double g = std::tan (std::numbers::pi * phaserHz / rate_);
    s.phaserPole.aim ((g - 1.0) / (g + 1.0), jump, samples);

    const double filterHz = std::min ({ std::exp2 (filterOctave_.value() + kFilterOctaves * swing), kTopHz, 0.45 * rate_ });
    s.filterG.aim (std::tan (std::numbers::pi * filterHz / rate_), jump, samples);
}

void MotionShape::shapeFilter (Side& s) noexcept
{
    const double g = s.filterG.value, k = filterK_.value;
    s.filter.g = g;
    s.filter.k = k;
    s.filter.scale = 1.0 / (1.0 + g * (g + k));
    s.filter.low = filterMix_[0].value() * filterPeak_.value + filterMix_[2].value();
    s.filter.band = filterMix_[1].value() * k;
    s.filter.high = filterMix_[2].value();
}

void MotionShape::turnShift (Side& s, double turns) noexcept
{
    s.shiftCos = std::cos (kTurn * turns);
    s.shiftSin = std::sin (kTurn * turns);
}

void MotionShape::aimCoefficients (bool jump, int samples) noexcept
{
    const double ahead = jump ? 0.0 : samples * settings_.rateHz / rate_;
    const double swing = std::sin (kTurn * (phase_ + ahead));
    aimSweep (sides_[0], swing, jump, samples);
    if (apart_)
        aimSweep (sides_[1], (1.0 - 2.0 * spread_.value()) * swing, jump, samples);
    phaserSharpness_.aim (phaserSharp_.value(), jump, samples);

    const double q = std::exp2 (filterSharp_.value());
    filterK_.aim (1.0 / q, jump, samples);
    filterPeak_.aim (1.0 / peakOf (q), jump, samples);

    if (jump || topOctave_.moving() || uses (MotionEffect::Pitch) || uses (MotionEffect::Shift))
    {
        const double octave = uses (MotionEffect::Pitch) ? topOctave_.value() : 0.0;
        if (jump || octave != topAt_)
            top_ = TopCut::Coefficients::at (kTopHz / std::exp2 (octave), rate_);
        topAt_ = octave;
    }
}

void MotionShape::advance (double feedback, bool refresh, int refreshPeriod) noexcept
{
    if (moving_)
        advanceRamps();

    phase_ += settings_.rateHz / rate_;
    phase_ -= std::floor (phase_);
    if (apart_)
    {
        spread_.next();
        comeBack();
    }
    const bool used = ! (idle (MotionPlace::Loop) && idle (MotionPlace::Post));
    if (used)
    {
        for (auto* glide : { &sides_[0].phaserPole, &phaserSharpness_, &sides_[0].filterG, &filterK_, &filterPeak_ })
            glide->next();
        if (apart_)
        {
            sides_[1].phaserPole.next();
            sides_[1].filterG.next();
        }
        if (refresh || ! wasUsed_)
            aimCoefficients (! wasUsed_, refreshPeriod);
    }
    wasUsed_ = used;

    if (uses (MotionEffect::Filter))
    {
        shapeFilter (sides_[0]);
        if (apart_)
            shapeFilter (sides_[1]);
    }
    if (uses (MotionEffect::Shift))
    {
        const double sweep = std::sin (kTurn * phase_);
        shiftPhase_ += shiftHz_.value() * (1.0 + shiftDepth_.value() * sweep) / rate_;
        shiftPhase_ -= std::floor (shiftPhase_);
        turnShift (sides_[0], shiftPhase_);
        if (apart_)
        {
            shiftApart_ -= 2.0 * shiftHz_.value() * shiftDepth_.value() * sweep / rate_;
            if (shiftApart_ != 0.0)
                turnShift (sides_[1], shiftPhase_ + spread_.value() * shiftApart_);
            else
            {
                sides_[1].shiftCos = sides_[0].shiftCos;
                sides_[1].shiftSin = sides_[0].shiftSin;
            }
        }
    }
    if (uses (MotionEffect::Pitch))
    {
        advancePitch (sides_[0]);
        if (apart_)
            advancePitch (sides_[1]);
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

double MotionChannel::apply (double x, const MotionShape& s, MotionPlace place, int channel) noexcept
{
    used_ = true;
    const auto& side = s.side (channel);
    // One at a time, two during a crossfade. Between the sound and an effect of gain 1 at most, the gain stays 1 at most.
    const auto through = [&] (MotionEffect e, auto&& effect)
    {
        if (s.running (place, e))
            x += s.amount (place, e) * (effect (x) - x);
    };
    through (MotionEffect::Phaser, [&] (double v) { return phaser (v, s, side); });
    through (MotionEffect::Filter, [&] (double v) { return filter_.process (v, side.filter); });
    through (MotionEffect::Shift, [&] (double v) { return shift (v, s, side); });
    through (MotionEffect::Pitch, [&] (double v) { return pitch (v, s, side, place); });
    return x;
}

// Six all-passes in a row, A, and (1 + q) / 2 * (1 + A) / (1 + q A). It peaks at exactly 1, where A is 1, and is 0 where
// A is -1. More q only makes the notches narrower. One stage: y = c x + s, s' = x - c y, solved around the feedback.
double MotionChannel::phaser (double x, const MotionShape& s, const MotionShape::Side& side) noexcept
{
    const double c = side.phaserPole.value, q = s.phaserSharpness_.value;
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

double MotionChannel::shift (double x, const MotionShape& s, const MotionShape::Side& side) noexcept
{
    return carry (shiftTop_.process (shiftLow_.process (x, s.shiftLow_), s.top_), s, side);
}

void MotionChannel::shiftBoth (MotionChannel& left, MotionChannel& right, std::array<double, 2>& x, const MotionShape& s, MotionPlace place) noexcept
{
    left.used_ = right.used_ = true;
    auto y = MotionShape::TopCut::processBoth (left.shiftTop_, right.shiftTop_,
                                               { left.shiftLow_.process (x[0], s.shiftLow_), right.shiftLow_.process (x[1], s.shiftLow_) }, s.top_);
    y = { left.carry (y[0], s, s.side (0)), right.carry (y[1], s, s.side (1)) };
    const double amount = s.amount (place, MotionEffect::Shift);
    for (std::size_t c = 0; c < x.size(); ++c)
        x[c] += amount * (y[c] - x[c]);
}

double MotionChannel::carry (double x, const MotionShape& s, const MotionShape::Side& side) noexcept
{
    std::array<double, 2> chain { x, x };
    for (std::size_t i = 0; i < shift_.size(); i += 2)
        for (std::size_t k = 0; k < 2; ++k) // both chains side by side
        {
            const double c = s.shiftPoles_[i + k], v = chain[k];
            const double out = c * v + shift_[i + k];
            shift_[i + k] = v - c * out;
            chain[k] = out;
        }
    return chain[0] * side.shiftCos + chain[1] * side.shiftSin;
}

double MotionChannel::pitch (double x, const MotionShape& s, const MotionShape::Side& side, MotionPlace place) noexcept
{
    if (place == MotionPlace::Loop)
        x = pitchLow_.process (x, s.pitchLow_);
    memory_.write (static_cast<float> (pitchTop_.process (x, s.top_)));
    const auto rising = static_cast<std::size_t> (side.rising);
    const double a = memory_.read (side.grainHeads[rising]), b = memory_.read (side.grainHeads[1 - rising]);
    double moved = b + side.risingWeight * (a - b);
    if (const double joined = s.rejoin_.value(); joined > 0.0 && &side == &s.sides_[1])
    {
        const auto& left = s.sides_[0];
        const auto up = static_cast<std::size_t> (left.rising);
        const double c = memory_.read (left.grainHeads[up]), d = memory_.read (left.grainHeads[1 - up]);
        moved += joined * (d + left.risingWeight * (c - d) - moved);
    }
    if (place == MotionPlace::Post)
        return moved;
    const double high = floorHigh_.process (moved, s.floorHigh_);
    const double low = floorLow_.process (memory_.read (s.still_), s.floorLow_);
    return s.floor_ > 0.0 ? moved + s.floor_ * (high + low - moved) : moved;
}

} // namespace converse
