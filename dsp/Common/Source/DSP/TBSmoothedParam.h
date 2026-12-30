// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

namespace Tweakbench
{

class TBSmoothedParam
{
public:
    /** The house ramp: long enough to hide a step, short enough that a
        deliberate sweep still feels immediate. */
    static constexpr double kDefaultRampSeconds = 0.01f;

    explicit TBSmoothedParam(float initial = 0.0f) noexcept : initialValue(initial)
    {
        value.setCurrentAndTargetValue(initial);
    }

    /**
     * Prepare the ramp and arm the snap. Call from prepareToPlay (or wherever
     * the module learns its sample rate); the next set() jumps rather than
     * ramps.
     */
    void reset(double sampleRate, double rampSeconds = kDefaultRampSeconds) noexcept
    {
        value.reset(sampleRate > 0.0f ? sampleRate : 44100.0f, rampSeconds);
        value.setCurrentAndTargetValue(initialValue);
        primed = false;
    }

    void arm() noexcept { primed = false; }

    /** Set the target. The first call after reset() snaps; later calls ramp. */
    void set(float target) noexcept
    {
        if (primed)
        {
            value.setTargetValue(target);
        }
        else
        {
            value.setCurrentAndTargetValue(target);
            primed = true;
        }
    }

    /** Advance one sample and return the new value. */
    float next() noexcept { return value.getNextValue(); }

    /** The current value without advancing. */
    float current() const noexcept { return value.getCurrentValue(); }

    /** Whether the ramp is still moving; lets a caller skip per-sample work. */
    bool isSmoothing() const noexcept { return value.isSmoothing(); }

private:
    juce::SmoothedValue<float> value;
    float initialValue = 0.0f;
    bool primed = false;
};

} // namespace Tweakbench
