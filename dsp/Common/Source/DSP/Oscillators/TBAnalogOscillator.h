// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#define _USE_MATH_DEFINES
#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "TBPolyBLEP.h"
#include "DSP/TBSmoothedParam.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846f
#endif

namespace Tweakbench {

class TBAnalogOscillator {
public:
    enum class Waveform {
        Sine = 0,
        Saw,
        Triangle,
        Pulse,
        Noise,
        NumWaveforms
    };

    TBAnalogOscillator() {
        // Seed the random number generator
        noiseState = 12345;
    }

    void setSampleRate(double sr) {
        phaseOffset.reset(sr);
        sampleRate = sr;
    }

    void setFrequency(double freq) {
        frequency = freq;
        phaseIncrement = frequency / sampleRate;
    }

    void setWaveform(Waveform wf) {
        waveform = wf;
    }

    void setWaveform(int index) {
        if (index >= 0 && index < static_cast<int>(Waveform::NumWaveforms)) {
            waveform = static_cast<Waveform>(index);
        }
    }

    void setPulseWidth(float pw) {
        // pw: 0.0 to 1.0, 0.5 = square wave
        pulseWidth = std::max(0.01f, std::min(0.99f, pw));
    }

    void setPhaseOffset(float offset) {
        // offset: 0.0 to 1.0
        phaseOffset.set(std::max(0.0f, std::min(1.0f, offset)));
    }

    void reset() {
        phase = 0.0f;
    }

    // Band-limit saw / triangle / pulse (default on). Sine and noise ignore it.
    void setBandLimited(bool enabled) {
        bandLimited = enabled;
    }

    bool isBandLimited() const { return bandLimited; }

    float process() {
        float output = 0.0f;
        double effectivePhase = phase + phaseOffset.next();
        if (effectivePhase >= 1.0f) effectivePhase -= 1.0f;

        switch (waveform) {
            case Waveform::Sine:
                output = static_cast<float>(std::sin(effectivePhase * 2.0f * M_PI));
                break;

            case Waveform::Saw:
                // Saw: -1 to 1 over one cycle, drops by 2 at the wrap
                output = static_cast<float>(2.0f * effectivePhase - 1.0f);
                if (bandLimited) {
                    output -= computePolyBLEP(effectivePhase, phaseIncrement);
                }
                break;

            case Waveform::Triangle:
                // Triangle: up from -1 to 1, then down. Slope is +/-4 per cycle,
                // so each corner is a slope change of 8 * phaseIncrement per sample.
                if (effectivePhase < 0.5f) {
                    output = static_cast<float>(4.0f * effectivePhase - 1.0f);
                } else {
                    output = static_cast<float>(3.0f - 4.0f * effectivePhase);
                }
                if (bandLimited) {
                    const double cornerGain = 8.0f * phaseIncrement;
                    double halfPhase = effectivePhase - 0.5f;
                    if (halfPhase < 0.0f) halfPhase += 1.0f;
                    output += static_cast<float>(cornerGain * computePolyBLAMP(effectivePhase, phaseIncrement));
                    output -= static_cast<float>(cornerGain * computePolyBLAMP(halfPhase, phaseIncrement));
                }
                break;

            case Waveform::Pulse:
                // Pulse with variable width: rises at phase 0, falls at pulseWidth
                output = (effectivePhase < pulseWidth) ? 1.0f : -1.0f;
                if (bandLimited) {
                    double fallPhase = effectivePhase - static_cast<double>(pulseWidth);
                    if (fallPhase < 0.0f) fallPhase += 1.0f;
                    output += computePolyBLEP(effectivePhase, phaseIncrement);
                    output -= computePolyBLEP(fallPhase, phaseIncrement);
                }
                break;

            case Waveform::Noise:
                // White noise using simple LCG
                output = generateNoise();
                break;

            case Waveform::NumWaveforms:
            default:
                break;
        }

        // Advance phase
        phase += phaseIncrement;
        if (phase >= 1.0f) {
            phase -= 1.0f;
        }

        return output;
    }

    // Get current phase (0-1)
    double getPhase() const { return phase; }

    // Set phase directly (for sync)
    void setPhase(double p) { phase = p; }

private:
    // Simple white noise generator using linear congruential generator
    float generateNoise() {
        noiseState = noiseState * 1103515245 + 12345;
        return static_cast<float>(static_cast<int>(noiseState >> 16) & 0x7FFF) / 16384.0f - 1.0f;
    }

    double sampleRate = 44100.0f;
    double frequency = 440.0f;
    double phase = 0.0f;
    double phaseIncrement = 0.0f;
    float pulseWidth = 0.5f;
    TBSmoothedParam phaseOffset { 0.0f };
    Waveform waveform = Waveform::Sine;
    bool bandLimited = true;

    // Noise state
    unsigned int noiseState = 12345;
};

} // namespace Tweakbench
