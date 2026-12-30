// SPDX-License-Identifier: AGPL-3.0-only
#include "WornModes.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace converse
{
namespace
{
constexpr double kRampMs = 20.0;
constexpr double kStageGlideMs = 1000.0; // lengths of Diffuse and depth of its movement: faster would bend the pitch

constexpr double kStageFollowMs = 6000.0; // the same lengths when Time alone moves: within 5 cents (R09)

constexpr double kSilence = 1.0e-4;        // -80 dBFS: no hiss under it
constexpr double kHissRatio = 0.02;        // -34 dB under the signal at Wear 100 %
constexpr double kLinearNoiseScale = 2.1213203435596424; // brings a linear-interpolated draw to an RMS of 1
constexpr double kHissFollowMs = 16.0;

// Bucket. The voice is a fourth-order low-pass at 7 kHz.
constexpr double kBucketHighFromHz = 7000.0, kBucketHighToHz = 1500.0;
constexpr double kBucketLowFromHz = 20.0, kBucketLowToHz = 450.0;
constexpr double kBucketNominal = 0.1;     // -20 dBFS: the level that the 2:1 compression leaves alone
constexpr double kBucketFallMs = 40.0;
constexpr double kBucketLean = 1.6;        // the lower half clips sooner
constexpr double kBucketHissHz = 14000.0;

// Tape. The voice is a second-order low-pass at 14 kHz and a slight loss under 25 Hz.
constexpr double kTapeHighFromHz = 14000.0, kTapeHighToHz = 2200.0;
constexpr double kTapeLowFromHz = 25.0, kTapeLowToHz = 190.0;
constexpr double kTapeBumpHz = 180.0, kTapeBumpQ = 0.8, kTapeBumpDb = 2.5;
constexpr double kTapeEmphasis = 2.24, kTapeEmphasisHz = 3000.0; // +7 dB of highs before the saturation, taken back after
constexpr double kTapeBestFromHz = 80.0, kTapeBestToHz = 2000.0; // where its best kept frequency lies, at any Wear
constexpr double kTapeRoomCeiling = 0.99995;                     // what the table and the search may miss
// Tape and Digital when they run away. Nothing of this exists at 104 % of Feedback or under.
constexpr double kLightFrom = 1.04;      // linear gain
constexpr double kLowsHz = 600.0;
// Lows are divided by the rest of Feedback to this power.
constexpr double kLowsPower = 0.5;
// Linear gain at which the bump of Tape is gone, and the gentle filter of Digital too: added to the steep one, late by
// another amount, it takes up to 7.5 dB per pass around 2 kHz.
constexpr double kFlatTo = 1.12;
constexpr double kTapeHissHz = 32000.0;
constexpr double kTapeLossSlotHz = 4.0;    // one loss at most in each slot
constexpr double kTapeLossLongestMs = 90.0, kTapeLossShortestMs = 35.0;
constexpr double kTapeLossDepth = 0.85, kTapeLossOdds = 0.8, kTapeLossEase = 0.15;
constexpr std::uint32_t kLossWhen = 5, kLossWidth = 6, kLossDepth = 7;

// Digital. The voice is a steep low-pass, a 32 kHz clock and 12 companded bits.
constexpr double kClockFromHz = 32000.0, kClockToHz = 4800.0;
constexpr double kClockCut = 13800.0 / 32000.0; // cutoff of both filters, as a share of the clock
constexpr double kBitsFrom = 12.0, kBitsTo = 6.0;
constexpr double kMu = 255.0;
constexpr double kLeakMost = 0.5;          // share of a gentle filter that lets the highs fold, at Wear 100 %
constexpr double kLongestWaitMs = 0.7;     // of the gentle filter, more than the steep one ever takes
constexpr double kGentleWait = 0.55;       // share of the lateness of the steep filter that the gentle one makes up for:
                                           // the rest wears the highs off at each pass, from 3 kHz up when Wear is 55 %
constexpr double kFoldCost = 0.2;          // keeps the sum of all folded gains under 1, see "At 100 % nothing grows"
constexpr double kJitterHz = 12.0, kJitterOfClock = 0.06;
constexpr double kEdgesFullWear = 0.4;     // from there on, nothing smooths the steps of the clock
constexpr double kBareAlone = 0.5;         // Wear from which the bare steps, alone since kEdgesFullWear, no longer wait
constexpr double kSampleDelayS = 4.0 / 88200.0; // constant, so that the clock meets every pass alike at every rate
constexpr double kEdgeHz = 88200.0;        // width of an edge: 4 of these, at every sample rate
constexpr double kEdgeWidth = 4.0;

// Diffuse. The voice is one pole at 14 kHz.
constexpr double kDiffuseHighFromHz = 14000.0, kDiffuseHighToHz = 2800.0;
constexpr std::array<double, kDiffuserStages> kStageFromMs { 0.7, 1.1, 1.6, 2.3 };
constexpr std::array<double, kDiffuserStages> kStageToMs { 5.3, 11.7, 23.0, WornChannel::kLongestStageMs };
constexpr double kStagesOfTime = 0.06;     // all of them together, never more than this share of Time
constexpr double kHeardLag = 0.75;         // of the sum of the stages: where the ear, and the envelope, find the repeat
constexpr double kDiffuseKeep = 0.5, kDiffuseFullWear = 0.15;
constexpr double kDiffuseSwingHz = 0.5, kSwingOfStage = 0.3;

double between (double from, double to, double amount) noexcept { return from * std::pow (to / from, amount); }
double samplesIn (double ms, double rate) noexcept { return ms * rate / 1000.0; }

// How far the diffuser is in: all of it from kDiffuseFullWear on.
double fullness (double wear) noexcept
{
    const double in = std::min (1.0, wear / kDiffuseFullWear);
    return in * in * (3.0 - 2.0 * in);
}

double keepOf (double wear) noexcept { return wear > 0.0 ? 1.0 - (1.0 - kDiffuseKeep) * fullness (wear) : kDiffuseKeep; }
double diffusedAt (double wear) noexcept { return wear > 0.0 ? 1.0 : 0.0; }

int rampOf (double ms, double rate) noexcept { return std::max (1, static_cast<int> (std::lround (samplesIn (ms, rate)))); }

// Slope 1 at the origin and concave, like every saturation of the loop.
double saturate (double x, double push) noexcept { return push < 1e-6 ? x : std::tanh (push * x) / push; }

// Area under tanh(p x) / p - x: what a saturation takes away, as a primitive.
double areaTaken (double x, double push) noexcept
{
    const double q = std::abs (push * x);
    return (q + std::log1p (std::exp (-2.0 * q)) - std::numbers::ln2) / (push * push) - 0.5 * x * x;
}

double clipConverter (double x, double push) noexcept
{
    const double q = push * x, q2 = q * q;
    return x / std::sqrt (std::sqrt (1.0 + q2 * q2));
}

// Computed when the program loads: inside the function, the first call would wait behind a lock (R25).
const double kLog = std::log1p (kMu);

// Truncation of the companded value towards zero: the result is never larger, and a small enough sound becomes
// an exact zero. Rounding would leave a residue that goes round for ever.
double quantise (double x, double steps) noexcept
{
    const double level = std::trunc (std::log1p (kMu * std::abs (x)) / kLog * steps) / steps;
    return level > 0.0 ? std::copysign (std::min (std::abs (x), std::expm1 (level * kLog) / kMu), x) : 0.0;
}

// Integral of the cubic B-spline over [0, 4]: from 0 to 1, with its images far under those of a bare step.
double edge (double u) noexcept
{
    if (u >= kEdgeWidth)
        return 1.0;
    if (u > 2.0)
        return 1.0 - edge (kEdgeWidth - u);
    if (u <= 0.0)
        return 0.0;
    if (u <= 1.0)
        return u * u * u * u / 24.0;
    return (-1.0 + u * (4.0 + u * (-6.0 + u * (4.0 - 0.75 * u)))) / 6.0;
}
} // namespace

// ---------------------------------------------------------------------------------------------- shared by channels

void WornShape::prepare (double internalRate, double inputDelay) noexcept
{
    rate_ = internalRate;
    inputDelay_ = inputDelay;
    rampLength_ = rampOf (kRampMs, internalRate);
    glideLength_ = rampOf (kStageGlideMs, internalRate);
    slowGlideLength_ = rampOf (kStageFollowMs, internalRate);
    levelFall_ = std::exp (-1.0 / samplesIn (kBucketFallMs, internalRate));
    followed_ = 1.0 - std::exp (-1.0 / samplesIn (kHissFollowMs, internalRate));
    emphasis_ = FirstOrderCoefficients::highPass (kTapeEmphasisHz, internalRate);
    deemphasis_ = FirstOrderCoefficients::highPass (kTapeEmphasisHz / kTapeEmphasis, internalRate);
    edgeStep_ = kEdgeHz / internalRate;
    lows_ = FirstOrderCoefficients::lowPass (kLowsHz, internalRate);
    lows_.high = 0.0;
    for (std::size_t i = 0; i < tapeRooms_.size(); ++i)
    {
        shapeTape (static_cast<double> (i) / (kTapeRooms - 1));
        double best = 0.0, flat = 0.0;
        for (double hz = kTapeBestFromHz; hz <= kTapeBestToHz; hz *= 1.01)
        {
            const double both = tapeLow_.gainAt (hz, rate_) * tapeHigh_.gainAt (hz, rate_);
            flat = std::max (flat, both);
            best = std::max (best, both * tapeBump_.gainAt (hz, rate_));
        }
        tapeRooms_[i] = kTapeRoomCeiling / best;
        tapeFlatRooms_[i] = kTapeRoomCeiling / flat;
    }
    stale_ = true;
}

void WornShape::reset() noexcept
{
    wear_.reset (wear_.target());
    wobble_.reset (wobble_.target());
    keep_.reset (keepOf (wear_.target()));
    diffused_.reset (diffusedAt (wear_.target()));
    updateLengths (0);
    updateCoefficients();
    // Clocks start when the first input sample arrives, whatever the conversion took: same sound at every rate.
    const auto start = [this] (double hz) { return -(inputDelay_ + 1.0) * hz / rate_; };
    bucketHiss_.restart (start (kBucketHissHz));
    tapeHiss_.restart (start (kTapeHissHz));
    losses_.restart (start (kTapeLossSlotHz));
    jitter_.restart (start (kJitterHz));
    spread_.reset (spread_.target());
    apart_ = spread_.value() > 0.0;
    for (std::size_t i = 0; i < sides_.size(); ++i)
    {
        const double way = i == 0 ? 1.0 : 1.0 - 2.0 * spread_.value();
        sides_[i] = {};
        sides_[i].clockPhase = start (between (kClockFromHz, kClockToHz, wear_.value()) * (1.0 + kJitterOfClock * (way * wobble_.value()) * jitter_.held()));
    }
    splitClocks();
    turn_ = 0.0;
}

void WornShape::splitClocks() noexcept
{
    rightBucketHiss_.follow (bucketHiss_);
    rightTapeHiss_.follow (tapeHiss_);
    rightLosses_.follow (losses_);
}

// The right channel leaves the left one, or comes back to it, over a second: Wobble moves heads, and faster would bend
// the pitch.
void WornShape::setWide (bool wide) noexcept { spread_.setTarget (wide ? 1.0 : 0.0, glideLength_); }

void WornShape::set (Mode mode, double wear, double wobble, double timeMs) noexcept
{
    stale_ = stale_ || mode != mode_;
    const bool played = mode != mode_ || wear != wear_.target();
    mode_ = mode;
    timeMs_ = timeMs;
    wear_.setTarget (wear, rampLength_);
    wobble_.setTarget (wobble, glideLength_);
    updateLengths (played ? glideLength_ : slowGlideLength_);
    keep_.setTarget (keepOf (wear), rampLength_);
    diffused_.setTarget (diffusedAt (wear), rampLength_);
    moving_ = true;
}

void WornShape::updateLengths (int glide) noexcept
{
    const double wear = wear_.target();
    double total = 0.0;
    std::array<double, kDiffuserStages> ms {};
    for (std::size_t i = 0; i < ms.size(); ++i)
        total += ms[i] = between (kStageFromMs[i], kStageToMs[i], wear);
    const double share = std::min (1.0, kStagesOfTime * timeMs_ / total);
    double lag = 0.0;
    for (std::size_t i = 0; i < ms.size(); ++i)
    {
        // Whole samples: a diffuser at rest loses no highs.
        const double samples = std::max (static_cast<double> (DelayLine::kMargin), std::round (samplesIn (ms[i] * share, rate_)));
        if (glide == 0)
            lengths_[i].reset (samples);
        else
            lengths_[i].setTarget (samples, glide);
        lag += samples;
    }
    lag = mode_ == Mode::Diffuse ? std::round (kHeardLag * lag * fullness (wear)) : 0.0;
    if (glide == 0)
        lag_.reset (lag);
    else
        lag_.setTarget (lag, glide);
}

void WornShape::shapeTape (double wear) noexcept
{
    tapeHigh_ = SecondOrderCoefficients::lowPass (between (kTapeHighFromHz, kTapeHighToHz, wear), rate_);
    tapeLow_ = FirstOrderCoefficients::highPass (between (kTapeLowFromHz, kTapeLowToHz, wear), rate_);
    tapeBump_ = SecondOrderCoefficients::bump (kTapeBumpHz, rate_, kTapeBumpQ, std::pow (10.0, kTapeBumpDb * wear / 20.0));
}

void WornShape::updateCoefficients() noexcept
{
    const double wear = wear_.value();
    switch (mode_)
    {
        case Mode::Clean: break;
        case Mode::Bucket:
            bucketHigh_ = SteepLowPass<2>::Coefficients::at (between (kBucketHighFromHz, kBucketHighToHz, wear), rate_);
            bucketLow_ = FirstOrderCoefficients::highPass (between (kBucketLowFromHz, kBucketLowToHz, wear), rate_);
            break;
        case Mode::Tape:
        {
            shapeTape (wear);
            const double place = wear * (kTapeRooms - 1);
            const auto below = std::min (static_cast<std::size_t> (place), tapeRooms_.size() - 2);
            const auto along = [&] (const auto& rooms) { return rooms[below] + (place - static_cast<double> (below)) * (rooms[below + 1] - rooms[below]); };
            tapeRoom_ = along (tapeRooms_);
            tapeFlatRoom_ = along (tapeFlatRooms_);
            break;
        }
        case Mode::Digital:
        {
            const double clock = between (kClockFromHz, kClockToHz, wear);
            steep_ = SteepLowPass<kSteepSections, true>::Coefficients::at (kClockCut * clock, rate_);
            leaky_ = SecondOrderCoefficients::evenLowPass (kClockCut * clock, rate_);
            leak_ = kLeakMost * wear;
            // At 0 Hz, in samples. From the analogue filter: the same time at every rate.
            const double turn = rate_ / (2.0 * std::numbers::pi * kClockCut * clock);
            const auto lateness = [turn] (const SecondOrderCoefficients& c) { return c.k * turn; };
            double steep = 0.0;
            for (const auto& section : steep_.sections)
                steep += lateness (section);
            const double least = kSampleDelayS * rate_;
            const double waits = std::clamp ((kBareAlone - wear) / (kBareAlone - kEdgesFullWear), 0.0, 1.0);
            // Read once written, hence 1.
            gentleTap_ = ReadPoint::at (1.0 + std::max (least, kGentleWait * (steep - lateness (leaky_))));
            bareTap_ = ReadPoint::at (1.0 + std::max (least, steep * waits));
            edges_ = std::min (1.0, wear / kEdgesFullWear);
            foldRoom_ = 1.0 / std::sqrt (1.0 + kFoldCost * leak_ * leak_);
            clockStep_ = clock / rate_;
            quantum_ = std::exp2 (kBitsFrom + (kBitsTo - kBitsFrom) * wear - 1.0);
            break;
        }
        case Mode::Diffuse:
        {
            diffuseHigh_ = FirstOrderCoefficients::lowPass (between (kDiffuseHighFromHz, kDiffuseHighToHz, wear), rate_);
            break;
        }
    }
    hiss_ = kHissRatio * wear;
    hissRoom_ = 1.0 / std::sqrt (1.0 + hiss_ * hiss_);
    stale_ = false;
}

// Linear envelope only. Ignore time-varying notches, all-pass phase, hiss,
// quantisation and saturation. Parallel paths use their in-phase upper bound.
double WornShape::linearGainAt (double hz) const noexcept
{
    const auto cascade = [hz, this] (const auto& bank)
    {
        double g = 1;
        for (const auto& section : bank.sections) g *= section.gainAt (hz, rate_);
        return g;
    };
    auto shelf = lows_;
    shelf.high = 1;
    shelf.low = 1 - lowsTaken_;
    switch (mode_)
    {
        case Mode::Clean: return 1;
        case Mode::Bucket:
            return cascade (bucketHigh_) * bucketLow_.gainAt (hz, rate_) * hissRoom_;
        case Mode::Tape:
            return shelf.gainAt (hz, rate_) * tapeLow_.gainAt (hz, rate_) * tapeHigh_.gainAt (hz, rate_)
                 * std::lerp (tapeRoom_ * tapeBump_.gainAt (hz, rate_), tapeFlatRoom_, flat_) * hissRoom_;
        case Mode::Digital:
        {
            const double steep = cascade (steep_);
            const double input = std::lerp (steep, leaky_.gainAt (hz, rate_), leak_ * (1 - flat_));
            return shelf.gainAt (hz, rate_) * foldRoom_ * input * std::lerp (steep, 1.0, edges_);
        }
        case Mode::Diffuse: return diffuseHigh_.gainAt (hz, rate_);
    }
    return 0;
}

void WornShape::advance (double push, double feedback, bool refresh) noexcept
{
    push_ = push;
    const bool over = feedback > kLightFrom && (mode_ == Mode::Tape || mode_ == Mode::Digital);
    lowsTaken_ = over ? 1.0 - std::pow (feedback / kLightFrom, -kLowsPower) : 0.0;
    flat_ = over ? std::min (1.0, (feedback - kLightFrom) / (kFlatTo - kLightFrom)) : 0.0;
    if (moving_)
    {
        stale_ = stale_ || wear_.moving();
        moving_ = false;
        const auto step = [this] (LinearRamp<double>& r)
        {
            r.next();
            moving_ = moving_ || r.moving();
        };
        step (wear_);
        step (wobble_);
        for (auto& length : lengths_)
            step (length);
        step (lag_);
        step (keep_);
        step (diffused_);
    }
    if (stale_ && refresh)
        updateCoefficients();

    // Every clock runs in every mode: coming back to one never depends on where the others were.
    bucketHiss_.advance (kBucketHissHz / rate_);
    tapeHiss_.advance (kTapeHissHz / rate_);
    jitter_.advance (kJitterHz / rate_);
    losses_.advance (kTapeLossSlotHz / rate_);
    turn_ += kDiffuseSwingHz / rate_;
    if (turn_ >= 1.0)
        turn_ -= 1.0;

    auto& left = sides_[0];
    if (mode_ == Mode::Bucket)
        left.noise = bucketHiss_.linear();
    else if (mode_ == Mode::Tape)
    {
        left.noise = tapeHiss_.linear();
        left.loss = lossOf (losses_, 0);
    }
    advanceSide (left, 1.0);

    if (! apart_ && spread_.target() > 0.0)
    {
        apart_ = true;
        splitClocks();
        sides_[1] = left;
    }
    if (! apart_)
        return;
    const double spread = spread_.next();
    apart_ = spread > 0.0 || spread_.target() > 0.0;
    rightBucketHiss_.advance (kBucketHissHz / rate_);
    rightTapeHiss_.advance (kTapeHissHz / rate_);
    rightLosses_.advance (kTapeLossSlotHz / rate_);
    auto& right = sides_[1];
    if (mode_ == Mode::Bucket)
        right.noise = left.noise + spread * (rightBucketHiss_.linear() - left.noise);
    else if (mode_ == Mode::Tape)
    {
        right.noise = left.noise + spread * (rightTapeHiss_.linear() - left.noise);
        right.loss = left.loss + spread * (lossOf (rightLosses_, kRightStream) - left.loss);
    }
    advanceSide (right, 1.0 - 2.0 * spread);
}

void WornShape::skip (std::int64_t steps) noexcept
{
    const double seconds = static_cast<double> (steps) / rate_;
    bucketHiss_.skip (kBucketHissHz * seconds);
    tapeHiss_.skip (kTapeHissHz * seconds);
    jitter_.skip (kJitterHz * seconds);
    losses_.skip (kTapeLossSlotHz * seconds);
    turn_ += kDiffuseSwingHz * seconds;
    turn_ -= std::floor (turn_);
    if (apart_)
        splitClocks();
}

double WornShape::lossOf (const Clocked& losses, std::uint32_t streams) const noexcept
{
    const double wear = wear_.value();
    const auto slot = losses.index();
    const double odds = 0.5 + 0.5 * losses.held();
    const double there = std::clamp ((kTapeLossOdds * wear - odds) / kTapeLossEase, 0.0, 1.0);
    if (there > 0.0)
    {
        const double widthMs = kTapeLossShortestMs + (kTapeLossLongestMs - kTapeLossShortestMs) * (0.5 + 0.5 * draw (streams + kLossWidth, slot));
        const double width = widthMs * kTapeLossSlotHz / 1000.0;
        const double u = (losses.phase() - (1.0 - width) * (0.5 + 0.5 * draw (streams + kLossWhen, slot))) / width;
        if (u > 0.0 && u < 1.0)
            return 1.0 - kTapeLossDepth * wear * there * (0.75 + 0.25 * draw (streams + kLossDepth, slot)) * 0.5 * (1.0 - std::cos (2.0 * std::numbers::pi * u));
    }
    return 1.0;
}

void WornShape::advanceSide (Side& side, double way) noexcept
{
    if (mode_ == Mode::Digital)
    {
        const double step = clockStep_ * (1.0 + kJitterOfClock * (way * wobble_.value()) * jitter_.held());
        side.clockPhase += step;
        side.tick = side.clockPhase >= 1.0;
        if (side.tick)
        {
            side.clockPhase -= 1.0;
            const double ago = std::min (side.clockPhase / step, 1.0 - 1e-12); // the tick fell between two samples
            const double delay = ago + kSampleDelayS * rate_;
            const double whole = std::floor (delay);
            side.sampleAt = static_cast<int> (whole) - (ReadPoint::kPoints / 2 - 1);
            lagrangeWeights<ReadPoint::kPoints> (delay - whole, side.sampleWeights);
            side.edgeAge = ago * edgeStep_;
        }
    }
    else if (mode_ == Mode::Diffuse)
    {
        for (std::size_t i = 0; i < side.taps.size(); ++i)
        {
            const double length = lengths_[i].value();
            double swing = 0.0;
            if (wobble_.value() > 0.0)
                swing = way * wobble_.value() * std::min (samplesIn (WornChannel::kStageSwingMs, rate_), kSwingOfStage * length)
                        * std::sin (2.0 * std::numbers::pi * (turn_ + 0.25 * static_cast<double> (i)));
            side.taps[i] = ReadPoint::at (std::max (static_cast<double> (DelayLine::kMargin), length + swing));
        }
    }
}

// ------------------------------------------------------------------------------------------------- one channel each

void WornChannel::prepare (double internalRate)
{
    for (auto& stage : stages_)
        stage.prepare (static_cast<int> (std::ceil (samplesIn (kLongestStageMs + kStageSwingMs, internalRate))) + 1);
    gentle_.prepare (static_cast<int> (std::ceil (samplesIn (kLongestWaitMs, internalRate))) + 1);
    bare_.prepare (static_cast<int> (std::ceil (samplesIn (kLongestWaitMs, internalRate))) + 1);
    reset();
}

void WornChannel::reset() noexcept
{
    lows_.reset();
    level_ = power_ = held_ = 0.0;
    bucketHigh_.reset();
    bucketLow_.reset();
    emphasis_.reset();
    deemphasis_.reset();
    tapeLow_.reset();
    tapeHigh_.reset();
    tapeBump_.reset();
    steep_.reset();
    leaky_.reset();
    gentle_.reset();
    bare_.reset();
    rebuilt_.reset();
    raised_ = area_ = areaPush_ = 0.0;
    past_.fill (0.0);
    newest_ = 0;
    edges_.fill ({});
    nextEdge_ = 0;
    for (auto& stage : stages_)
        stage.reset();
    diffuseHigh_.reset();
}

double WornChannel::process (double x, const WornShape& s, int channel) noexcept
{
    const auto& side = s.side (channel);
    switch (s.mode_)
    {
        case Mode::Clean: break;
        case Mode::Bucket: return bucket (x, s, side);
        case Mode::Tape: return tape (x, s, side);
        case Mode::Digital: return digital (x, s, side);
        case Mode::Diffuse: return diffuse (x, s, side);
    }
    return x;
}

// Hiss that follows the sound. Its power is a fixed share of the sound's own mean power, which the stage gives up:
// a pass never adds energy. None under -80 dBFS.
double WornChannel::withHiss (double x, double noise, const WornShape& s) noexcept
{
    power_ += s.followed_ * (x * x - power_);
    const double level = std::sqrt (power_) - kSilence;
    return level > 0.0 ? s.hissRoom_ * (x + s.hiss_ * level * kLinearNoiseScale * noise) : s.hissRoom_ * x;
}

// Compression 2:1, circuit, expansion 1:2: a quiet sound meets the circuit as if it were louder. Both gains apply at
// the same instant, with the filter after them. With the filter in between, it would hold the sound while the gain
// moves, and every attack would come out louder than it went in: the loop would grow at 100 %.
double WornChannel::bucket (double x, const WornShape& s, const WornShape::Side& side) noexcept
{
    level_ = std::max (std::abs (x), level_ * s.levelFall_);
    const double gain = std::sqrt (std::max (level_, kSilence) / kBucketNominal);
    x = gain * saturate (x / gain, x > 0.0 ? s.push_ : kBucketLean * s.push_);
    x = bucketLow_.process (bucketHigh_.process (x, s.bucketHigh_), s.bucketLow_);
    return withHiss (x, side.noise, s);
}

// A shelf: 1 for the highs, less for the lows, never more than 1.
double WornChannel::lighten (double x, const WornShape& s) noexcept
{
    const double lows = lows_.process (x, s.lows_);
    return s.lowsTaken_ > 0.0 ? x - s.lowsTaken_ * lows : x;
}

double WornChannel::tape (double x, const WornShape& s, const WornShape::Side& side) noexcept
{
    x = lighten (x, s);
    // Highs saturate first. Written as what the saturation takes away, so that Drive 0 leaves the input as it is.
    // Taken from its primitive between two samples: the raised highs would fold otherwise.
    const double raised = x + (kTapeEmphasis - 1.0) * emphasis_.process (x, s.emphasis_);
    double taken = 0.0;
    if (s.push_ >= 1e-6)
    {
        const double area = areaTaken (raised, s.push_), step = raised - raised_;
        const double middle = 0.5 * (raised + raised_);
        // The area of the previous sample is taken again when the push has moved.
        if (areaPush_ != s.push_)
            area_ = areaTaken (raised_, s.push_);
        taken = std::abs (step) < 1e-5 ? saturate (middle, s.push_) - middle : (area - area_) / step;
        area_ = area;
    }
    areaPush_ = s.push_;
    raised_ = raised;
    x += taken - (1.0 - 1.0 / kTapeEmphasis) * deemphasis_.process (taken, s.deemphasis_);

    x = tapeLow_.process (x, s.tapeLow_);
    x = tapeHigh_.process (x, s.tapeHigh_);
    // Between two ways that each have a gain of 1 at most, the gain stays 1 at most.
    const double bumped = s.tapeRoom_ * tapeBump_.process (x, s.tapeBump_);
    x = s.flat_ > 0.0 ? bumped + s.flat_ * (s.tapeFlatRoom_ * x - bumped) : bumped;
    return side.loss * withHiss (x, side.noise, s);
}

double WornChannel::digital (double x, const WornShape& s, const WornShape::Side& side) noexcept
{
    x = clipConverter (lighten (x, s), s.push_);
    const double steep = steep_.process (x, s.steep_), early = leaky_.process (x, s.leaky_);
    gentle_.write (static_cast<float> (early));
    const double gentle = gentle_.read (s.gentleTap_);
    newest_ = newest_ == 0 ? kPast - 1 : newest_ - 1;
    past_[static_cast<std::size_t> (newest_)] = s.foldRoom_ * (steep + s.leak_ * (1.0 - s.flat_) * (gentle - steep));

    for (auto& e : edges_)
        e.age += s.edgeStep_;
    if (side.tick)
    {
        double sample = 0.0;
        for (int i = 0; i < ReadPoint::kPoints; ++i)
            sample += side.sampleWeights[static_cast<std::size_t> (i)] * past_[static_cast<std::size_t> ((newest_ + side.sampleAt + i) % kPast)];
        sample = quantise (sample, s.quantum_);
        edges_[static_cast<std::size_t> (nextEdge_)] = { sample - held_, side.edgeAge };
        nextEdge_ = (nextEdge_ + 1) % kEdges;
        held_ = sample;
    }
    double y = held_;
    for (const auto& e : edges_)
        if (e.age < kEdgeWidth)
            y -= e.height * (1.0 - edge (e.age));
    const double rebuilt = rebuilt_.process (y, s.steep_);
    bare_.write (static_cast<float> (y));
    return rebuilt + s.edges_ * (bare_.read (s.bareTap_) - rebuilt);
}

// Schroeder all-passes. `keep` of the sound goes through at once: the attack stays on the beat.
double WornChannel::diffuse (double x, const WornShape& s, const WornShape::Side& side) noexcept
{
    x = saturate (x, s.push_);
    const double keep = s.keep_.value(), diffused = s.diffused_.value();
    for (std::size_t i = 0; i < stages_.size(); ++i)
    {
        const double late = stages_[i].read (side.taps[i]);
        const double v = x - keep * late;
        stages_[i].write (static_cast<float> (v));
        const double y = keep * v + late;
        x = diffused == 1.0 ? y : x + diffused * (y - x);
    }
    return diffuseHigh_.process (x, s.diffuseHigh_);
}

} // namespace converse
