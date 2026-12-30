// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <juce_audio_basics/juce_audio_basics.h>

class MincerEngine
{
public:
    struct Position
    {
        bool hasPosition = false;    // the playhead returned a position at all
        bool isPlaying = false;
        bool hasBpm = false;
        double bpm = 120.0f;
        bool hasPpq = false;
        double ppq = 0.0f;
        bool hasTimeInSamples = false;
        std::int64_t timeInSamples = 0;
    };

    void prepare(double sr, float initialChop)
    {
        sampleRate = sr;
        releaseResources();
        smoothedChop.reset(sr, 0.03f);  // 30ms smoothing for rate changes
        smoothedChop.setCurrentAndTargetValue(initialChop);
    }

    void releaseResources()
    {
        gatePhase = 0.0f;
        smoothedGain = 1.0f;
        expectedHostSamplePosition = 0;
        expectedHostPpqPosition = 0.0f;
        hasExpectedHostSamplePosition = false;
        hasExpectedHostPpqPosition = false;
        wasTransportPlaying = false;
        gateWasBypassed = true;
    }

    /** chop 0..1 (the parameter / 100). */
    void process(float* left, float* right, int numSamples, float targetChop, const Position& position)
    {
        smoothedChop.setTargetValue(targetChop);

        double hostBpm = 120.0f;
        double hostPpqPosition = 0.0f;
        bool hasHostPpqPosition = false;
        bool transportPlaying = false;
        bool shouldAnchorGatePhase = false;

        if (position.hasPosition)
        {
            transportPlaying = position.isPlaying;

            if (position.hasBpm && std::isfinite(position.bpm) && position.bpm > 0.0f)
                hostBpm = position.bpm;

            if (position.hasPpq && std::isfinite(position.ppq))
            {
                hostPpqPosition = position.ppq;
                hasHostPpqPosition = true;

                if (transportPlaying && hasExpectedHostPpqPosition)
                {
                    const double oneSampleInQuarterNotes =
                        hostBpm / (60.0f * sampleRate);
                    const double ppqTolerance =
                        std::max(1.0e-6f, oneSampleInQuarterNotes * 2.0f);
                    shouldAnchorGatePhase = shouldAnchorGatePhase
                        || std::abs(hostPpqPosition - expectedHostPpqPosition)
                            > ppqTolerance;
                }

                expectedHostPpqPosition = hostPpqPosition
                    + static_cast<double>(numSamples)
                        * hostBpm / (60.0f * sampleRate);
                hasExpectedHostPpqPosition = transportPlaying;
            }
            else
            {
                hasExpectedHostPpqPosition = false;
            }

            shouldAnchorGatePhase = shouldAnchorGatePhase
                || (transportPlaying && !wasTransportPlaying);

            if (position.hasTimeInSamples)
            {
                if (transportPlaying && hasExpectedHostSamplePosition)
                {
                    constexpr std::int64_t positionToleranceSamples = 1;
                    shouldAnchorGatePhase = shouldAnchorGatePhase
                        || position.timeInSamples < expectedHostSamplePosition - positionToleranceSamples
                        || position.timeInSamples > expectedHostSamplePosition + positionToleranceSamples;
                }

                expectedHostSamplePosition = position.timeInSamples
                    + static_cast<std::int64_t>(numSamples);
                hasExpectedHostSamplePosition = transportPlaying;
            }
            else
            {
                hasExpectedHostSamplePosition = false;
            }

            wasTransportPlaying = transportPlaying;
        }
        else
        {
            hasExpectedHostSamplePosition = false;
            hasExpectedHostPpqPosition = false;
            wasTransportPlaying = false;
        }

        const bool isBypassed = targetChop < 0.001f && !smoothedChop.isSmoothing();
        if (isBypassed)
        {
            gateWasBypassed = true;
            return;
        }

        if (shouldAnchorGatePhase || (gateWasBypassed && transportPlaying))
        {
            if (hasHostPpqPosition)
            {
                const double cyclesPerBeat = 1.0f + 7.0f * static_cast<double>(targetChop);
                const double cyclePosition = hostPpqPosition * cyclesPerBeat;
                gatePhase = cyclePosition - std::floor(cyclePosition);
            }
            else
            {
                gatePhase = 0.0f;
            }
        }
        gateWasBypassed = false;

        // Much faster smoothing for hard gate cuts
        float smoothCoeff = 0.08f * (44100.0f / static_cast<float>(sampleRate));
        const double beatsPerSecond = hostBpm / 60.0f;

        for (int i = 0; i < numSamples; ++i)
        {
            float chop = smoothedChop.getNextValue();

            // Chop controls 1-8 cycles per beat and duty cycle (75% to 25%).
            // At 120 BPM this retains the original 2-16 Hz response.
            double gateRate = beatsPerSecond * (1.0f + 7.0f * static_cast<double>(chop));
            float dutyCycle = 0.75f - chop * 0.5f;

            // Compute gate state - hard on/off
            float targetGain = (gatePhase < dutyCycle) ? 1.0f : 0.0f;

            // Fast attack, fast release for hard gate character
            smoothedGain += smoothCoeff * (targetGain - smoothedGain);

            // Clamp to avoid tiny residual values
            if (smoothedGain < 0.001f) smoothedGain = 0.0f;
            if (smoothedGain > 0.999f) smoothedGain = 1.0f;

            // Full gate effect - no dry blend, complete silence when gated
            float gain = smoothedGain;
            left[i] *= gain;
            right[i] *= gain;

            // Advance phase
            gatePhase += gateRate / sampleRate;
            if (gatePhase >= 1.0f) gatePhase -= 1.0f;
        }
    }

private:
    double sampleRate = 44100.0f;
    double gatePhase = 0.0f;
    float smoothedGain = 1.0f;
    juce::SmoothedValue<float> smoothedChop;
    std::int64_t expectedHostSamplePosition = 0;
    double expectedHostPpqPosition = 0.0f;
    bool hasExpectedHostSamplePosition = false;
    bool hasExpectedHostPpqPosition = false;
    bool wasTransportPlaying = false;
    bool gateWasBypassed = true;
};
