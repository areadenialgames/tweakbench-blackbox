// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "DSP/Utilities/TBOnePole.h"
#include "DSP/TBSmoothedParam.h"

#include <cmath>
#include <vector>
#include <algorithm>

namespace Tweakbench {

/**
 * TBPlateReverb - Simple plate-style reverb
 *
 * Uses Schroeder reverb topology:
 * - 4 parallel comb filters
 * - 2 series allpass filters
 * - Stereo spread via different delay times
 */
class TBPlateReverb {
public:
    TBPlateReverb() = default;

    void setSampleRate(double sr) {
        amount.reset(sr, amountRampSeconds);
        sampleRate = sr;
        combDampingCoeff = rateMatchOnePoleCoefficient(0.4f, sampleRate);

        // Initialize comb filters with prime-ish delay times for good diffusion
        // Delay times in ms: ~30, 34, 40, 45 (scaled for plate character)
        struct combDelaysMs_table { static constexpr size_t size() { return 4; } constexpr float operator[](size_t i) const { return i == 0 ? float(29.7f) : i == 1 ? float(33.7f) : i == 2 ? float(39.7f) : float(44.7f); } }; static constexpr combDelaysMs_table combDelaysMs {};
        struct combDelaysMs2_table { static constexpr size_t size() { return 4; } constexpr float operator[](size_t i) const { return i == 0 ? float(31.3f) : i == 1 ? float(35.3f) : i == 2 ? float(41.3f) : float(46.3f); } }; static constexpr combDelaysMs2_table combDelaysMs2 {}; // Slightly different for stereo

        for (int i = 0; i < 4; ++i) {
            combBaseL[i] = std::max<size_t>(1, static_cast<size_t>(sr * combDelaysMs[i] / 1000.0f));
            combBaseR[i] = std::max<size_t>(1, static_cast<size_t>(sr * combDelaysMs2[i] / 1000.0f));
            // Room for setSize() up to kMaxSizeScale without reallocating.
            combL[i].assign(static_cast<size_t>(static_cast<float>(combBaseL[i]) * kMaxSizeScale) + 1, 0.0f);
            combR[i].assign(static_cast<size_t>(static_cast<float>(combBaseR[i]) * kMaxSizeScale) + 1, 0.0f);
            combPosL[i] = 0;
            combPosR[i] = 0;
        }
        applySize();

        // Allpass filters: ~5ms and ~1.7ms
        struct apDelaysMs_table { static constexpr size_t size() { return 2; } constexpr float operator[](size_t i) const { return i == 0 ? float(5.0f) : float(1.7f); } }; static constexpr apDelaysMs_table apDelaysMs {};
        for (int i = 0; i < 2; ++i) {
            auto apSize = static_cast<size_t>(sr * apDelaysMs[i] / 1000.0f);
            allpassL[i].resize(apSize, 0.0f);
            allpassR[i].resize(apSize, 0.0f);
            apPosL[i] = 0;
            apPosR[i] = 0;
        }
    }

    /**
     * Stretch the wet/dry ramp (opt-in; set before setSampleRate, which
     * applies it). The wet plate can sit well above the dry level, so a mix
     * automated from dry to wet is a level change as much as a crossfade, and
     * at the house 10 ms it steps audibly (Looms uses 50 ms). The default
     * stays 10 ms, so every other caller renders exactly as before; the first
     * set after setSampleRate still snaps.
     */
    void setAmountRampSeconds(double seconds) {
        amountRampSeconds = seconds > 0.0f ? seconds : TBSmoothedParam::kDefaultRampSeconds;
    }

    void setAmount(float a) {
        // Wet/dry mix: 0 = dry, 1 = full wet
        amount.set(std::max(0.0f, std::min(1.0f, a)));
    }

    /**
     * Room size as a multiple of the base comb lengths, 0.5..2.0. The default
     * 1.0 is the original plate exactly, so callers that never set a size are
     * unchanged.
     */
    void setSize(float scale) {
        const float clamped = std::max(0.5f, std::min(kMaxSizeScale, scale));
        if (std::abs(clamped - sizeScale) < 1.0e-6f)
            return;
        sizeScale = clamped;
        applySize();
    }

    void setDecay(float d) {
        // Reverb decay: 0 = short, 1 = long
        float decayNorm = std::max(0.0f, std::min(1.0f, d));
        // Comb filter feedback: 0.7 to 0.95
        combFeedback = 0.7f + decayNorm * 0.25f;
    }

    void reset() {
        for (int i = 0; i < 4; ++i) {
            std::fill(combL[i].begin(), combL[i].end(), 0.0f);
            std::fill(combR[i].begin(), combR[i].end(), 0.0f);
            combPosL[i] = 0;
            combPosR[i] = 0;
        }
        for (int i = 0; i < 2; ++i) {
            std::fill(allpassL[i].begin(), allpassL[i].end(), 0.0f);
            std::fill(allpassR[i].begin(), allpassR[i].end(), 0.0f);
            apPosL[i] = 0;
            apPosR[i] = 0;
        }
    }

