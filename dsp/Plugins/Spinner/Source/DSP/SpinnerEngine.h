// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cmath>
#include <juce_audio_basics/juce_audio_basics.h>
#include "DSP/Effects/TBPhaser.h"

class SpinnerEngine
{
public:
    void prepare(double newSampleRate, float initialSpin)
    {
        sampleRate = newSampleRate > 0.0f ? newSampleRate : 44100.0f;
        phaser.setSampleRate(sampleRate);
        smoothedSpin.reset(sampleRate, 0.03f);
        smoothedSpin.setCurrentAndTargetValue(initialSpin);
        inertia = 1.0f - std::exp(-1.0f / (0.55f * sampleRate));
        clear();
    }

    void releaseResources() { clear(); }

    /** The turning speed at a knob position, once the bowl is up to it. */
    static double turnsPerSecond(double spin) noexcept { return 0.1f * std::pow(90.0f, spin); }

    /** spin 0..1 (the parameter / 100). */
    void process(float* left, float* right, int numSamples, float targetSpin)
    {
        smoothedSpin.setTargetValue(targetSpin);
        if (targetSpin < 0.001f && !smoothedSpin.isSmoothing())
        {
            if (!idle)
                clear();
            return;
        }
        if (idle)
        {
            idle = false;
            speed = std::log(turnsPerSecond(static_cast<double>(targetSpin)));
        }

        const double speedTarget = std::log(turnsPerSecond(static_cast<double>(targetSpin)));
        for (int i = 0; i < numSamples; ++i)
        {
            const float spin = smoothedSpin.getNextValue();
            speed += (speedTarget - speed) * inertia;   // even in octaves of speed
            const double hz = std::exp(speed);

            // Deepest notches where dry and swept copy are equal (depth 0.5).
            phaser.setRate(static_cast<float>(hz));
            phaser.setDepth(0.5f * smooth(spin / 0.2f));
            const float feedback = 0.15f + 0.6f * spin;
            phaser.setFeedback(feedback);

            float l = left[i], r = right[i];
            phaser.process(l, r);

            // The notches take level out; put a little of it back.
            const float trim = 1.0f + 0.06f * smooth(spin / 0.2f);

            turn += hz / sampleRate;
            turn -= std::floor(turn);
            const float swing = 0.6f * smooth((spin - 0.5f) / 0.5f) * static_cast<float>(std::sin(6.283185307179586f * turn));
            if (right == left)
                left[i] = l * trim * (1.0f - 0.5f * std::abs(swing));
            else
            {
                left[i] = l * trim * std::min(1.0f, 1.0f - swing);
                right[i] = r * trim * std::min(1.0f, 1.0f + swing);
            }
        }
    }

private:
    void clear()
    {
        phaser.reset();
        turn = 0.0f;
        idle = true;
    }

    static float smooth(float x) noexcept
    {
        x = std::clamp(x, 0.0f, 1.0f);
        return x * x * (3.0f - 2.0f * x);
    }

    double sampleRate = 44100.0f;
    Tweakbench::TBPhaser phaser;
    double speed = 0.0f;      // log of turns per second
    double inertia = 0.0f;
    double turn = 0.0f;
    juce::SmoothedValue<float> smoothedSpin;
    bool idle = true;
};
