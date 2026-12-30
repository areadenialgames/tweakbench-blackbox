// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

namespace Tweakbench {

/** Step residual around phase 0 for a discontinuity of height 2. */
inline float computePolyBLEP(double p, double inc)
{
    if (p < inc) {
        // Just passed discontinuity
        double t = p / inc;
        return static_cast<float>(t + t - t * t - 1.0f);
    } else if (p > 1.0f - inc) {
        // Approaching discontinuity
        double t = (p - 1.0f) / inc;
        return static_cast<float>(t * t + t + t + 1.0f);
    }
    return 0.0f;
}

/** Ramp (slope-change) residual around phase 0 for a unit slope change. */
inline float computePolyBLAMP(double p, double inc)
{
    if (p < inc) {
        // Just passed the corner: (1 - t)^3 / 6
        double t = 1.0f - p / inc;
        return static_cast<float>(t * t * t * (1.0f / 6.0f));
    } else if (p > 1.0f - inc) {
        // Approaching the corner: (t + 1)^3 / 6 with t = (p - 1) / inc
        double t = (p - 1.0f) / inc + 1.0f;
        return static_cast<float>(t * t * t * (1.0f / 6.0f));
    }
    return 0.0f;
}

} // namespace Tweakbench
