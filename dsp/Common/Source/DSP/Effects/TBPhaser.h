// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#define _USE_MATH_DEFINES
#include <cmath>
#include <algorithm>
#include "DSP/TBSmoothedParam.h"
#include <array>

#ifndef M_PI
#define M_PI 3.14159265358979323846f
#endif

namespace Tweakbench {

/**
 * TBPhaser - 4-stage phaser with feedback and wide LFO sweep.
 *
 *   - 4 cascaded first-order all-pass stages (classic phaser count)
 *   - LFO sweeps 200 Hz → 4 kHz (log), wide enough to hear resonant peaks
 *     move across the spectrum
 *   - Feedback 0..0.95 routes the last stage back into stage 1 for a more
 *     pronounced, MXR-ish resonant sweep
 *   - Stereo LFO offset of 90° for natural width
 */
class TBPhaser
{
public:
    TBPhaser() = default;

    void setSampleRate(double sr)
    {
        depth.reset(sr);
        sampleRate = (std::isfinite(sr) && sr > 0.0f)
            ? std::clamp(sr, 1.0f, 768000.0f)
            : 44100.0f;
        lfoIncrement = lfoRate / static_cast<float>(sampleRate);
    }

    void setRate(float hz)
    {
        lfoRate = std::isfinite(hz)
            ? std::max(0.05f, std::min(20.0f, hz))
            : 1.0f;
        lfoIncrement = lfoRate / static_cast<float>(sampleRate);
    }

    void setDepth(float d)
    {
        depth.set(std::max(0.0f, std::min(1.0f, d)));
    }

    void setFeedback(float fb)
    {
        feedback = std::max(0.0f, std::min(0.95f, fb));
    }

    void reset()
    {
        lfoPhase = 0.0f;
        for (auto& ap : allpassL) ap.reset();
        for (auto& ap : allpassR) ap.reset();
        lastOutL = 0.0f;
        lastOutR = 0.0f;
    }

    void process(float& left, float& right)
    {
        // Advance the ramp before the bypass test, or a depth coming up from
        // zero would stall on its own first sample and never engage.
        const float depthNow = depth.next();
        if (depthNow < 0.001f)
            return;

        // LFO (triangle-ish sine); R lags L by 90° for stereo motion
        const float lfoL = std::sin(lfoPhase * 2.0f * static_cast<float>(M_PI));
        const float lfoR = std::sin((lfoPhase + 0.25f) * 2.0f * static_cast<float>(M_PI));
        lfoPhase += lfoIncrement;
        // A hostile low sample rate can make one increment exceed a full
        // cycle. Reduce modulo one so the phase stays bounded and finite.
        if (lfoPhase >= 1.0f)
            lfoPhase -= std::floor(lfoPhase);

        // Sweep 200 Hz → 4 kHz logarithmically (≈ 4.3 octaves)
        const float freqL = lfoToFreq(lfoL);
        const float freqR = lfoToFreq(lfoR);
        const float coefL = calculateAllpassCoefficient(freqL);
        const float coefR = calculateAllpassCoefficient(freqR);

        const float dryL = left;
        const float dryR = right;

        // Feedback from previous output into stage 1
        float wetL = left + lastOutL * feedback;
        float wetR = right + lastOutR * feedback;

        for (auto& ap : allpassL)
        {
            ap.setCoefficient(coefL);
            wetL = ap.process(wetL);
        }
        for (auto& ap : allpassR)
        {
            ap.setCoefficient(coefR);
            wetR = ap.process(wetR);
        }

        lastOutL = wetL;
        lastOutR = wetR;

        // Classic phaser sum: dry + wet (not crossfade) so the cancellations
        // between dry and the phase-shifted copy create the notches.
        left  = dryL + (wetL - dryL) * depthNow;
        right = dryR + (wetR - dryR) * depthNow;
    }

private:
    float lfoToFreq(float lfo) const
    {
        // Normalize to 0..1
        const float t = 0.5f + 0.5f * lfo;
        // Log sweep 200 Hz → 4 kHz (log2(4000/200) ≈ 4.32 octaves)
        const float requested = 200.0f * std::pow(20.0f, t);
        const float safeNyquistLimit = 0.45f * static_cast<float>(sampleRate);
        return std::min(requested, safeNyquistLimit);
    }

    float calculateAllpassCoefficient(float freq) const
    {
        const float omega = 2.0f * static_cast<float>(M_PI) * freq / static_cast<float>(sampleRate);
        const float tan_half = std::tan(omega * 0.5f);
        return (tan_half - 1.0f) / (tan_half + 1.0f);
    }

    // Standard first-order all-pass: H(z) = (c + z^-1) / (1 + c * z^-1)
    struct AllpassFilter
    {
        float process(float input)
        {
            const float output = coefficient * input + z1;
            z1 = input - coefficient * output;
            return output;
        }

        void setCoefficient(float c) { coefficient = c; }
        void reset() { z1 = 0.0f; }

        float coefficient = 0.0f;
        float z1 = 0.0f;
    };

    double sampleRate = 44100.0f;
    float lfoRate = 1.0f;
    float lfoIncrement = 0.0f;
    float lfoPhase = 0.0f;
    TBSmoothedParam depth { 0.3f };
    float feedback = 0.0f;

    static constexpr int NUM_STAGES = 4;
    std::array<AllpassFilter, NUM_STAGES> allpassL;
    std::array<AllpassFilter, NUM_STAGES> allpassR;

    float lastOutL = 0.0f;
    float lastOutR = 0.0f;
};

} // namespace Tweakbench