    void process(float inL, float inR, float& outL, float& outR) {
        // Advance the ramp before the dry early-out below, or a mix
        // ramping up from zero would stall on its own first sample.
        const float amountNow = amount.next();

        if (amountNow < 0.001f) {
            outL = inL;
            outR = inR;
            return;
        }

        // Sum comb filter outputs
        float combSumL = 0.0f;
        float combSumR = 0.0f;

        for (int i = 0; i < 4; ++i) {
            // Left channel comb
            if (!combL[i].empty()) {
                float delayed = combL[i][static_cast<size_t>(combPosL[i])];
                float newVal = inL + delayed * combFeedback;
                // Simple lowpass in feedback for warmth
                newVal = combFilterStateL[i]
                    + combDampingCoeff * (newVal - combFilterStateL[i]);
                // Flush denormals to prevent accumulation in long sessions
                if (std::abs(newVal) < 1e-15f) newVal = 0.0f;
                combFilterStateL[i] = newVal;
                combL[i][static_cast<size_t>(combPosL[i])] = newVal;
                combPosL[i] = static_cast<int>((static_cast<size_t>(combPosL[i]) + 1) % combLenL[i]);
                combSumL += delayed;
            }

            // Right channel comb
            if (!combR[i].empty()) {
                float delayed = combR[i][static_cast<size_t>(combPosR[i])];
                float newVal = inR + delayed * combFeedback;
                newVal = combFilterStateR[i]
                    + combDampingCoeff * (newVal - combFilterStateR[i]);
                // Flush denormals to prevent accumulation in long sessions
                if (std::abs(newVal) < 1e-15f) newVal = 0.0f;
                combFilterStateR[i] = newVal;
                combR[i][static_cast<size_t>(combPosR[i])] = newVal;
                combPosR[i] = static_cast<int>((static_cast<size_t>(combPosR[i]) + 1) % combLenR[i]);
                combSumR += delayed;
            }
        }

        // Scale comb sum
        combSumL *= 0.25f;
        combSumR *= 0.25f;

        // Pass through allpass filters for diffusion
        float wetL = processAllpass(combSumL, allpassL, apPosL);
        float wetR = processAllpass(combSumR, allpassR, apPosR);

        // Mix dry/wet
        outL = inL * (1.0f - amountNow) + wetL * amountNow;
        outR = inR * (1.0f - amountNow) + wetR * amountNow;
    }

private:
    static constexpr float kMaxSizeScale = 2.0f;

    void applySize() {
        for (int i = 0; i < 4; ++i) {
            const auto idx = static_cast<size_t>(i);
            combLenL[idx] = std::abs(sizeScale - 1.0f) < 1.0e-6f ? combBaseL[idx]
                : std::max<size_t>(1, static_cast<size_t>(static_cast<float>(combBaseL[idx]) * sizeScale));
            combLenR[idx] = std::abs(sizeScale - 1.0f) < 1.0e-6f ? combBaseR[idx]
                : std::max<size_t>(1, static_cast<size_t>(static_cast<float>(combBaseR[idx]) * sizeScale));
            combLenL[idx] = std::min(combLenL[idx], combL[idx].empty() ? size_t{1} : combL[idx].size());
            combLenR[idx] = std::min(combLenR[idx], combR[idx].empty() ? size_t{1} : combR[idx].size());
            if (static_cast<size_t>(combPosL[idx]) >= combLenL[idx]) combPosL[idx] = 0;
            if (static_cast<size_t>(combPosR[idx]) >= combLenR[idx]) combPosR[idx] = 0;
        }
    }

    float sizeScale = 1.0f;
    size_t combBaseL[4] = {}, combBaseR[4] = {};
    size_t combLenL[4] = { 1, 1, 1, 1 }, combLenR[4] = { 1, 1, 1, 1 };

    float processAllpass(float in, std::vector<float> ap[2], int pos[2]) {
        float out = in;
        const float apGain = 0.5f;

        for (int i = 0; i < 2; ++i) {
            if (ap[i].empty()) continue;

            float delayed = ap[i][static_cast<size_t>(pos[i])];
            float temp = out + delayed * apGain;
            ap[i][static_cast<size_t>(pos[i])] = temp;
            out = delayed - temp * apGain;
            pos[i] = static_cast<int>((static_cast<size_t>(pos[i]) + 1) % ap[i].size());
        }

        return out;
    }

    double sampleRate = 44100.0f;

    TBSmoothedParam amount;
    double amountRampSeconds = TBSmoothedParam::kDefaultRampSeconds;
    float combFeedback = 0.8f;
    float combDampingCoeff = 0.4f;

    // Comb filters (4 per channel)
    std::vector<float> combL[4];
    std::vector<float> combR[4];
    int combPosL[4] = {0};
    int combPosR[4] = {0};
    float combFilterStateL[4] = {0.0f};
    float combFilterStateR[4] = {0.0f};

    // Allpass filters (2 per channel)
    std::vector<float> allpassL[2];
    std::vector<float> allpassR[2];
    int apPosL[2] = {0};
    int apPosR[2] = {0};
};

} // namespace Tweakbench
