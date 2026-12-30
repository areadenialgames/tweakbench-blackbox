// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include "DSP/Effects/TBGranulator.h"
#include "DSP/TBHostSync.h"
#include "DSP/TBStepFeel.h"

class SideslipEngine
{
public:
    void prepare(double newSampleRate)
    {
        sampleRate = newSampleRate;

        // Initialize granulators
        for (auto& gran : granulators)
        {
            gran.setSampleRate(sampleRate);
            gran.setMix(1.0f); // Full wet for granulator, we handle gate muting
            gran.setEnabled(true);
        }

        // Reset sequencer
        currentStep = 0;
        stepAccumulator = 0.0f;
        direction = true;
        gridStep = 0;

        // The grain clock (see setEnvelopeTypeAtNextGrain). Setting the
        // interval the granulator already defaults to changes nothing; it
        // makes this engine, not that default, what the clock follows.
        for (auto& gran : granulators)
            gran.setGrainRate(grainIntervalMs);
        grainIntervalSamples = static_cast<int>(sampleRate * static_cast<double>(grainIntervalMs) / 1000.0f);
        grainClock.fill(0);
        grainClockRuns = static_cast<std::size_t>(sampleRate * 2.0f) > 0;   // the granulators have a buffer
    }

    void setEnvelopeType(int envelopeType)
    {
        for (auto& gran : granulators)
            gran.setEnvelopeType(envelopeType);
        pendingEnvelopeType = clampedEnvelopeType(envelopeType);
        appliedEnvelopeType.fill(pendingEnvelopeType);
    }

    void setEnvelopeTypeAtNextGrain(int envelopeType) noexcept
    {
        pendingEnvelopeType = clampedEnvelopeType(envelopeType);
    }

    /** True once the first `numChannels` channels play the last requested envelope. */
    bool envelopeTypeSettled(int numChannels) const noexcept
    {
        for (int channel = 0; channel < numChannels && channel < 2; ++channel)
            if (appliedEnvelopeType[static_cast<std::size_t>(channel)] != pendingEnvelopeType)
                return false;
        return true;
    }

    void processFrame(float* const* channels, int numChannels, int sample,
                      bool gateEnabled, float pitchNorm, float grainSizeNorm, float mix,
                      float pitchOffsetSemitones = 0.0f)
    {
        // Map pitch: 0-1 -> -24 to +24 semitones
        targetPitch = (pitchNorm - 0.5f) * 48.0f;

        // Map grain size: 0-1 -> 5ms to 200ms
        targetGrainSize = 5.0f + grainSizeNorm * 195.0f;

        // When gate is off, mute by setting pitch to extreme (or just pass dry)
        if (!gateEnabled)
        {
            targetPitch = 0.0f;
        }

        // Smooth parameter changes
        currentPitch += (targetPitch - currentPitch) * 0.01f;
        currentGrainSize += (targetGrainSize - currentGrainSize) * 0.01f;

        // Update granulators
        for (auto& gran : granulators)
        {
            gran.setPitch(juce::exactlyEqual(pitchOffsetSemitones, 0.0f) ? currentPitch : currentPitch + pitchOffsetSemitones);
            gran.setGrainSize(currentGrainSize);
            gran.setEnabled(gateEnabled);
        }

        for (int channel = 0; channel < numChannels; ++channel)
        {
            float* channelData = channels[channel];
            float input = channelData[sample];

            // The grain clock: the granulator starts a grain on the call in
            // which its own counter of enabled samples reaches the grain
            // interval, and this counter reaches it on the same call. A
            // waiting envelope change goes in right before that call. It
            // never touches the audio unless setEnvelopeTypeAtNextGrain asked
            // for a change.
            if (gateEnabled && grainClockRuns)
            {
                const auto index = static_cast<std::size_t>(channel);
                if (++grainClock[index] >= grainIntervalSamples)
                {
                    grainClock[index] = 0;
                    if (appliedEnvelopeType[index] != pendingEnvelopeType)
                    {
                        granulators[index].setEnvelopeType(pendingEnvelopeType);
                        appliedEnvelopeType[index] = pendingEnvelopeType;
                    }
                }
            }

            // Process through granulator
            float wet = granulators[static_cast<size_t>(channel)].process(input);

            // Mix dry/wet
            channelData[sample] = input * (1.0f - mix) + wet * mix;
        }
    }

    int getCurrentStep() const noexcept { return currentStep; }
    void setCurrentStep(int step) noexcept { currentStep = step; }   // the web demo's editor

    /** Samples played of the current step so far (0 on its first sample). */
    double getStepPosition() const noexcept { return stepAccumulator; }

    /**
     * The step clock with swing (the sequencer family's shared clock: the
     * same code in BreakdownEngine, MashupEngine and SideslipEngine).
     *
     * Swing pairs follow the musical grid, not the start..end window: the
     * clock counts grid steps (gridStep) from the host's bar origin (ppq 0)
     * when anchored, or from Play when free-running, and an even grid step is
     * the on-beat half of a pair. So a window or bounce that starts on an odd
     * step still swings on the beat. Each step lasts
     * StepFeel::stepLength(gridStep, samplesPerStep, swing) samples, which is
     * exactly samplesPerStep at 50 %.
     */

    /** The grid step the clock is on (floor of the swung host position, or
        steps since Play). The sequencer family's Chance rolls on it. */
    long long getGridStep() const noexcept { return gridStep; }

