// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

namespace Tweakbench {

class TBADSR {
public:
    TBADSR();

    void setSampleRate(double newRate);

    // Set envelope parameters (all times in seconds, sustain is 0-1)
    void setAttack(float attackSeconds);
    void setDecay(float decaySeconds);
    void setSustain(float sustainLevel);
    void setRelease(float releaseSeconds);

    // Set all parameters at once
    void setParameters(float attack, float decay, float sustain, float release);

    // Trigger envelope
    void noteOn();
    void noteOff();

    // Reset to idle state
    void reset();

    // Process single sample, returns envelope value (0-1)
    float getNextValue();

    // Process block of samples
    void processBlock(float* buffer, int numSamples);

    // Check if envelope is active (not idle)
    bool isActive() const;

private:
    enum class State {
        Idle,
        Attack,
        Decay,
        Sustain,
        Release
    };

    void calculateCoefficients();

    State state = State::Idle;
    double sampleRate = 44100.0f;

    float attackTime = 0.01f;
    float decayTime = 0.1f;
    float sustainLevel = 0.7f;

    // Largest step the sustain stage may take in one sample, so a sustain
    // level that moves under a held note ramps instead of jumping. Full
    // scale in 10 ms, recomputed with the sample rate.
    float sustainRampStep = 1.0f / (0.01f * 44100.0f);
    float releaseTime = 0.3f;

    float attackCoef = 0.0f;
    float decayCoef = 0.0f;
    float releaseCoef = 0.0f;

    float currentValue = 0.0f;
    float targetValue = 0.0f;
};

} // namespace Tweakbench
