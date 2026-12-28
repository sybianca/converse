// SPDX-License-Identifier: AGPL-3.0-only
// Compares interpolator orders for the delay line read head. Linear (2 points) is computed locally
// as a reference only. Output is Markdown.
#include "Interpolation.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdio>
#include <numbers>
#include <vector>

namespace
{
    constexpr double kTwoPi = 2.0 * std::numbers::pi;

    constexpr int kPasses = 50;
    constexpr double kWorstFraction = 0.5;
    constexpr int kMeanFractions = 1024;

    constexpr std::array<double, 4> kRatesHz { 88200.0, 96000.0, 176400.0, 192000.0 };
    constexpr std::array<double, 6> kFrequenciesHz { 5000.0, 8000.0, 10000.0, 12000.0, 16000.0, 20000.0 };

    template <int Points>
    std::array<double, Points> weightsAt (double fraction) noexcept
    {
        std::array<double, Points> w {};

        if constexpr (Points == 2)
            w = { 1.0 - fraction, fraction };
        else
            converse::lagrangeWeights<Points> (fraction, w);

        return w;
    }

    template <int Points>
    double gainAt (double fraction, double omega) noexcept
    {
        const auto w = weightsAt<Points> (fraction);
        const auto z = std::polar (1.0, -omega);
        std::complex<double> power = 1.0;
        std::complex<double> response = 0.0;

        for (double weight : w)
        {
            response += weight * power;
            power *= z;
        }

        return std::abs (response);
    }

    double toDb (double gain) noexcept { return 20.0 * std::log10 (gain); }

    template <int Points>
    double worstLossDb (double frequencyHz, double rateHz) noexcept
    {
        return kPasses * toDb (gainAt<Points> (kWorstFraction, kTwoPi * frequencyHz / rateHz));
    }

    template <int Points>
    double meanLossDb (double frequencyHz, double rateHz) noexcept
    {
        double sum = 0.0;

        for (int i = 0; i < kMeanFractions; ++i)
            sum += toDb (gainAt<Points> ((i + 0.5) / kMeanFractions, kTwoPi * frequencyHz / rateHz));

        return kPasses * sum / kMeanFractions;
    }

    void printFrequencyHeader (const char* first)
    {
        std::printf ("| %s |", first);
        for (double f : kFrequenciesHz)
            std::printf (" %g kHz |", f / 1000.0);
        std::printf ("\n|---|");
        for (std::size_t i = 0; i < kFrequenciesHz.size(); ++i)
            std::printf ("---:|");
        std::printf ("\n");
    }

    template <int Points>
    void printLossRow (double rateHz, bool mean)
    {
        std::printf ("| %d points |", Points);
        for (double f : kFrequenciesHz)
            std::printf (" %.2f |", mean ? meanLossDb<Points> (f, rateHz) : worstLossDb<Points> (f, rateHz));
        std::printf ("\n");
    }

    void printLossTables()
    {
        for (const bool mean : { false, true })
        {
            std::printf ("\n## Loss after %d passes, %s (dB)\n", kPasses,
                         mean ? "mean over fractions in [0, 1)" : "worst fraction 0.5");

            for (double rate : kRatesHz)
            {
                std::printf ("\n### Internal rate %g Hz\n\n", rate);
                printFrequencyHeader ("Read");
                printLossRow<2> (rate, mean);
                printLossRow<4> (rate, mean);
                printLossRow<6> (rate, mean);
                printLossRow<8> (rate, mean);
            }
        }
    }

    // ---- b. time domain confirmation --------------------------------------------------------------

    constexpr double kLoopRateHz = 88200.0;
    constexpr int kLineSize = 32768;       // power of two
    constexpr int kLoopDelay = 16384;      // samples, plus the fraction
    constexpr int kBurstLength = 8192;     // samples, Hann windowed tone, shorter than the delay
    constexpr int kCaptureMargin = 1024;   // samples around the measured repeat
    constexpr double kAgreementLimitDb = 0.1;
    constexpr double kAgreementRangeDb = 40.0;

