// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cmath>
#include <algorithm>

namespace Tweakbench {

/**
 * TBEnvelopeFollower - Audio level envelope follower with attack/release
 *
 * Extracts the amplitude envelope from an audio signal.
 * Supports two modes:
 * - Digital: Fast, crisp response for precise tracking
 * - Analog: Softer, smoothed response mimicking analog circuits
 */
class TBEnvelopeFollower {
public:
    enum class Mode {
        Digital = 0,
        Analog = 1
    };

    TBEnvelopeFollower() = default;

    void setSampleRate(double sr) {
        sampleRate = sr;
        calculateCoefficients();
    }

    void setMode(Mode m) {
        mode = m;
        calculateCoefficients();
    }

    void setMode(int m) {
        mode = (m == 0) ? Mode::Digital : Mode::Analog;
        calculateCoefficients();
    }

    // Attack time in seconds (how fast envelope rises)
    void setAttackTime(float seconds) {
        attackTime = std::max(0.0001f, seconds);
        calculateCoefficients();
    }

    // Release time in seconds (how fast envelope falls)
    void setReleaseTime(float seconds) {
        releaseTime = std::max(0.0001f, seconds);
        calculateCoefficients();
    }

    // Sensitivity/threshold for detection (0-1)
    void setSensitivity(float sens) {
        sensitivity = std::max(0.0f, std::min(1.0f, sens));
    }

    void reset() {
        envelope = 0.0f;
        smoothedEnvelope = 0.0f;
        previousInput = 0.0f;
    }

    // Process a single sample, returns envelope value (0-1)
    float process(float input) {
        float rectified;

        if (mode == Mode::Digital) {
            // Digital mode: precise full-wave rectification
            rectified = std::abs(input);
        } else {
            // Analog mode: softer rectification with slew limiting
            // Simulates diode characteristics
            float diff = input - previousInput;
            previousInput = input;

            // Soft rectification with some of the derivative mixed in
            rectified = std::abs(input) * 0.7f + std::abs(diff) * 0.3f;
            rectified = std::sqrt(rectified);  // Compress peaks
        }

        // Apply sensitivity scaling
        rectified *= (1.0f + sensitivity * 9.0f);  // 1x to 10x gain

        // Envelope follower with separate attack/release
        if (rectified > envelope) {
            // Attack
            envelope += attackCoef * (rectified - envelope);
        } else {
            // Release
            envelope += releaseCoef * (rectified - envelope);
        }

        if (mode == Mode::Analog) {
            // Additional smoothing pass for analog mode
            smoothedEnvelope += smoothCoef * (envelope - smoothedEnvelope);
            return std::min(1.0f, smoothedEnvelope);
        }

        return std::min(1.0f, envelope);
    }

    // Get current envelope value without processing
    float getEnvelope() const {
        return (mode == Mode::Analog) ? smoothedEnvelope : envelope;
    }

    // Check if envelope is above threshold
    bool isTriggered(float threshold = 0.01f) const {
        return getEnvelope() > threshold;
    }

private:
    void calculateCoefficients() {
        // Analog mode: much slower, sloppier response
        float attackMult = (mode == Mode::Digital) ? 1.0f : 8.0f;
        float releaseMult = (mode == Mode::Digital) ? 1.0f : 6.0f;

        // Time constants for RC-style envelope follower
        attackCoef = 1.0f - std::exp(-1.0f / (attackTime * attackMult * static_cast<float>(sampleRate)));
        releaseCoef = 1.0f - std::exp(-1.0f / (releaseTime * releaseMult * static_cast<float>(sampleRate)));

        // Extra smoothing coefficient for analog mode - much more smoothing
        float smoothTime = (mode == Mode::Digital) ? 0.005f : 0.08f;
        smoothCoef = 1.0f - std::exp(-1.0f / (smoothTime * static_cast<float>(sampleRate)));
    }

    Mode mode = Mode::Digital;
    double sampleRate = 44100.0f;
    float attackTime = 0.01f;   // 10ms default attack
    float releaseTime = 0.1f;   // 100ms default release
    float sensitivity = 0.5f;

    float attackCoef = 0.0f;
    float releaseCoef = 0.0f;
    float smoothCoef = 0.0f;
    float envelope = 0.0f;
    float smoothedEnvelope = 0.0f;
    float previousInput = 0.0f;
};

} // namespace Tweakbench
