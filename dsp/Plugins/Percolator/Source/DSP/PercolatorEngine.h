// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include <juce_audio_basics/juce_audio_basics.h>
#include "DSP/Modulators/TBEuclidean.h"

class PercolatorEngine
{
public:
    static constexpr int kTaps = 8;

    struct Position
    {
        bool isPlaying = false;
        double bpm = 120.0f;
        bool hasPpq = false;
        double ppq = 0.0f;
    };

    void prepare(double newSampleRate, float initialPerk)
    {
        sampleRate = newSampleRate > 0.0f ? newSampleRate : 44100.0f;
        const auto size = static_cast<size_t>(std::ceil(sampleRate * (kTaps * 0.25f * 60.0f / kMinBpm + 0.1f)));
        lineL.assign(size, 0.0f);
        lineR.assign(size, 0.0f);
        smoothedPerk.reset(sampleRate, 0.03f);
        smoothedPerk.setCurrentAndTargetValue(initialPerk);
        glide = 1.0f - std::exp(-1.0f / (0.08f * sampleRate));
        gainMove = coefficient(0.02f);
        fastFall = coefficient(0.045f);
        slowFall = coefficient(0.28f);
        lowPassCoeff = onePole(7000.0f);
        highPassCoeff = onePole(180.0f);
        clear();
    }

    void releaseResources() { clear(); }

    /** How many of the eight taps bubble at a knob position. */
    static int bubblesAt(float perk) noexcept
    {
        return std::clamp(1 + static_cast<int>(perk * 6.999f), 1, 7);
    }

    /** perk 0..1 (the parameter / 100). */
    void process(float* left, float* right, int numSamples, float targetPerk, const Position& position)
    {
        smoothedPerk.setTargetValue(targetPerk);
        if (targetPerk < 0.001f && !smoothedPerk.isSmoothing())
        {
            if (!idle)
                clear();
            return;
        }
        if (lineL.empty())
            return;
        idle = false;

        const double bpm = std::isfinite(position.bpm) ? std::clamp(position.bpm, kMinBpm, 999.0f) : 120.0f;
        const double tapTarget = 0.25f * 60.0f / bpm * sampleRate;
        if (tapSamples < 0.0f)
            tapSamples = tapTarget;

        const int size = static_cast<int>(lineL.size());
        for (int i = 0; i < numSamples; ++i)
        {
            const float perk = smoothedPerk.getNextValue();
            tapSamples += (tapTarget - tapSamples) * glide;
            // Rotated so the first onset is the second tap: the brew answers
            // the beat instead of doubling it.
            pattern.set(kTaps, bubblesAt(perk), 1);

            const bool retune = --tuneCountdown <= 0;
            if (retune)
                tuneCountdown = 16;

            const float resonance = 2.2f + 5.0f * perk;
            float wetL = 0.0f, wetR = 0.0f;
            for (int t = 0; t < kTaps; ++t)
            {
                auto& bubble = bubbles[static_cast<size_t>(t)];
                bubble.gain += ((pattern.at((t + 1) % kTaps) ? 1.0f : 0.0f) - bubble.gain) * gainMove;
                const double delay = tapSamples * static_cast<double>(t + 1);
                const float tapped = 0.5f * (read(lineL, delay) + read(lineR, delay));

                // The bubble rises as its sound falls away.
                const float level = std::abs(tapped);
                bubble.fast = level > bubble.fast ? level : bubble.fast + (level - bubble.fast) * fastFall;
                bubble.slow = level > bubble.slow ? level : bubble.slow + (level - bubble.slow) * slowFall;
                if (retune)
                {
                    const float fallen = 1.0f - bubble.fast / (bubble.slow + 1.0e-5f);
                    const float octaves = 1.7f * std::clamp(fallen, 0.0f, 1.0f) + 0.21f * static_cast<float>(t);
                    bubble.tune(420.0f * std::exp2(octaves), resonance, static_cast<float>(sampleRate));
                }
                const float ring = bubble.process(tapped);
                const float sound = (0.30f * tapped + 1.15f * ring) * bubble.gain * (1.0f - 0.055f * static_cast<float>(t));

                const float side = (t % 2 == 0 ? -1.0f : 1.0f) * (0.35f + 0.06f * static_cast<float>(t));
                wetL += sound * std::min(1.0f, 1.0f - side);
                wetR += sound * std::min(1.0f, 1.0f + side);
            }

            // More bubbles, not more level.
            const float crowd = 1.0f / std::sqrt(0.6f + 0.4f * (1.0f + 6.0f * perk));
            wetL = std::tanh(wetL * crowd);
            wetR = std::tanh(wetR * crowd);

            const float brew = 0.15f + 0.45f * perk;
            const float lastL = colour(read(lineL, tapSamples * kTaps), lowL, highL);
            const float lastR = colour(read(lineR, tapSamples * kTaps), lowR, highR);
            lineL[static_cast<size_t>(writePos)] = left[i] + lastL * brew;
            lineR[static_cast<size_t>(writePos)] = right[i] + lastR * brew;
            if (++writePos >= size)
                writePos = 0;

            const float wet = 0.9f * smooth(perk / 0.35f);
            const float dry = 1.0f - 0.45f * smooth((perk - 0.55f) / 0.45f);
            if (right == left)
                left[i] = left[i] * dry + 0.5f * (wetL + wetR) * wet;
            else
            {
                left[i] = left[i] * dry + wetL * wet;
                right[i] = right[i] * dry + wetR * wet;
            }
        }
    }

private:
    static constexpr double kMinBpm = 70.0f;

