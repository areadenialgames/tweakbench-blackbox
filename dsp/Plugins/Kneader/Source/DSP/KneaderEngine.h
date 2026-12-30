// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cmath>
#include <juce_audio_basics/juce_audio_basics.h>
// The clock and filter are Throb's: a change there changes Kneader too.
#include "../../../Throb/Source/DSP/ThrobClock.h"
#include "../../../Throb/Source/DSP/ThrobFilter.h"

class KneaderEngine
{
public:
    struct Position
    {
        bool isPlaying = false;
        double bpm = 120.0f;
        bool hasPpq = false;
        double ppq = 0.0f;
    };

    void prepare(double newSampleRate, float initialKnead)
    {
        sampleRate = newSampleRate > 0.0f ? newSampleRate : 44100.0f;
        filter.prepare(sampleRate);
        filter.setType(Throb::ThrobFilter::Type::lowPass);
        smoothedKnead.reset(sampleRate, 0.03f);
        smoothedKnead.setCurrentAndTargetValue(initialKnead);
        clock.reset();
    }

    void releaseResources()
    {
        clock.reset();
        filter.reset();
    }

    /** knead 0..1 (the parameter / 100). */
    void process(float* left, float* right, int numSamples, float targetKnead, const Position& position)
    {
        smoothedKnead.setTargetValue(targetKnead);
        const double bpm = std::isfinite(position.bpm) && position.bpm > 0.0f ? position.bpm : 120.0f;
        const double beatsPerSample = bpm / (60.0f * sampleRate);
        if (position.isPlaying && position.hasPpq)
            clock.anchorToHost(position.ppq, 1.0f);

        const bool bypassed = targetKnead < 0.001f && !smoothedKnead.isSmoothing();
        // The press starts just before the beat, so the ramp down is no click
        // and the beat itself lands at the bottom.
        const double pressBeats = std::min(0.1f, 0.006f * sampleRate * beatsPerSample);

        for (int i = 0; i < numSamples; ++i)
        {
            const double phase = clock.nextSyncedPhase(beatsPerSample, 0.5f, 0.0f);
            if (bypassed)
                continue;

            const float knead = smoothedKnead.getNextValue();
            const float press = pressAt(phase, pressBeats, knead);

            // Gentle breathing (-3 dB) to a hard pump (-24 dB).
            const float depthDb = 24.0f * std::pow(knead, 1.3f);
            const float gain = std::exp(-0.115129255f * depthDb * press);

            const float dip = std::clamp((knead - 0.55f) / 0.45f, 0.0f, 1.0f);
            filter.setParameters(18000.0f * std::exp2(-5.6f * dip * press), 0.25f * dip);
            const float blend = std::min(1.0f, dip * 4.0f);

            left[i] = shape(0, left[i], blend) * gain;
            if (right != left)
                right[i] = shape(1, right[i], blend) * gain;
        }
    }

private:
    /** 1 = pressed all the way down, 0 = let go. */
    static float pressAt(double phase, double pressBeats, float knead) noexcept
    {
        if (phase > 1.0f - pressBeats)
        {
            const auto x = static_cast<float>((phase - (1.0f - pressBeats)) / pressBeats);
            return x * x * (3.0f - 2.0f * x);
        }
        // Back up over 45 % of the beat, or 82 % when kneading hard.
        const float length = 0.45f + 0.37f * knead;
        const float x = std::min(1.0f, static_cast<float>(phase) / length);
        const float letGo = x * x * (3.0f - 2.0f * x);
        return 1.0f - letGo;
    }

    float shape(int channel, float input, float blend) noexcept
    {
        const float filtered = filter.process(channel, input);
        return input + (filtered - input) * blend;
    }

    double sampleRate = 44100.0f;
    Throb::ThrobClock clock;
    Throb::ThrobFilter filter;
    juce::SmoothedValue<float> smoothedKnead;
};
