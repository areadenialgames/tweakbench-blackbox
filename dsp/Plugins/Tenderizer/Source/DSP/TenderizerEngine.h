// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cmath>
#include <juce_audio_basics/juce_audio_basics.h>

class TenderizerEngine
{
public:
    void prepare(double newSampleRate, float initialPunch)
    {
        sampleRate = newSampleRate > 0.0f ? newSampleRate : 44100.0f;
        smoothedPunch.reset(sampleRate, 0.03f);
        smoothedPunch.setCurrentAndTargetValue(initialPunch);
        quickRise = coefficient(0.0004f);
        slowRise = coefficient(0.018f);
        shortFall = coefficient(0.055f);
        longFall = coefficient(0.32f);
        gainRise = coefficient(0.0005f);
        gainFall = coefficient(0.012f);
        clear();
    }

    void releaseResources() { clear(); }

    /** punch 0..1 (the parameter / 100). */
    void process(float* left, float* right, int numSamples, float targetPunch)
    {
        smoothedPunch.setTargetValue(targetPunch);
        if (targetPunch < 0.001f && !smoothedPunch.isSmoothing())
        {
            if (!idle)
                clear();
            return;
        }
        idle = false;

        for (int i = 0; i < numSamples; ++i)
        {
            const float punch = smoothedPunch.getNextValue();
            // The sides share one gain, so the picture does not move.
            const float level = std::max(std::abs(left[i]), std::abs(right[i]));

            // The slow ones follow the envelope, not the wave, so a steady note
            // of any pitch reads as neither a hit nor a tail.
            follow(quick, level, quickRise, shortFall);
            follow(slow, quick, slowRise, shortFall);
            follow(tail, quick, quickRise, longFall);

            const float hit = decibels((quick + kFloor) / (slow + kFloor));
            const float ringing = decibels((tail + kFloor) / (quick + kFloor));

            const float lift = std::min(14.0f, hit * 1.1f) * punch;
            const float cut = std::min(18.0f, ringing * 0.9f) * smooth((punch - 0.3f) / 0.7f);
            const float target = lift - cut;
            gainDb += (target - gainDb) * (target > gainDb ? gainRise : gainFall);

            const float gain = std::exp(0.115129255f * gainDb);
            left[i] = bend(left[i], gain);
            if (right != left)
                right[i] = bend(right[i], gain);
        }
    }

private:
    static constexpr float kFloor = 0.0003f;   // -70 dBFS: hiss is not a hit

    void clear()
    {
        quick = slow = tail = gainDb = 0.0f;
        idle = true;
    }

    static void follow(float& envelope, float level, float rise, float fall) noexcept
    {
        envelope += (level - envelope) * (level > envelope ? rise : fall);
    }

    /** Level difference in dB, less the ripple a low note leaves on the envelope. */
    static float decibels(float ratio) noexcept { return std::max(0.0f, 8.6858896f * std::log(ratio) - 1.0f); }

    /** Lifted peaks over -1 dBFS bend into the room under full scale; what the
        input already plays passes untouched. */
    static float bend(float x, float gain) noexcept
    {
        const float out = x * gain;
        if (gain <= 1.0f)
            return out;
        const float clean = std::max(0.891251f, std::abs(x));
        const float level = std::abs(out);
        if (level <= clean)
            return out;
        const float room = 1.0f - clean;
        const float bent = room > 1.0e-6f ? clean + room * std::tanh((level - clean) / room) : clean;
        return std::copysign(bent, out);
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

    double sampleRate = 44100.0f;
    float quickRise = 0.05f, slowRise = 0.001f, shortFall = 0.0006f, longFall = 0.00007f;
    float gainRise = 0.05f, gainFall = 0.002f;
    float quick = 0.0f, slow = 0.0f, tail = 0.0f, gainDb = 0.0f;
    juce::SmoothedValue<float> smoothedPunch;
    bool idle = true;
};