    /** How long the current step lasts, in samples, at this swing. */
    double getStepLength(double samplesPerStep,
                         float swingPercent = Tweakbench::StepFeel::kStraightSwing) const noexcept
    {
        return Tweakbench::StepFeel::stepLength(gridParity(gridStep), samplesPerStep, swingPercent);
    }

    double getStepPhase(double samplesPerStep,
                        float swingPercent = Tweakbench::StepFeel::kStraightSwing) const noexcept
    {
        const double length = getStepLength(samplesPerStep, swingPercent);
        if (!(length > 0.0f))
            return 0.0f;
        return std::max(0.0f, std::min(1.0f, stepAccumulator / length));
    }

    /** Host transport started: back to the start step, moving forward. */
    void restartAt(int startStep) noexcept
    {
        currentStep = startStep;
        stepAccumulator = 0.0f;
        direction = true;
        gridStep = 0;
    }

    /** Re-anchor to a host position once per block (stepsElapsed = ppq * speed).
        With swing the anchor is the swung position: its integer part is the
        grid step, its fraction the share of that (swung) step played. */
    void anchorTo(double stepsElapsed, int startStep, int endStep, bool bounce, double samplesPerStep,
                  float swingPercent = Tweakbench::StepFeel::kStraightSwing)
    {
        const double position = Tweakbench::StepFeel::swungPosition(stepsElapsed, swingPercent);
        auto anchor = Tweakbench::anchorStepToPosition(
            position, startStep, endStep, bounce, samplesPerStep);

        // stepDriftFromAnchor reads an accumulator as a share of
        // samplesPerStep; with swing both sides are handed over as the share
        // of their own step's length (straight: the raw values, untouched).
        const bool straight = Tweakbench::StepFeel::isStraight(swingPercent);
        const bool finite = std::isfinite(position) && std::abs(position) < 1.0e15f;
        const double whole = finite ? std::floor(position) : 0.0f;
        double clockAccumulator = stepAccumulator;
        double clockPhase = 0.0f;
        if (samplesPerStep > 0.0f)
        {
            const double length = getStepLength(samplesPerStep, swingPercent);
            clockPhase = length > 0.0f ? std::max(0.0f, std::min(1.0f, stepAccumulator / length)) : 0.0f;
            if (!straight)
                clockAccumulator = clockPhase * samplesPerStep;
        }

        if (Tweakbench::stepDriftFromAnchor(anchor, currentStep, clockAccumulator, direction,
                                            startStep, endStep, bounce, samplesPerStep) > 0.25f)
        {
            currentStep = anchor.step;
            stepAccumulator = anchor.accumulator;
            direction = anchor.movingForward;
            if (finite)
            {
                gridStep = static_cast<long long>(whole);
                if (!straight)
                    stepAccumulator = (position - whole)
                        * Tweakbench::StepFeel::stepLength(gridParity(gridStep), samplesPerStep, swingPercent);
            }
            return;
        }

        // Close enough to keep running: the grid count still follows the
        // host (a loop that jumps back a whole pattern period moves no step,
        // but its passes are new ones).
        if (finite)
            gridStep = static_cast<long long>(std::llround(position - clockPhase));
    }

    /** One sample of the step clock (only while the transport plays). Returns
        true when it moved to a new step. */
    bool advance(int startStep, int endStep, int seqMode, double samplesPerStep,
                 float swingPercent = Tweakbench::StepFeel::kStraightSwing) noexcept
    {
        stepAccumulator += 1.0f;
        const double length = Tweakbench::StepFeel::stepLength(gridParity(gridStep), samplesPerStep, swingPercent);
        if (stepAccumulator < length)
            return false;
        stepAccumulator -= length;
        ++gridStep;

        if (seqMode == 0) // Looping
        {
            currentStep++;
            if (currentStep > endStep)
                currentStep = startStep;
        }
        else // Bouncing
        {
            if (direction)
            {
                currentStep++;
                if (currentStep > endStep)
                {
                    currentStep = endStep - 1;
                    direction = false;
                }
            }
            else
            {
                currentStep--;
                if (currentStep < startStep)
                {
                    currentStep = startStep + 1;
                    direction = true;
                }
            }
        }

        // Clamp to valid range
        currentStep = std::clamp(currentStep, startStep, endStep);
        return true;
    }

private:
    static int gridParity(long long step) noexcept { return static_cast<int>(step & 1LL); }

    int currentStep = 0;
    bool direction = true;
    double stepAccumulator = 0.0f;
    long long gridStep = 0;   // grid steps since the bar origin / Play (swing pairs, chance)
    double sampleRate = 44100.0f;

    std::array<Tweakbench::TBGranulator, 2> granulators;
    float currentPitch = 0.0f;
    float currentGrainSize = 50.0f;
    float targetPitch = 0.0f;
    float targetGrainSize = 50.0f;

    // The grain clock and the envelope each channel's granulator holds
    // (setEnvelopeTypeAtNextGrain). 50 ms and Sine are TBGranulator's own
    // defaults.
    static constexpr float grainIntervalMs = 50.0f;
    static int clampedEnvelopeType(int envelopeType) noexcept { return std::clamp(envelopeType, 0, 6); }
    int grainIntervalSamples = 2205;
    bool grainClockRuns = false;
    std::array<int, 2> grainClock {};
    int pendingEnvelopeType = 1;
    std::array<int, 2> appliedEnvelopeType { 1, 1 };
};
