// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#define _USE_MATH_DEFINES
#include <cmath>
#include <vector>
#include <algorithm>
#include "../Utilities/TBInterpolation.h"
#include "../TBSmoothedParam.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846f
#endif

namespace Tweakbench {

class TBChorus {
public:
    TBChorus() = default;

    void setSampleRate(double sr) {
        sampleRate = sr;
        amount.reset(sr);
        depth.reset(sr);
        baseDelay.reset(sr, delayRampSeconds);
        // Max delay of 50ms
        auto maxDelay = static_cast<size_t>(sr * 0.05f);
        delayLineL.resize(maxDelay, 0.0f);
        delayLineR.resize(maxDelay, 0.0f);
        writePos = 0;
        lfoPhase = 0.0f;
    }

    /**
     * Ramp time for the base delay (setDelay). Call before setSampleRate,
     * which applies it; a non-positive value keeps the house default.
     */
    void setDelayRampSeconds(double seconds) {
        delayRampSeconds = seconds > 0.0f ? seconds : TBSmoothedParam::kDefaultRampSeconds;
    }

    void setAmount(float a) {
        // 0 = dry, 1 = full wet
        amount.set(std::max(0.0f, std::min(1.0f, a)));
    }

    void setRate(float r) {
        // LFO rate in Hz (0.1 to 5 Hz typical)
        rate = 0.1f + std::max(0.0f, std::min(1.0f, r)) * 4.9f;
    }

    void setDepth(float d) {
        // Modulation depth (0 to 1)
        depth.set(std::max(0.0f, std::min(1.0f, d)));
    }

    void setDelay(float d) {
        // Base delay time (5ms to 30ms)
        baseDelay.set(0.005f + std::max(0.0f, std::min(1.0f, d)) * 0.025f);
    }

    void reset() {
        std::fill(delayLineL.begin(), delayLineL.end(), 0.0f);
        std::fill(delayLineR.begin(), delayLineR.end(), 0.0f);
        writePos = 0;
        lfoPhase = 0.0f;
    }

    void process(float inputL, float inputR, float& outputL, float& outputR) {
        if (delayLineL.empty() || delayLineR.empty()) {
            outputL = inputL;
            outputR = inputR;
            return;
        }

        const int bufSize = static_cast<int>(delayLineL.size());

        // LFO for modulation (two phases for stereo)
        float lfoL = std::sin(static_cast<float>(lfoPhase * 2.0f * M_PI));
        float lfoR = std::sin(static_cast<float>((lfoPhase + 0.25f) * 2.0f * M_PI));

        // Calculate modulated delay times. One next() per sample per ramp.
        const float amountNow = amount.next();
        float maxDepthSamples = depth.next() * 0.003f * static_cast<float>(sampleRate);
        float baseDelaySamples = baseDelay.next() * static_cast<float>(sampleRate);

        float delayL = baseDelaySamples + lfoL * maxDepthSamples;
        float delayR = baseDelaySamples + lfoR * maxDepthSamples;

        // Clamp delays safely. The lower bound is 2 samples so the Hermite
        // "newer" tap (one sample after readIdx0) is always history that has
        // already been written, never the slot this call is about to write.
        delayL = std::max(2.0f, std::min(delayL, static_cast<float>(bufSize - 2)));
        delayR = std::max(2.0f, std::min(delayR, static_cast<float>(bufSize - 2)));

        // Read from delay lines with 4-point Hermite interpolation.
        // For delay of 10.5 samples, interpolate between samples 10 and 11 samples
        // ago; the taps 9 and 12 samples ago set the end-point slopes.
        int readIdx0L = (writePos - static_cast<int>(delayL) + bufSize) % bufSize;
        int readIdx1L = (readIdx0L - 1 + bufSize) % bufSize;  // One MORE sample back (older)
        int readIdx0R = (writePos - static_cast<int>(delayR) + bufSize) % bufSize;
        int readIdx1R = (readIdx0R - 1 + bufSize) % bufSize;
        float fracL = delayL - std::floor(delayL);
        float fracR = delayR - std::floor(delayR);

        // Outer taps: one sample newer than readIdx0, one sample older than readIdx1
        int readIdxM1L = (readIdx0L + 1) % bufSize;
        int readIdx2L = (readIdx1L - 1 + bufSize) % bufSize;
        int readIdxM1R = (readIdx0R + 1) % bufSize;
        int readIdx2R = (readIdx1R - 1 + bufSize) % bufSize;

        // Interpolate: frac=0 gives readIdx0 (floor), frac=1 gives readIdx1 (ceiling)
        float wetL = hermite4(delayLineL[static_cast<size_t>(readIdxM1L)],
                              delayLineL[static_cast<size_t>(readIdx0L)],
                              delayLineL[static_cast<size_t>(readIdx1L)],
                              delayLineL[static_cast<size_t>(readIdx2L)], fracL);
        float wetR = hermite4(delayLineR[static_cast<size_t>(readIdxM1R)],
                              delayLineR[static_cast<size_t>(readIdx0R)],
                              delayLineR[static_cast<size_t>(readIdx1R)],
                              delayLineR[static_cast<size_t>(readIdx2R)], fracR);

        // Write to delay lines
        delayLineL[static_cast<size_t>(writePos)] = inputL;
        delayLineR[static_cast<size_t>(writePos)] = inputR;
        writePos = (writePos + 1) % bufSize;

        // Mix dry/wet
        outputL = inputL * (1.0f - amountNow * 0.5f) + wetL * amountNow;
        outputR = inputR * (1.0f - amountNow * 0.5f) + wetR * amountNow;

        // Advance LFO
        lfoPhase += static_cast<double>(rate) / sampleRate;
        if (lfoPhase >= 1.0f) lfoPhase -= 1.0f;
    }

    // Mono convenience method
    float process(float input) {
        float outL, outR;
        process(input, input, outL, outR);
        return (outL + outR) * 0.5f;
    }

private:
    double sampleRate = 44100.0f;

    TBSmoothedParam amount { 0.5f };
    float rate = 1.0f;
    TBSmoothedParam depth { 0.5f };
    TBSmoothedParam baseDelay { 0.015f };
    double delayRampSeconds = TBSmoothedParam::kDefaultRampSeconds;

    std::vector<float> delayLineL;
    std::vector<float> delayLineR;
    int writePos = 0;

    double lfoPhase = 0.0f;
};

} // namespace Tweakbench