    // Runs the burst through a float circular buffer with unit feedback and returns the level of the
    // 50th repeat at the tone frequency, relative to the input burst.
    template <int Points>
    double loopedLossDb (double frequencyHz)
    {
        const double omega = kTwoPi * frequencyHz / kLoopRateHz;
        const auto w = weightsAt<Points> (kWorstFraction);
        std::vector<float> line (kLineSize, 0.0f);
        std::complex<double> in = 0.0;
        std::complex<double> out = 0.0;

        const int captureStart = kPasses * kLoopDelay - kCaptureMargin;
        const int captureEnd = kPasses * kLoopDelay + kBurstLength + kPasses * Points + kCaptureMargin;

        for (int n = 0; n < captureEnd; ++n)
        {
            double read = 0.0;

            for (int k = 0; k < Points; ++k)
                read += w[static_cast<std::size_t> (k)]
                        * line[static_cast<std::size_t> ((n - (kLoopDelay - (Points / 2 - 1) + k)) & (kLineSize - 1))];

            double input = 0.0;

            if (n < kBurstLength)
            {
                input = static_cast<float> ((0.5 - 0.5 * std::cos (kTwoPi * n / kBurstLength)) * std::sin (omega * n));
                in += input * std::polar (1.0, -omega * n);
            }

            line[static_cast<std::size_t> (n & (kLineSize - 1))] = static_cast<float> (input + read);

            if (n >= captureStart)
                out += read * std::polar (1.0, -omega * n);
        }

        return toDb (std::abs (out) / std::abs (in));
    }

    template <int Points>
    void printLoopRows (double& worstDisagreementDb)
    {
        std::array<double, kFrequenciesHz.size()> measured {};

        for (std::size_t i = 0; i < kFrequenciesHz.size(); ++i)
            measured[i] = loopedLossDb<Points> (kFrequenciesHz[i]);

        std::printf ("| %d points, formula |", Points);
        for (double f : kFrequenciesHz)
            std::printf (" %.3f |", worstLossDb<Points> (f, kLoopRateHz));

        std::printf ("\n| %d points, looped |", Points);
        for (std::size_t i = 0; i < kFrequenciesHz.size(); ++i)
        {
            std::printf (" %.3f |", measured[i]);
            const double formula = worstLossDb<Points> (kFrequenciesHz[i], kLoopRateHz);

            if (formula > -kAgreementRangeDb)
                worstDisagreementDb = std::max (worstDisagreementDb, std::abs (measured[i] - formula));
        }
        std::printf ("\n");
    }

    bool printLoopTable()
    {
        double worst = 0.0;
        std::printf ("\n## Time domain check: %d real passes, float line, %g Hz, fraction 0.5 (dB)\n\n",
                     kPasses, kLoopRateHz);
        printFrequencyHeader ("Read");
        printLoopRows<2> (worst);
        printLoopRows<4> (worst);
        printLoopRows<6> (worst);
        printLoopRows<8> (worst);

        const bool agrees = worst <= kAgreementLimitDb;
        std::printf ("\nLargest formula/loop difference where the loss is under %g dB: %.6f dB (limit %g dB): %s\n",
                     kAgreementRangeDb, worst, kAgreementLimitDb, agrees ? "PASS" : "FAIL");
        return agrees;
    }

    // ---- c. maximum gain --------------------------------------------------------------------------

    template <int Points>
    void printMaxGain()
    {
        constexpr int kFractionSteps = 512;
        constexpr int kFrequencySteps = 4096;
        double maxGain = 0.0;

        for (int i = 0; i <= kFractionSteps; ++i)
            for (int bin = 0; bin <= kFrequencySteps; ++bin)
                maxGain = std::max (maxGain, gainAt<Points> (static_cast<double> (i) / kFractionSteps,
                                                             std::numbers::pi * bin / kFrequencySteps));

        std::printf ("| %d points | %.15f | %.3e |\n", Points, maxGain, maxGain - 1.0);
    }

    // ---- d. moving head ---------------------------------------------------------------------------

    constexpr double kToneHz = 10000.0;
    constexpr double kToneAmplitude = 0.501187233627272; // -6 dBFS
    constexpr double kCentreDelaySeconds = 0.375;
    constexpr double kModDepthSeconds = 0.005;
    constexpr double kModRateHz = 0.15;
    constexpr int kSincHalfTaps = 128;
    constexpr int kWindowOversampling = 4096; // window table points per sample
    constexpr double kKaiserBeta = 14.0;

    double besselI0 (double x) noexcept
    {
        double term = 1.0;
        double sum = 1.0;

        for (int k = 1; k < 60; ++k)
        {
            term *= (x * x) / (4.0 * k * k);
            sum += term;
        }

        return sum;
    }

    struct Trajectory
    {
        std::vector<float> input;  // same single precision history for every reader
        std::vector<int> delay;    // integer part, samples
        std::vector<double> fraction;
        int first = 0;             // first output sample
    };

