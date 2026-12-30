// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#include "TBADSR.h"
#include <cmath>

namespace Tweakbench {

TBADSR::TBADSR() {
    calculateCoefficients();
}

void TBADSR::setSampleRate(double newRate) {
    sampleRate = newRate;
    sustainRampStep = 1.0f / (0.01f * static_cast<float>(sampleRate > 0.0f ? sampleRate : 44100.0f));
    calculateCoefficients();
}

void TBADSR::setAttack(float attackSeconds) {
    attackTime = std::max(0.001f, attackSeconds);
    calculateCoefficients();
}

void TBADSR::setDecay(float decaySeconds) {
    decayTime = std::max(0.001f, decaySeconds);
    calculateCoefficients();
}

void TBADSR::setSustain(float level) {
    sustainLevel = std::clamp(level, 0.0f, 1.0f);
}

void TBADSR::setRelease(float releaseSeconds) {
    releaseTime = std::max(0.001f, releaseSeconds);
    calculateCoefficients();
}

void TBADSR::setParameters(float attack, float decay, float sustain, float release) {
    attackTime = std::max(0.001f, attack);
    decayTime = std::max(0.001f, decay);
    sustainLevel = std::clamp(sustain, 0.0f, 1.0f);
    releaseTime = std::max(0.001f, release);
    calculateCoefficients();
}

void TBADSR::calculateCoefficients() {
    // Use exponential curves for natural-sounding envelopes
    // Coefficient = exp(-1 / (time * sampleRate))
    // This gives us a time constant where we reach ~63% of target

    // For attack, we want to reach 99% in the specified time
    // -ln(0.01) ≈ 4.6, so we use a multiplier
    const float attackSamples = static_cast<float>(static_cast<double>(attackTime) * sampleRate);
    attackCoef = std::exp(-4.6f / attackSamples);

    const float decaySamples = static_cast<float>(static_cast<double>(decayTime) * sampleRate);
    decayCoef = std::exp(-4.6f / decaySamples);

    const float releaseSamples = static_cast<float>(static_cast<double>(releaseTime) * sampleRate);
    releaseCoef = std::exp(-4.6f / releaseSamples);
}

void TBADSR::noteOn() {
    state = State::Attack;
    targetValue = 1.0f;
}

void TBADSR::noteOff() {
    if (state != State::Idle) {
        state = State::Release;
        targetValue = 0.0f;
    }
}

void TBADSR::reset() {
    state = State::Idle;
    currentValue = 0.0f;
    targetValue = 0.0f;
}

float TBADSR::getNextValue() {
    switch (state) {
        case State::Idle:
            currentValue = 0.0f;
            break;

        case State::Attack:
            currentValue = targetValue - (targetValue - currentValue) * attackCoef;
            if (currentValue >= 0.99f) {
                currentValue = 1.0f;
                state = State::Decay;
                targetValue = sustainLevel;
            }
            break;

        case State::Decay:
            currentValue = targetValue + (currentValue - targetValue) * decayCoef;
            if (currentValue <= sustainLevel + 0.001f) {
                currentValue = sustainLevel;
                state = State::Sustain;
            }
            break;

        case State::Sustain:
            {
                const float diff = sustainLevel - currentValue;
                if (diff > sustainRampStep)
                    currentValue += sustainRampStep;
                else if (diff < -sustainRampStep)
                    currentValue -= sustainRampStep;
                else
                    currentValue = sustainLevel;
            }
            break;

        case State::Release:
            currentValue = currentValue * releaseCoef;
            if (currentValue < 0.001f) {
                currentValue = 0.0f;
                state = State::Idle;
            }
            break;
    }

    return currentValue;
}

void TBADSR::processBlock(float* buffer, int numSamples) {
    for (int i = 0; i < numSamples; ++i) {
        buffer[i] = getNextValue();
    }
}

bool TBADSR::isActive() const {
    return state != State::Idle;
}

} // namespace Tweakbench
