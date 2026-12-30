// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#define _USE_MATH_DEFINES
#include <cmath>
#include <algorithm>

#ifndef M_PI
#define M_PI 3.14159265358979323846f
#endif

namespace Tweakbench {

class TBMultiModeFilter {
public:
    enum class FilterType {
        LowPass = 0,
        HighPass = 1,
        BandPass = 2,
        BandReject = 3  // Notch
    };

    enum class Tuning {
        Legacy,    // original coefficients, byte-identical output
        Accurate   // pole-matched double-pass coefficients (see class notes)
    };

    TBMultiModeFilter() {
        calculateCoefficients();
    }

    void setTuning(Tuning t) {
        tuning = t;
        calculateCoefficients();
    }

    Tuning getTuning() const { return tuning; }

    void setSampleRate(double sr) {
        sampleRate = std::max(1.0f, sr);  // Prevent division by zero
        calculateCoefficients();
    }

    void setType(FilterType type) {
        filterType = type;
    }

    void setType(int type) {
        filterType = static_cast<FilterType>(std::max(0, std::min(3, type)));
    }

    void setCutoff(float freq) {
        cutoff = std::max(20.0f, std::min(20000.0f, freq));
        calculateCoefficients();
    }

    void setResonance(float res) {
        resonance = std::max(0.0f, std::min(1.0f, res));
        calculateCoefficients();
    }

    void setPolePair(double prewarpedCorner, double damping) noexcept {
        poleOverridden = true;
        overrideG = std::max(0.0f, prewarpedCorner);
        overrideZeta = std::max(0.0f, damping);
        calculateCoefficients();
    }

    /** Return to deriving the pole pair from setCutoff/setResonance. */
    void clearPolePair() noexcept {
        poleOverridden = false;
        calculateCoefficients();
    }

    bool hasPolePair() const noexcept { return poleOverridden; }

    void reset() {
        low = 0.0f;
        band = 0.0f;
        high = 0.0f;
        notch = 0.0f;
    }

    float process(float input) {
        // Denormal protection on input
        if (!std::isfinite(input)) input = 0.0f;

        // State variable filter algorithm
        // Two passes for better stability at high frequencies
        for (int i = 0; i < 2; ++i) {
            low += f * band;
            high = scale * input - low - q * band;
            band += f * high;
            notch = high + low;
        }

        // Denormal/NaN protection on state variables
        if (!std::isfinite(low)) low = 0.0f;
        if (!std::isfinite(band)) band = 0.0f;
        if (!std::isfinite(high)) high = 0.0f;

        // Select output based on filter type
        float output;
        switch (filterType) {
            case FilterType::LowPass:
                output = low;
                break;
            case FilterType::HighPass:
                output = high;
                break;
            case FilterType::BandPass:
                output = band;
                break;
            case FilterType::BandReject:
                output = notch;
                break;
            default:
                output = low;
                break;
        }

        // Final NaN check
        return std::isfinite(output) ? output : 0.0f;
    }

    FilterType getType() const { return filterType; }

private:
    void calculateCoefficients() {
        if (tuning == Tuning::Legacy) {
            calculateLegacyCoefficients();
            return;
        }
        calculateAccurateCoefficients();
    }

    void calculateLegacyCoefficients() {

        float normalizedFreq = cutoff / static_cast<float>(sampleRate);

        // Stability limit: keep normalized freq low enough that f stays stable
        // At 0.125, f ≈ 0.76 which is safe for a 2x oversampled SVF
        normalizedFreq = std::min(normalizedFreq, 0.125f);

        f = 2.0f * std::sin(static_cast<float>(M_PI) * normalizedFreq);

        // Hard limit on f coefficient for absolute safety
        f = std::min(f, 0.8f);

        // Q factor: higher resonance = lower damping
        // q ranges from 2 (no resonance) down to ~0.5 (high resonance)
        // More conservative range to prevent instability
        const float legacyResonance = std::min(resonance, 0.95f);
        q = 2.0f - legacyResonance * 1.5f;
        q = std::max(0.5f, q);  // Higher minimum q for stability

        // Scale factor for input
        scale = std::sqrt(q);
    }

    void calculateAccurateCoefficients() {
        // Pole-matched double-pass Chamberlin (see class notes). Everything in
        // double: 1 + D - T cancels catastrophically in float at low cutoffs.
        double g, zeta;
        if (poleOverridden) {
            g = overrideG;
            zeta = overrideZeta;
        } else {
            double fc = static_cast<double>(cutoff) / sampleRate;
            fc = std::max(0.0f, std::min(static_cast<double>(maxNormalizedCutoff), fc));

            const double qualityFactor = 0.5f * std::pow(20.0f, static_cast<double>(resonance));  // 0.5..10
            zeta = 0.5f / qualityFactor;

            // Internal rate is 2 fs, so the prewarped corner is tan(pi fc / (2 fs)).
            g = std::tan(M_PI * fc * 0.5f);
        }

        const double norm = 1.0f / std::sqrt(1.0f + 2.0f * zeta * g + g * g);

        f = static_cast<float>(2.0f * g * norm);
        q = static_cast<float>(2.0f * zeta * norm);
        scale = 1.0f;
    }

    static constexpr float maxNormalizedCutoff = 0.45f;

    FilterType filterType = FilterType::LowPass;
    Tuning tuning = Tuning::Legacy;
    double sampleRate = 44100.0f;
    float cutoff = 8000.0f;  // Default to 8kHz (audible) instead of 1kHz (muffled)
    float resonance = 0.0f;

    // Accurate-tuning pole override (setPolePair).
    bool poleOverridden = false;
    double overrideG = 0.0f;
    double overrideZeta = 1.0f;

    // Coefficients - initialized with valid defaults
    float f = 0.1f;
    float q = 2.0f;
    float scale = 1.414f;

    // State variables
    float low = 0.0f;
    float band = 0.0f;
    float high = 0.0f;
    float notch = 0.0f;
};

} // namespace Tweakbench
