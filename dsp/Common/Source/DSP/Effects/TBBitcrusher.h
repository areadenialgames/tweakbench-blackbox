// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <cmath>
#include <algorithm>

namespace Tweakbench {

class TBBitcrusher {
public:
    TBBitcrusher() {
        setCrush(0.0f);
    }

    // Set crush amount (0 = no effect, 1 = maximum crush)
    void setCrush(float amount) {
        crushAmount = std::clamp(amount, 0.0f, 1.0f);
        // Map crush 0-1 to bit depth 16-1
        // At crush=0, we have 16 bits (no effect)
        // At crush=1, we have ~1-2 bits (maximum crush)
        float bitDepth = 16.0f - (crushAmount * 14.5f);
        setBitDepth(bitDepth);
    }

    // Set bit depth directly (1-16 bits)
    void setBitDepth(float bits) {
        bits = std::clamp(bits, 1.0f, 16.0f);
        quantizationLevels = std::pow(2.0f, bits);
    }

    // Process single sample
    float processSample(float input) {
        if (crushAmount < 0.001f) {
            return input; // Bypass when no crush
        }
        // Quantize to reduced bit depth
        // Map [-1, 1] to [0, levels], quantize, then map back
        float scaled = (input + 1.0f) * 0.5f * quantizationLevels;
        float quantized = std::floor(scaled + 0.5f);
        return (quantized / quantizationLevels) * 2.0f - 1.0f;
    }

    // Process audio buffer in place
    void processBlock(juce::AudioBuffer<float>& buffer) {
        if (crushAmount < 0.001f) {
            return; // Bypass when no crush
        }
        for (int channel = 0; channel < buffer.getNumChannels(); ++channel) {
            auto samples = buffer.getWritePointer(channel);
            for (int i = 0; i < buffer.getNumSamples(); ++i) {
                samples[i] = processSample(samples[i]);
            }
        }
    }

private:
    float crushAmount = 0.0f;
    float quantizationLevels = 65536.0f; // 16-bit by default
};

} // namespace Tweakbench