    Trajectory makeTrajectory()
    {
        Trajectory t;
        const auto count = static_cast<int> (std::lround (kLoopRateHz / kModRateHz)); // one LFO period
        t.first = static_cast<int> ((kCentreDelaySeconds + kModDepthSeconds) * kLoopRateHz) + kSincHalfTaps + 8;
        t.input.resize (static_cast<std::size_t> (t.first + count));

        for (std::size_t n = 0; n < t.input.size(); ++n)
            t.input[n] = static_cast<float> (kToneAmplitude * std::sin (kTwoPi * kToneHz * static_cast<double> (n) / kLoopRateHz));

        for (int i = 0; i < count; ++i)
        {
            const double samples = kLoopRateHz
                                   * (kCentreDelaySeconds + kModDepthSeconds * std::sin (kTwoPi * kModRateHz * i / kLoopRateHz));
            const double whole = std::floor (samples);
            t.delay.push_back (static_cast<int> (whole));
            t.fraction.push_back (samples - whole);
        }

        return t;
    }

    std::vector<double> sincReference (const Trajectory& t)
    {
        std::vector<double> window (static_cast<std::size_t> (kSincHalfTaps * kWindowOversampling + 2), 0.0);

        for (int i = 0; i <= kSincHalfTaps * kWindowOversampling; ++i)
        {
            const double r = static_cast<double> (i) / (kSincHalfTaps * kWindowOversampling);
            window[static_cast<std::size_t> (i)] = besselI0 (kKaiserBeta * std::sqrt (1.0 - r * r)) / besselI0 (kKaiserBeta);
        }

        std::vector<double> out (t.delay.size());

        for (std::size_t i = 0; i < out.size(); ++i)
        {
            const int n = t.first + static_cast<int> (i);
            const double f = t.fraction[i];
            const double sinPiF = std::sin (std::numbers::pi * f);
            double sum = 0.0;

            for (int j = -(kSincHalfTaps - 1); j <= kSincHalfTaps; ++j)
            {
                const double x = static_cast<double> (j) - f;
                // sin (pi (j - f)) = -(-1)^j sin (pi f)
                const double sinc = x == 0.0 ? 1.0 : ((j & 1) != 0 ? sinPiF : -sinPiF) / (std::numbers::pi * x);
                const double position = std::min (std::abs (x), static_cast<double> (kSincHalfTaps)) * kWindowOversampling;
                const auto index = static_cast<std::size_t> (position);
                const double blend = position - static_cast<double> (index);
                const double taper = window[index] + blend * (window[index + 1] - window[index]);
                sum += sinc * taper * t.input[static_cast<std::size_t> (n - (t.delay[i] + j))];
            }

            out[i] = sum;
        }

        return out;
    }

    double referenceCheckDb (const Trajectory& t, const std::vector<double>& reference)
    {
        double error = 0.0;
        double power = 0.0;

        for (std::size_t i = 0; i < reference.size(); ++i)
        {
            const double past = static_cast<double> (t.first + static_cast<int> (i)) - (t.delay[i] + t.fraction[i]);
            const double ideal = kToneAmplitude * std::sin (kTwoPi * kToneHz * past / kLoopRateHz);
            error += (reference[i] - ideal) * (reference[i] - ideal);
            power += ideal * ideal;
        }

        return 10.0 * std::log10 (error / power);
    }

    template <int Points>
    void printMovingHead (const Trajectory& t, const std::vector<double>& reference)
    {
        std::vector<double> out (reference.size());

        for (std::size_t i = 0; i < out.size(); ++i)
        {
            const int n = t.first + static_cast<int> (i);
            const auto w = weightsAt<Points> (t.fraction[i]);
            double sum = 0.0;

            for (int k = 0; k < Points; ++k)
                sum += w[static_cast<std::size_t> (k)]
                       * t.input[static_cast<std::size_t> (n - (t.delay[i] - (Points / 2 - 1) + k))];

            out[i] = sum;
        }

        double error = 0.0;
        double power = 0.0;
        double cross = 0.0;
        double outPower = 0.0;

        for (std::size_t i = 0; i < out.size(); ++i)
        {
            error += (out[i] - reference[i]) * (out[i] - reference[i]);
            power += reference[i] * reference[i];
            cross += out[i] * reference[i];
            outPower += out[i] * out[i];
        }

        // What remains once the best constant gain is removed: the part that moves with the head.
        const double residual = outPower - cross * cross / power;

        std::printf ("| %d points | %.2f | %.2f | %.3f |\n", Points, 10.0 * std::log10 (error / power),
                     10.0 * std::log10 (residual / power), toDb (cross / power));
    }

