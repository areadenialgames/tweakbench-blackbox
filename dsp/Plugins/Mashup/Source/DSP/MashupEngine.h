// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include "DSP/TBHostSync.h"
#include "DSP/TBStepFeel.h"

class MashupEngine
{
public:
    void prepare(double newSampleRate)
    {
        sampleRate = newSampleRate;

        // Resize delay buffers
        auto delayBufSize = static_cast<size_t>(2.0f * sampleRate) + 1; // 10 seconds max
        delayBuffer[0].resize(delayBufSize, 0.0f);
        delayBuffer[1].resize(delayBufSize, 0.0f);
        writePos = 0;

        // Reset sequencer
        currentStep = 0;
        stepAccumulator = 0.0f;
        direction = true;
        gridStep = 0;
    }

    void releaseResources()
    {
        delayBuffer[0].clear();
        delayBuffer[1].clear();
    }

    void clearDelay()
    {
        for (auto& b : delayBuffer)
            std::fill(b.begin(), b.end(), 0.0f);
    }

    static float getMaxDelayTimeForType(int delayType)
    {
        switch (delayType)
        {
            case 0: case 1: return 0.1f;
            case 2: case 3: return 1.0f;
            case 4: case 5: return 2.0f;
            default: return 0.1f;
        }
    }

    bool isPrepared() const { return !delayBuffer[0].empty(); }

    /** Scales the input written into the delay line (the dry output is not
        touched) for every frame until clearInputSend(). */
    void setInputSend(float gain) noexcept
    {
        inputSend = gain;
        inputSendActive = true;
    }

    /** Back to the plain path: the input goes into the delay line as it is. */
    void clearInputSend() noexcept
    {
        inputSend = 1.0f;
        inputSendActive = false;
    }

    /** Samples already elapsed inside the current step (see advance()). */
    double getStepAccumulator() const noexcept { return stepAccumulator; }

    template <typename MixFn>
    void processFrame(float* const* channels, int numChannels, int sample, int delayType,
                      bool gateEnabled, float modTime, float feedback, MixFn&& nextMix)
    {
        const float maxDelayTime = getMaxDelayTimeForType(delayType);
        const bool smoothMode = (delayType % 2) == 1; // Odd types are smooth
        const int bufSize = static_cast<int>(delayBuffer[0].size());

        // Calculate target delay time and feedback
        targetDelayTime = modTime * maxDelayTime;
        targetFeedback = gateEnabled ? feedback : 0.0f;

        // Smooth parameter changes
        currentDelayTime += (targetDelayTime - currentDelayTime) * 0.001f;
        currentFeedback += (targetFeedback - currentFeedback) * 0.001f;

        float delaySamples = currentDelayTime * static_cast<float>(sampleRate);
        delaySamples = std::clamp(delaySamples, 1.0f, static_cast<float>(bufSize - 1));

        for (int channel = 0; channel < numChannels; ++channel)
        {
            float* channelData = channels[channel];
            float input = channelData[sample];

            // Read delayed sample
            float delayed = readDelayedSample(channel, delaySamples, smoothMode);

            // Write to delay buffer with soft-clipped feedback to prevent runaway.
            // `sent` is the input itself unless a step lock scales the send.
            float sent = input;
            if (inputSendActive)
                sent = input * inputSend;
            float feedbackSignal = std::tanh(sent + delayed * currentFeedback);
            delayBuffer[static_cast<size_t>(channel)][static_cast<size_t>(writePos)] = feedbackSignal;

            // Output with proper dry/wet mix
            const float mix = nextMix();
            channelData[sample] = input * (1.0f - mix) + delayed * mix;
        }

        // Advance write position
        writePos = (writePos + 1) % bufSize;
    }

    int getCurrentStep() const noexcept { return currentStep; }
    void setCurrentStep(int step) noexcept { currentStep = step; }   // the web demo's editor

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

    float readDelayedSample(int channel, float delaySamples, bool smooth)
    {
        int bufSize = static_cast<int>(delayBuffer[static_cast<size_t>(channel)].size());

        if (smooth)
        {
            // Linear interpolation for smooth mode
            int pos0 = static_cast<int>(delaySamples);
            int pos1 = pos0 + 1;
            float frac = delaySamples - static_cast<float>(pos0);

            int readPos0 = (writePos - pos0 + bufSize) % bufSize;
            int readPos1 = (writePos - pos1 + bufSize) % bufSize;

            return delayBuffer[static_cast<size_t>(channel)][static_cast<size_t>(readPos0)] * (1.0f - frac) +
                   delayBuffer[static_cast<size_t>(channel)][static_cast<size_t>(readPos1)] * frac;
        }
        else
        {
            // Rough mode - nearest sample
            int pos = static_cast<int>(delaySamples + 0.5f);
            int readPos = (writePos - pos + bufSize) % bufSize;
            return delayBuffer[static_cast<size_t>(channel)][static_cast<size_t>(readPos)];
        }
    }

    int currentStep = 0;
    bool direction = true; // true = forward, false = backward (for bouncing)
    double stepAccumulator = 0.0f;
    long long gridStep = 0;   // grid steps since the bar origin / Play (swing pairs, chance)
    double sampleRate = 44100.0f;

    std::array<std::vector<float>, 2> delayBuffer;
    int writePos = 0;
    float currentDelayTime = 0.0f;
    float currentFeedback = 0.5f;
    float targetDelayTime = 0.0f;
    float targetFeedback = 0.5f;

    // Step locks (setInputSend); off unless a caller asks.
    float inputSend = 1.0f;
    bool inputSendActive = false;
};
