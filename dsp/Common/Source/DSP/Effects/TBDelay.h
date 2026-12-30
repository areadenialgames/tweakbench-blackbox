// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "DSP/Utilities/TBOnePole.h"
#include "DSP/TBSmoothedParam.h"

#include <cmath>
#include <vector>
#include <algorithm>

namespace Tweakbench {

/**
 * TBDelay - Simple stereo delay/echo effect
 *
 * Features:
 * - Adjustable delay time (synced to musical values)
 * - Feedback for repeating echoes
 * - Stereo ping-pong option
 * - Wet/dry mix
 */
class TBDelay {
public:
    TBDelay() = default;

    void setSampleRate(double sr) {
        amount.reset(sr);
        // Host sample-rate values are external input. Keep the rate finite and
        // the one-second storage allocation bounded before converting to size_t.
        sampleRate = (std::isfinite(sr) && sr > 0.0f)
            ? std::clamp(sr, 1.0f, 768000.0f)
            : 44100.0f;
        updateFilterCoefficients();

        // Max delay of 1 second unless setMaxDelaySeconds asked for more
        auto maxSamples = std::max<size_t>(
            2, static_cast<size_t>(sampleRate * static_cast<double>(maxDelaySeconds)));
        delayLineL.assign(maxSamples, 0.0f);
        delayLineR.assign(maxSamples, 0.0f);
        writePos = 0;

        const float maximumDelay = std::max(0.0f, static_cast<float>(maxSamples) - 2.0f);
        targetDelaySamples = std::min(
            static_cast<float>(sampleRate * static_cast<double>(delayTimeSeconds)),
            maximumDelay);
        currentDelaySamples = targetDelaySamples;
        filterStateL = 0.0f;
        filterStateR = 0.0f;
    }

    void setAmount(float a) {
        // Wet/dry mix: 0 = dry, 1 = wet
        amount.set(std::max(0.0f, std::min(1.0f, a)));
    }

    void setTime(float t) {
        // Delay time: 0 = short (50ms), 1 = long (500ms)
        float timeNorm = std::max(0.0f, std::min(1.0f, t));
        float delayMs = 50.0f + timeNorm * 450.0f;
        delayTimeSeconds = delayMs / 1000.0f;
        targetDelaySamples = static_cast<float>(sampleRate * static_cast<double>(delayTimeSeconds));
        const float maximumDelay =
            std::max(0.0f, static_cast<float>(delayLineL.size()) - 2.0f);
        targetDelaySamples = std::min(targetDelaySamples, maximumDelay);
    }

    /**
     * Storage for delays longer than one second. Call before setSampleRate()
     * (allocation happens there). The default 1 s keeps every existing user
     * byte-identical; Pudding asks for more so its long synced times fit.
     */
    void setMaxDelaySeconds(float seconds) {
        maxDelaySeconds = std::clamp(seconds, 1.0f, 30.0f);
    }

    /**
     * Delay time in seconds, bypassing setTime()'s 50-500 ms mapping. Clamped
     * to the allocated storage. Added 2026-10-11 for Pudding, whose tempo-sync
     * divisions ran up to 8 beats x16 but were squeezed into 50-500 ms.
     */
    void setTimeSeconds(float seconds) {
        delayTimeSeconds = std::max(0.001f, seconds);
        targetDelaySamples = static_cast<float>(sampleRate * static_cast<double>(delayTimeSeconds));
        const float maximumDelay =
            std::max(0.0f, static_cast<float>(delayLineL.size()) - 2.0f);
        targetDelaySamples = std::min(targetDelaySamples, maximumDelay);
    }

    void setFeedback(float f) {
        // Feedback amount: 0 = single echo, 1 = long repeats (capped at 0.85 for stability)
        feedback = std::max(0.0f, std::min(0.85f, f * 0.85f));
    }

