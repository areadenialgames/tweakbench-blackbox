// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cmath>

namespace Tweakbench {

/**
 * TBHostSync - Deterministic sequencer state from the host timeline
 *
 * Free-running step accumulators drift whenever the host gates processing
 * jumps the playhead (loop cycles,
 * relocates), or ramps the tempo. Deriving the step state from ppqPosition
 * each block keeps a sequencer locked to the musical grid through all of
 * those, while the per-sample accumulator still advances normally inside
 * the block.
 */
struct TBStepAnchor {
    int step = 0;              // step index within [start..end]
    double accumulator = 0.0f;  // samples already elapsed inside this step
    bool movingForward = true; // ping-pong travel direction
};

/**
 * Derive the sequencer state for a musical position.
 *
 * stepsElapsed: absolute position in steps (ppqPosition * stepsPerBeat).
 *               May be negative during host count-in / pre-roll.
 * start/end:    inclusive pattern range (start <= end assumed).
 * bounce:       false = forward loop, true = ping-pong. The ping-pong
 *               period plays start..end then end-1..start+1, matching the
 *               suite's bouncing sequencers.
 */
inline TBStepAnchor anchorStepToPosition(double stepsElapsed, int start, int end,
                                         bool bounce, double samplesPerStep)
{
    TBStepAnchor anchor;
    anchor.step = start;

    if (!std::isfinite(stepsElapsed) || samplesPerStep <= 0.0f)
        return anchor;

    const double floorSteps = std::floor(stepsElapsed);
    anchor.accumulator = (stepsElapsed - floorSteps) * samplesPerStep;

    const int range = end - start + 1;
    if (range <= 1)
        return anchor;

    const auto whole = static_cast<long long>(floorSteps);

    if (!bounce)
    {
        const auto r = static_cast<long long>(range);
        anchor.step = start + static_cast<int>(((whole % r) + r) % r);
        return anchor;
    }

    const auto period = static_cast<long long>(2 * (range - 1));
    const int k = static_cast<int>(((whole % period) + period) % period);
    anchor.step = (k < range) ? start + k
                              : start + static_cast<int>(period) - k;
    anchor.movingForward = k < range - 1;
    return anchor;
}

/**
 * Distance in steps between an anchor and the sequencer's current state,
 * measured around the pattern period. Callers re-anchor only when this
 * exceeds a tolerance (0.25 steps works well), so per-block floating-point
 * jitter never causes a snap but suspension gaps and loop jumps do.
 */
inline double stepDriftFromAnchor(const TBStepAnchor& anchor, int step,
                                  double accumulator, bool movingForward,
                                  int start, int end, bool bounce,
                                  double samplesPerStep)
{
    if (samplesPerStep <= 0.0f)
        return 0.0f;

    const int range = end - start + 1;
    if (range <= 1)
        return 0.0f;

    const double period = bounce ? 2.0f * static_cast<double>(range - 1)
                                 : static_cast<double>(range);

    // Position within the pattern period; the downward ping-pong leg folds
    // into [range-1, period).
    const auto periodPosition = [&](int s, double acc, bool forward) {
        const double offset = static_cast<double>(s - start);
        const double frac = std::clamp(acc / samplesPerStep, 0.0f, 1.0f);
        if (!bounce || forward)
            return offset + frac;
        return (period - offset) + frac;
    };

    double diff = std::fabs(periodPosition(anchor.step, anchor.accumulator, anchor.movingForward)
                            - periodPosition(step, accumulator, movingForward));
    diff = std::fmod(diff, period);
    return std::min(diff, period - diff);
}

} // namespace Tweakbench
