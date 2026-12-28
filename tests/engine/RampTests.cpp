// SPDX-License-Identifier: AGPL-3.0-only
#include "Ramp.h"

#include <catch2/catch_test_macros.hpp>

using converse::LinearRamp;
using converse::Ramp;

TEST_CASE ("ramp is linear and lands exactly on its target", "[ramp]")
{
    Ramp ramp;
    ramp.reset (0.0f);
    ramp.setTarget (1.0f, 4);
    CHECK (ramp.moving());
    CHECK (ramp.next() == 0.25f);
    CHECK (ramp.next() == 0.5f);
    CHECK (ramp.next() == 0.75f);
    CHECK (ramp.next() == 1.0f);
    CHECK_FALSE (ramp.moving());
    CHECK (ramp.next() == 1.0f);
}

TEST_CASE ("repeating the target does not restart the ramp; zero length takes one sample", "[ramp]")
{
    LinearRamp<double> ramp;
    ramp.reset (1.0);
    ramp.setTarget (0.0, 2);
    CHECK (ramp.next() == 0.5);
    ramp.setTarget (0.0, 100);
    CHECK (ramp.next() == 0.0);
    CHECK_FALSE (ramp.moving());

    ramp.setTarget (3.0, 0);
    CHECK (ramp.value() == 0.0);
    CHECK (ramp.next() == 3.0);
}