    void reset() {
        std::fill(delayLineL.begin(), delayLineL.end(), 0.0f);
        std::fill(delayLineR.begin(), delayLineR.end(), 0.0f);
        writePos = 0;
        filterStateL = 0.0f;
        filterStateR = 0.0f;
        currentDelaySamples = targetDelaySamples;
    }

    void process(float inL, float inR, float& outL, float& outR) {
        // Advance the ramp before the dry early-out below, or a mix
        // ramping up from zero would stall on its own first sample.
        const float amountNow = amount.next();

        if (delayLineL.empty() || delayLineR.empty() || amountNow < 0.001f) {
            outL = inL;
            outR = inR;
            return;
        }

        const int bufSize = static_cast<int>(delayLineL.size());

        // Smooth delay time changes to prevent clicks with a ~10 ms time.
        currentDelaySamples +=
            (targetDelaySamples - currentDelaySamples) * delaySmoothingCoeff;

        // Calculate fractional read position for interpolation
        double readPos = std::fmod(static_cast<double>(writePos)
                                       - static_cast<double>(currentDelaySamples),
                                   static_cast<double>(bufSize));
        if (readPos < 0.0f)
            readPos += static_cast<double>(bufSize);

        // Floating-point rounding can turn a value just below zero into exactly
        // bufSize after the wrap. Keep both interpolation indices in storage.
        if (readPos >= static_cast<double>(bufSize))
            readPos = 0.0f;

        // Linear interpolation between two samples
        int readPos0 = static_cast<int>(readPos);
        int readPos1 = (readPos0 + 1) % bufSize;
        float frac = static_cast<float>(readPos - std::floor(readPos));

        // Read and interpolate delayed samples
        float delayedL = delayLineL[static_cast<size_t>(readPos0)] * (1.0f - frac) + delayLineL[static_cast<size_t>(readPos1)] * frac;
        float delayedR = delayLineR[static_cast<size_t>(readPos0)] * (1.0f - frac) + delayLineR[static_cast<size_t>(readPos1)] * frac;

        // Slight ping-pong: cross-feed a bit of the opposite channel
        float crossL = delayedL * 0.7f + delayedR * 0.3f;
        float crossR = delayedR * 0.7f + delayedL * 0.3f;

        // Lowpass filter in feedback path for warmer repeats
        filterStateL += feedbackFilterCoeff * (crossL - filterStateL);
        filterStateR += feedbackFilterCoeff * (crossR - filterStateR);

        // Write to delay line (input + filtered feedback)
        delayLineL[static_cast<size_t>(writePos)] = inL + filterStateL * feedback;
        delayLineR[static_cast<size_t>(writePos)] = inR + filterStateR * feedback;

        // Advance write position
        writePos = (writePos + 1) % bufSize;

        // Mix output
        outL = inL + delayedL * amountNow;
        outR = inR + delayedR * amountNow;
    }

private:
    void updateFilterCoefficients() noexcept {
        const float safeRate = sampleRate > 0.0f && std::isfinite(sampleRate)
            ? static_cast<float>(sampleRate)
            : 44100.0f;
        delaySmoothingCoeff = 1.0f - std::exp(-1.0f / (safeRate * 0.01f));
        feedbackFilterCoeff = rateMatchOnePoleCoefficient(0.5f, sampleRate);
    }

    double sampleRate = 44100.0f;

    TBSmoothedParam amount;
    float feedback = 0.3f;
    float delayTimeSeconds = 0.1f;
    float maxDelaySeconds = 1.0f;
    float targetDelaySamples = 4410.0f;   // Target delay (set by setTime)
    float currentDelaySamples = 4410.0f;  // Smoothed delay (interpolates toward target)

    std::vector<float> delayLineL;
    std::vector<float> delayLineR;
    int writePos = 0;

    float filterStateL = 0.0f;
    float filterStateR = 0.0f;
    float delaySmoothingCoeff = 1.0f - std::exp(-1.0f / (44100.0f * 0.01f));
    float feedbackFilterCoeff = 0.5f;
};

} // namespace Tweakbench
