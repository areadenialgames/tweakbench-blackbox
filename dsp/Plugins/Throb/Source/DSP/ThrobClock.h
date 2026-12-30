// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cmath>

namespace Throb
{

class ThrobClock
{
public:
    void reset() noexcept
    {
        cyclePosition = 0.0f;
        oneShotPhase = 1.0f;
        oneShotActive = false;
    }

    /** Lock the synced position to the host timeline. */
    void anchorToHost(double ppqPosition, double cycleQuarterNotes) noexcept
    {
        if (std::isfinite(ppqPosition) && cycleQuarterNotes > 0.0f)
            cyclePosition = ppqPosition / cycleQuarterNotes;
    }

    /**
     * Advance the synced position one sample and return the curve phase.
     * swingRatio is the share of each cycle PAIR given to the first cycle:
     * 0.5 is straight, 0.75 is hard swing.
     */
    double nextSyncedPhase(double cyclesPerSample, double swingRatio,
                           double phaseOffset) noexcept
    {
        const double phase = warp(cyclePosition, swingRatio, phaseOffset);
        cyclePosition += cyclesPerSample;
        // Keep the free-running value bounded; an even number preserves the
        // swing pair alignment.
        if (cyclePosition > 1048576.0f)
            cyclePosition -= 1048576.0f;
        return phase;
    }

    void trigger() noexcept
    {
        oneShotPhase = 0.0f;
        oneShotActive = true;
    }

    bool isOneShotActive() const noexcept { return oneShotActive; }

    /**
     * Advance the one-shot one sample. Returns the phase to read, or a value
     * >= 1 once the shot has finished (the curve then holds its rest level).
     */
    double nextOneShotPhase(double cyclesPerSample) noexcept
    {
        if (!oneShotActive)
            return 1.0f;

        const double phase = oneShotPhase;
        oneShotPhase += cyclesPerSample;
        if (oneShotPhase >= 1.0f)
            oneShotActive = false;
        return phase;
    }

    static double warp(double position, double swingRatio, double phaseOffset) noexcept
    {
        swingRatio = std::clamp(swingRatio, 0.5f, 0.9f);

        // Position inside the two-cycle swing pair, valid for negative
        // positions too (hosts report negative ppq during pre-roll).
        const double pair = position - 2.0f * std::floor(position * 0.5f);
        const double split = 2.0f * swingRatio;
        double local = pair < split ? pair / split
                                    : (pair - split) / (2.0f - split);

        local += phaseOffset;
        local -= std::floor(local);
        return local;
    }

private:
    double cyclePosition = 0.0f;
    double oneShotPhase = 1.0f;
    bool oneShotActive = false;
};

} // namespace Throb
