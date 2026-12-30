// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include <juce_audio_basics/juce_audio_basics.h>
#include "DSP/Effects/TBSpringReverb.h"

class BasterEngine
{
public:
    void prepare(double newSampleRate, float initialDrip)
    {
        sampleRate = newSampleRate > 0.0f ? newSampleRate : 44100.0f;
        smoothedDrip.reset(sampleRate, 0.03f);
        smoothedDrip.setCurrentAndTargetValue(initialDrip);
        // The stretch puts the coil's cut-off near 4.4 kHz at any rate.
        const int stretch = std::max(1, static_cast<int>(std::lround(sampleRate / (2.0f * 4400.0f))));
        for (size_t s = 0; s < springs.size(); ++s)
        {
            auto& spring = springs[s];
            spring.prepare(sampleRate, stretch, s == 0 ? 0.0331f : 0.0397f);
            spring.tail.prepare(sampleRate, 512);
            spring.tail.setMix(1.0f);
            spring.tail.setDamping(0.35f);
        }
        inputHighPass = onePole(130.0f);
        inputLowPass = onePole(4200.0f);
        clear();
    }

    void releaseResources() { clear(); }

    /** drip 0..1 (the parameter / 100). */
    void process(float* left, float* right, int numSamples, float targetDrip)
    {
        smoothedDrip.setTargetValue(targetDrip);
        if (targetDrip < 0.001f && !smoothedDrip.isSmoothing())
        {
            if (!idle)
                clear();
            return;
        }
        idle = false;

        for (int i = 0; i < numSamples; ++i)
        {
            const float drip = smoothedDrip.getNextValue();
            const float drive = 1.0f + 2.5f * drip;
            const float bounce = 0.30f + 0.38f * drip;
            const float ring = 0.62f + 0.27f * drip;
            const float wet = smooth(drip / 0.7f) * (0.6f + 0.4f * drip);
            const float dry = 1.0f - 0.4f * smooth((drip - 0.6f) / 0.4f);

            const float in[2] = { left[i], right[i] };
            float out[2];
            for (size_t s = 0; s < 2; ++s)
            {
                auto& spring = springs[s];
                // A little of the other side: one tank, two springs.
                const float send = 0.75f * in[s] + 0.25f * in[1 - s];
                spring.high += (send - spring.high) * inputHighPass;
                spring.low += (std::tanh((send - spring.high) * drive) / drive - spring.low) * inputLowPass;

                const float chirp = spring.coil(spring.low, bounce);
                spring.tail.setDecay(ring);
                const float tail = spring.tail.processSample(chirp);
                out[s] = in[s] * dry + std::tanh(0.65f * chirp + 0.75f * tail) * wet;
            }
            if (right == left)
                left[i] = 0.5f * (out[0] + out[1]);
            else
            {
                left[i] = out[0];
                right[i] = out[1];
            }
        }
    }

private:
    struct Spring
    {
        static constexpr int kStages = 80;
        static constexpr float kStretchGain = 0.68f;

        TBSpringReverb tail;
        std::vector<float> loop;
        std::vector<float> stages;      // kStages rings of `stretch` samples
        int stretch = 5;
        int loopPos = 0, stagePos = 0;
        float high = 0.0f, low = 0.0f, dull = 0.0f, dullCoeff = 0.5f;

        void prepare(double rate, int newStretch, double tripSeconds)
        {
            stretch = newStretch;
            loop.assign(static_cast<size_t>(std::max(8.0f, tripSeconds * rate)), 0.0f);
            stages.assign(static_cast<size_t>(kStages * stretch), 0.0f);
            dullCoeff = static_cast<float>(1.0f - std::exp(-6.283185307179586f * std::min(3600.0f, rate * 0.45f) / rate));
        }

        void clear()
        {
            std::fill(loop.begin(), loop.end(), 0.0f);
            std::fill(stages.begin(), stages.end(), 0.0f);
            loopPos = stagePos = 0;
            high = low = dull = 0.0f;
            tail.reset();
        }

        /** Once along the spring: the chirp, with its bounces fed back. */
        float coil(float x, float bounce) noexcept
        {
            x += loop[static_cast<size_t>(loopPos)] * bounce;
            for (int k = 0; k < kStages; ++k)
            {
                auto& memory = stages[static_cast<size_t>(k * stretch + stagePos)];
                const float y = kStretchGain * x + memory;
                memory = x - kStretchGain * y;
                x = y;
            }
            if (++stagePos >= stretch)
                stagePos = 0;
            dull += (x - dull) * dullCoeff;
            loop[static_cast<size_t>(loopPos)] = -dull;   // the far end turns it over
            if (++loopPos >= static_cast<int>(loop.size()))
                loopPos = 0;
            return dull;
        }
    };

    void clear()
    {
        for (auto& spring : springs)
            spring.clear();
        idle = true;
    }

    static float smooth(float x) noexcept
    {
        x = std::clamp(x, 0.0f, 1.0f);
        return x * x * (3.0f - 2.0f * x);
    }

    float onePole(double hz) const noexcept
    {
        return static_cast<float>(1.0f - std::exp(-6.283185307179586f * std::min(hz, sampleRate * 0.45f) / sampleRate));
    }

    double sampleRate = 44100.0f;
    std::array<Spring, 2> springs;
    float inputHighPass = 0.02f, inputLowPass = 0.5f;
    juce::SmoothedValue<float> smoothedDrip;
    bool idle = true;
};
