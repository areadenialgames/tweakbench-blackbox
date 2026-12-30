// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#define _USE_MATH_DEFINES
#include <cmath>
#include <algorithm>

#ifndef M_PI
#define M_PI 3.14159265358979323846f
#endif

namespace Tweakbench {

class TBClassicLadder {
public:
    enum class Tuning {
        Legacy,    // original coefficients, byte-identical output
        Accurate   // prewarped bilinear stages, -3 dB at the requested cutoff
    };

    TBClassicLadder() = default;

    void setTuning(Tuning t) {
        tuning = t;
        calculateCoefficients();
        setCutoff(requestedCutoff);   // re-clamp under the new floor
    }

    Tuning getTuning() const { return tuning; }

    void setSampleRate(double sr) {
        sampleRate = sr;
        calculateCoefficients();
    }

    void setCutoff(float freq) {
        requestedCutoff = freq;
        const float floor = tuning == Tuning::Accurate ? 5.0f : 20.0f;
        cutoff = std::max(floor, std::min(20000.0f, freq));
        calculateCoefficients();
    }

    void setResonance(float res) {
        // 0.0 to 1.0, higher values = more resonance
        resonance = std::max(0.0f, std::min(1.0f, res));
        calculateCoefficients();
    }

    /**
     * Set bass compensation amount (0.0 to 1.0)
     * At higher values, dry signal is mixed back proportional to resonance
     * to counteract the bass loss inherent in ladder filters.
     */
    void setBassCompensation(float amount) {
        bassCompensation = std::max(0.0f, std::min(1.0f, amount));
    }

    void reset() {
        stage[0] = stage[1] = stage[2] = stage[3] = 0.0f;
        delay[0] = delay[1] = delay[2] = delay[3] = 0.0f;
    }

    float process(float input) {
        // Feedback amount (resonance)
        float feedback = resonance * 4.0f;  // Scale for self-oscillation at max

        // Input with feedback
        float x = input - feedback * stage[3];

        // Flush a subnormal argument before tanh. ScopedNoDenormals sets
        // FTZ/DAZ, which covers the SSE arithmetic above, but glibc's tanh
        // special-cases subnormals with a branch on the bit pattern and takes a
        // slow path regardless of those flags. clap-validator measured Strainer
        // processing denormals 2.40x slower than normal audio on Linux; macOS
        // did not show it, which is why this only appeared on the second
        // platform. One compare per sample, and it changes no audible output:
        // tanh of a subnormal is that subnormal.
        if (std::abs(x) < 1.0e-30f)
            x = 0.0f;

        // Soft clip the input to prevent blowup
        x = std::tanh(x);

        // Four cascaded one-pole lowpass stages
        stage[0] = x * p + delay[0] * p - k * stage[0];
        stage[1] = stage[0] * p + delay[1] * p - k * stage[1];
        stage[2] = stage[1] * p + delay[2] * p - k * stage[2];
        stage[3] = stage[2] * p + delay[3] * p - k * stage[3];

        // Update delays
        delay[0] = x;
        delay[1] = stage[0];
        delay[2] = stage[1];
        delay[3] = stage[2];

        // Bass compensation: mix dry signal back proportional to resonance
        // This counteracts the bass loss from the feedback subtraction
        float bassComp = resonance * bassCompensation * 0.5f;
        return stage[3] + input * bassComp;
    }

private:
    void calculateCoefficients() {
        float fc = cutoff / static_cast<float>(sampleRate);
        fc = std::min(fc, 0.45f);  // Prevent instability

        if (tuning == Tuning::Legacy) {
            p = fc * (1.8f - 0.8f * fc);  // Attempt at tuning
            k = 2.0f * std::sin(fc * static_cast<float>(M_PI) * 0.5f) - 1.0f;
            return;
        }

        // Exact bilinear one-pole for the y = p (x + x_prev) - k y_prev stage:
        // H(z) = (g / (1 + g)) (1 + z^-1) / (1 - ((1 - g) / (1 + g)) z^-1),
        // unity at DC. The stage corner is pre-warped and scaled so the
        // four-stage -3 dB point is the requested cutoff (see class notes).
        const float g = std::tan(static_cast<float>(M_PI) * fc) / fourPoleMinus3dBFactor;
        p = g / (1.0f + g);
        k = (g - 1.0f) / (g + 1.0f);
    }

    // sqrt(2^(1/4) - 1): where |1 / (1 + (w / wc)^2)|^2 hits -3 dB.
    static constexpr float fourPoleMinus3dBFactor = 0.43496681f;

    double sampleRate = 44100.0f;
    float cutoff = 1000.0f;
    float resonance = 0.0f;
    float bassCompensation = 0.0f;  // 0 = classic behavior, 1 = full compensation
    Tuning tuning = Tuning::Legacy;
    float requestedCutoff = 1000.0f;

    float p = 0.0f;  // Pole coefficient
    float k = 0.0f;  // Feedback coefficient

    float stage[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    float delay[4] = {0.0f, 0.0f, 0.0f, 0.0f};
};

} // namespace Tweakbench
