// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#define _USE_MATH_DEFINES
#include <cmath>
#include <algorithm>

#ifndef M_PI
#define M_PI 3.14159265358979323846f
#endif

namespace Tweakbench {

class TBLadderFilter {
public:
    TBLadderFilter() { calculateCoefficients(); }

    void setSampleRate(double sr) {
        sampleRate = std::max(1.0f, sr);
        calculateCoefficients();
    }

    /** Cutoff in Hz, clamped to 20..20000 Hz and then to 0.45 fs. */
    void setCutoff(float freq) {
        cutoff = std::max(20.0f, std::min(20000.0f, freq));
        calculateCoefficients();
    }

    /** Cutoff as a fraction of the sample rate (0..0.45). */
    void setCutoffNormalized(float fcOverFs) {
        cutoff = std::max(0.0f, std::min(maxNormalizedCutoff, fcOverFs)) * static_cast<float>(sampleRate);
        calculateCoefficients();
    }

    /** 0..1 -> loop gain 0..4 (see class notes for the overshoot at 1.0). */
    void setResonance(float res) {
        resonance = std::max(0.0f, std::min(1.0f, res));
        calculateCoefficients();
    }

    /** 0 = linear loop, 1 = tanh on the loop input (default). */
    void setSaturation(float amount) {
        saturation = std::max(0.0f, std::min(1.0f, amount));
        calculateCoefficients();
    }

    void setBassCompensation(float amount) {
        bassCompensation = std::max(0.0f, std::min(1.0f, amount));
    }

    void reset() {
        s[0] = s[1] = s[2] = s[3] = 0.0f;
    }

    float process(float input) {
        // Linear zero-delay solution of the loop: with each TPT stage written
        // as y = G x + S (S = s / (1 + g)), the fourth output is
        // y4 = G^4 u + sigma, and u = input - k y4 gives u directly.
        const float sigma = (G3 * s[0] + G2 * s[1] + G * s[2] + s[3]) * invOnePlusG;
        float u = (input - k * sigma) * invLoopGain;

        if (std::abs(u) < 1.0e-30f)
            u = 0.0f;

        // Soft clip inside the loop. Nonlinearity after the linear prediction
        // is the "cheap" method from the VA book: the clip only bends the
        // solution for large signals, so small-signal tuning is exact.
        if (saturation > 0.0f)
            u += saturation * (std::tanh(u) - u);

        float y = u;
        for (int i = 0; i < 4; ++i) {
            const float v = (y - s[i]) * G;
            y = v + s[i];
            s[i] = y + v;
        }

        const float bassComp = resonance * bassCompensation * 0.5f;
        return y + input * bassComp;
    }

    float getCutoff() const { return cutoff; }
    float getResonance() const { return resonance; }

private:
    static constexpr float maxNormalizedCutoff = 0.45f;

    void calculateCoefficients() {
        float fc = cutoff / static_cast<float>(sampleRate);
        fc = std::max(0.0f, std::min(maxNormalizedCutoff, fc));

        g = std::tan(static_cast<float>(M_PI) * fc);
        G = g / (1.0f + g);
        G2 = G * G;
        G3 = G2 * G;
        invOnePlusG = 1.0f / (1.0f + g);

        k = resonance * (4.0f + 0.1f * saturation);
        invLoopGain = 1.0f / (1.0f + k * G2 * G2);
    }

    double sampleRate = 44100.0f;
    float cutoff = 1000.0f;
    float resonance = 0.0f;
    float saturation = 1.0f;
    float bassCompensation = 0.0f;

    float g = 0.0f;            // tan(pi fc / fs)
    float G = 0.0f;            // g / (1 + g)
    float G2 = 0.0f;
    float G3 = 0.0f;
    float invOnePlusG = 1.0f;
    float k = 0.0f;            // loop gain
    float invLoopGain = 1.0f;  // 1 / (1 + k G^4)

    float s[4] = {0.0f, 0.0f, 0.0f, 0.0f};
};

} // namespace Tweakbench