    /** One tap's rising band-pass (trapezoidal state-variable form). */
    struct Bubble
    {
        float gain = 0.0f, fast = 0.0f, slow = 0.0f;
        float a1 = 0.0f, a2 = 0.0f, k = 1.0f, ic1 = 0.0f, ic2 = 0.0f, g = 0.0f;

        void tune(float hz, float q, float rate) noexcept
        {
            g = std::tan(3.14159265358979f * std::min(hz, rate * 0.4f) / rate);
            k = 1.0f / q;
            a1 = 1.0f / (1.0f + g * (g + k));
            a2 = g * a1;
        }

        float process(float x) noexcept
        {
            const float v3 = x - ic2;
            const float v1 = a1 * ic1 + a2 * v3;
            const float v2 = ic2 + g * v1;
            ic1 = 2.0f * v1 - ic1;
            ic2 = 2.0f * v2 - ic2;
            return v1 * std::sqrt(k);   // louder than unity peak would be, tamer than raw
        }
    };

    void clear()
    {
        std::fill(lineL.begin(), lineL.end(), 0.0f);
        std::fill(lineR.begin(), lineR.end(), 0.0f);
        writePos = 0;
        tapSamples = -1.0f;
        tuneCountdown = 0;
        bubbles = {};
        lowL = lowR = highL = highR = 0.0f;
        idle = true;
    }

    static float smooth(float x) noexcept
    {
        x = std::clamp(x, 0.0f, 1.0f);
        return x * x * (3.0f - 2.0f * x);
    }

    float coefficient(double seconds) const noexcept
    {
        return static_cast<float>(1.0f - std::exp(-1.0f / (seconds * sampleRate)));
    }

    float onePole(double hz) const noexcept
    {
        return static_cast<float>(1.0f - std::exp(-6.283185307179586f * std::min(hz, sampleRate * 0.45f) / sampleRate));
    }

    float colour(float x, float& low, float& high) const noexcept
    {
        low += (x - low) * lowPassCoeff;
        high += (low - high) * highPassCoeff;
        return std::tanh(low - high);
    }

    float read(const std::vector<float>& line, double delay) const noexcept
    {
        const int size = static_cast<int>(line.size());
        double pos = static_cast<double>(writePos) - std::clamp(delay, 1.0f, static_cast<double>(size) - 2.0f);
        if (pos < 0.0f)
            pos += static_cast<double>(size);
        const int i0 = static_cast<int>(pos) % size;
        const int i1 = (i0 + 1) % size;
        const auto frac = static_cast<float>(pos - std::floor(pos));
        return line[static_cast<size_t>(i0)] + (line[static_cast<size_t>(i1)] - line[static_cast<size_t>(i0)]) * frac;
    }

    double sampleRate = 44100.0f;
    std::vector<float> lineL, lineR;
    int writePos = 0;
    double tapSamples = -1.0f;
    double glide = 0.001f;
    Tweakbench::TBEuclidean pattern;
    std::array<Bubble, kTaps> bubbles {};
    int tuneCountdown = 0;
    float gainMove = 0.001f, fastFall = 0.001f, slowFall = 0.0001f;
    float lowPassCoeff = 0.5f, highPassCoeff = 0.02f;
    float lowL = 0.0f, lowR = 0.0f, highL = 0.0f, highR = 0.0f;
    juce::SmoothedValue<float> smoothedPerk;
    bool idle = true;
};