    void printMovingHeadTable()
    {
        const auto t = makeTrajectory();
        const auto reference = sincReference (t);

        std::printf ("\n## Moving head: %g Hz at -6 dBFS, delay %g ms +/- %g ms at %g Hz, one pass at %g Hz\n\n",
                     kToneHz, kCentreDelaySeconds * 1000.0, kModDepthSeconds * 1000.0, kModRateHz, kLoopRateHz);
        std::printf ("Reference: %d-tap Kaiser windowed sinc on the same float history (RMS distance to the analytic "
                     "sine: %.1f dBc).\n\n", 2 * kSincHalfTaps, referenceCheckDb (t, reference));
        std::printf ("| Read | RMS difference (dBc) | without constant gain (dBc) | mean gain (dB) |\n|---|---:|---:|---:|\n");
        printMovingHead<2> (t, reference);
        printMovingHead<4> (t, reference);
        printMovingHead<6> (t, reference);
        printMovingHead<8> (t, reference);
    }

    // ---- e. cost ----------------------------------------------------------------------------------

    constexpr double kMinimumTimingSeconds = 0.2;
    constexpr int kTimingRepeats = 5;
    constexpr int kTimingBlock = 4096;

    volatile double sink = 0.0;

    template <int Points>
    double nanosecondsPerStereoRead()
    {
        std::vector<float> line (2 * kLineSize);
        for (std::size_t i = 0; i < line.size(); ++i)
            line[i] = static_cast<float> (std::sin (0.001 * static_cast<double> (i)));

        // Fractions change at every read so that the weights cannot be hoisted out of the loop.
        std::vector<double> fractions (kTimingBlock);
        for (std::size_t i = 0; i < fractions.size(); ++i)
            fractions[i] = std::fmod (static_cast<double> (i) * std::numbers::phi, 1.0);

        using Clock = std::chrono::steady_clock;
        double best = 1.0e30;
        int position = 0;

        for (int repeat = 0; repeat < kTimingRepeats; ++repeat)
        {
            const auto start = Clock::now();
            long long reads = 0;
            double elapsed = 0.0;
            double total = 0.0;

            while (elapsed < kMinimumTimingSeconds)
            {
                for (int block = 0; block < 64; ++block)
                {
                    for (int i = 0; i < kTimingBlock; ++i)
                    {
                        const auto w = weightsAt<Points> (fractions[static_cast<std::size_t> (i)]);
                        double left = 0.0;
                        double right = 0.0;

                        for (int k = 0; k < Points; ++k)
                        {
                            const auto index = static_cast<std::size_t> ((position - k) & (kLineSize - 1));
                            left += w[static_cast<std::size_t> (k)] * line[2 * index];
                            right += w[static_cast<std::size_t> (k)] * line[2 * index + 1];
                        }

                        total += left - right;
                        ++position;
                        position &= kLineSize - 1;
                    }
                }

                reads += 64LL * kTimingBlock;
                elapsed = std::chrono::duration<double> (Clock::now() - start).count();
            }

            sink = total;
            best = std::min (best, 1.0e9 * elapsed / static_cast<double> (reads));
        }

        return best;
    }

    void printCostTable()
    {
        std::printf ("\n## Cost of one stereo read (weights once, two channels)\n\n");
        std::printf ("Best of %d runs of at least %g s. The machine was not isolated.\n\n", kTimingRepeats,
                     kMinimumTimingSeconds);
        std::printf ("| Read | ns |\n|---|---:|\n");
        std::printf ("| 2 points | %.2f |\n", nanosecondsPerStereoRead<2>());
        std::printf ("| 4 points | %.2f |\n", nanosecondsPerStereoRead<4>());
        std::printf ("| 6 points | %.2f |\n", nanosecondsPerStereoRead<6>());
        std::printf ("| 8 points | %.2f |\n", nanosecondsPerStereoRead<8>());
    }
}

int main()
{
    std::printf ("# Interpolation bench\n");
    printLossTables();
    const bool agrees = printLoopTable();

    std::printf ("\n## Maximum gain (fractions 0..1, 0..Nyquist)\n\n| Read | max gain | max - 1 |\n|---|---:|---:|\n");
    printMaxGain<2>();
    printMaxGain<4>();
    printMaxGain<6>();
    printMaxGain<8>();

    printMovingHeadTable();
    std::fflush (stdout);
    printCostTable();
    return agrees ? 0 : 1;
}
