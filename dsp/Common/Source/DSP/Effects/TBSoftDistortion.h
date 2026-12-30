// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#define _USE_MATH_DEFINES
#include <cmath>
#include <algorithm>
#include "DSP/Utilities/TBAdaa.h"
#include "DSP/Utilities/TBTransferCurves.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846f
#endif

namespace Tweakbench {

class TBSoftDistortion {
public:
    TBSoftDistortion() = default;

    void setShape(float s) {
        // 0.0 = gentle, 1.0 = aggressive
        shape = std::max(0.0f, std::min(1.0f, s));
    }

    void setLimit(float l) {
        // Output ceiling (0.0 to 1.0)
        limit = std::max(0.01f, std::min(1.0f, l));
    }

    void setDrive(float d) {
        // Input gain (1.0 = unity, higher = more distortion)
        drive = std::max(0.1f, std::min(10.0f, d));
    }

    void reset() {
        previousDriven = 0.0f;
    }

    float process(float input) {
        // Apply input drive
        float x = input * drive;

        // ADAA history is the driven input, bounded so the antiderivative
        // difference stays finite for any input.
        const double driven = ADAA::sanitise(static_cast<double>(x));
        const double previous = previousDriven;
        previousDriven = driven;

        // Blend between different saturation curves based on shape
        float output;

        if (shape < 0.33f) {
            // Gentle: tanh saturation
            float blend = shape / 0.33f;
            float gentle = static_cast<float>(ADAA::scaledTanh(previous, driven, 1.0f));
            float medium = softClip(x);
            output = gentle * (1.0f - blend) + medium * blend;
        } else if (shape < 0.66f) {
            // Medium: polynomial soft clip
            float blend = (shape - 0.33f) / 0.33f;
            float medium = softClip(x);
            float hard = hardSoftClip(x);
            output = medium * (1.0f - blend) + hard * blend;
        } else {
            // Aggressive: approaching hard clip
            float blend = (shape - 0.66f) / 0.34f;
            float hard = hardSoftClip(x);
            float veryHard = asymmetricClip(previous, driven);
            output = hard * (1.0f - blend) + veryHard * blend;
        }

        // Apply output limit
        return output * limit;
    }

private:
    float shape = 0.5f;
    float limit = 1.0f;
    float drive = 1.0f;
    double previousDriven = 0.0f;   // ADAA x[n-1], one channel per instance

    // Polynomial soft clip (cubic)
    float softClip(float x) {
        if (x > 1.0f) return 2.0f / 3.0f;
        if (x < -1.0f) return -2.0f / 3.0f;
        return x - (x * x * x) / 3.0f;
    }

    // Harder soft clip
    float hardSoftClip(float x) {
        return TransferCurves::cubicHardClip(x);
    }

    // Asymmetric clip for more character: tanh(1.5x) above zero, tanh(1.2x)
    // below, anti-aliased with first-order ADAA over the driven input.
    float asymmetricClip(double previous, double current) {
        return static_cast<float>(ADAA::asymmetricTanh(previous, current, 1.5f, 1.0f, 1.2f, 1.0f));
    }
};

} // namespace Tweakbench
