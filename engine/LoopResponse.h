// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "WornModes.h"

namespace converse
{
// Settled, small-signal magnitude of one traversal, before feedback.
// An independent coefficient snapshot, never constructed on the audio thread.
class LoopResponse
{
public:
    LoopResponse (int mode, double wear, double feedback, double lowHz, double highHz, double hostRate);
    double gainAt (double hz) const noexcept;
private:
    double rate;
    bool clean, wornClean, lowOn, highOn;
    FirstOrderCoefficients cleanLow, cleanHigh;
    SecondOrderCoefficients low, high;
    WornShape shape;
};
}
