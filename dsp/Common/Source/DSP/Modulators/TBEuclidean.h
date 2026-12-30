// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <array>
#include <algorithm>

namespace Tweakbench {

/**
 * TBEuclidean - Euclidean rhythm pulse generator.
 *
 * Distributes `pulses` note events as evenly as possible across `steps`
 * slots (the classic Euclidean / Bjorklund pattern), with an optional
 * rotation that shifts the whole pattern's start point.
 *
 * Uses the incremental "bucket" distribution (equivalent to Bjorklund for
 * the resulting onset set): for each step add `pulses`; whenever the
 * accumulator reaches `steps`, that step is an onset. This yields the
 * maximally-even pattern, e.g. 16/5 -> X..X..X.X..X..X.
 *
 * Header-only and allocation-free; safe to call from the audio thread.
 */
class TBEuclidean
{
public:
    static constexpr int kMaxSteps = 64;

    TBEuclidean() { regenerate(); }

    /** Set parameters and rebuild the pattern if anything changed. */
    void set(int newSteps, int newPulses, int newRotate)
    {
        newSteps  = std::clamp(newSteps, 1, kMaxSteps);
        newPulses = std::clamp(newPulses, 0, newSteps);
        // Rotation wraps within the step count.
        int rot = newRotate % newSteps;
        if (rot < 0) rot += newSteps;

        if (newSteps == steps && newPulses == pulses && rot == rotate)
            return;

        steps  = newSteps;
        pulses = newPulses;
        rotate = rot;
        regenerate();
    }

    int  getSteps() const          { return steps; }
    int  getPulses() const         { return pulses; }

    /** Is step `index` (0-based, pre-wrapped) an onset? */
    bool at(int index) const
    {
        if (index < 0 || index >= steps) return false;
        return pattern[static_cast<size_t>(index)];
    }

private:
    void regenerate()
    {
        std::array<bool, kMaxSteps> base{};
        if (pulses > 0)
        {
            // Seed the accumulator so the first onset lands on step 0
            // (canonical X...X...X... phase), then distribute evenly.
            int bucket = steps - pulses;
            for (int i = 0; i < steps; ++i)
            {
                bucket += pulses;
                if (bucket >= steps)
                {
                    bucket -= steps;
                    base[static_cast<size_t>(i)] = true;
                }
            }
        }

        // Apply rotation: pattern[i] = base[(i + rotate) % steps]
        for (int i = 0; i < steps; ++i)
        {
            int src = (i + rotate) % steps;
            pattern[static_cast<size_t>(i)] = base[static_cast<size_t>(src)];
        }
    }

    int steps  = 16;
    int pulses = 4;
    int rotate = 0;
    std::array<bool, kMaxSteps> pattern{};
};

} // namespace Tweakbench
