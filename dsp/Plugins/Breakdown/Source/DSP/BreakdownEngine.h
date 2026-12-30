// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include "DSP/Effects/TBMultiModeFilter.h"
#include "DSP/Effects/TBFilterRetune.h"
#include "DSP/TBHostSync.h"
#include "DSP/TBStepFeel.h"

class BreakdownEngine
{
public:
    void prepare(double newSampleRate)
    {
        sampleRate = newSampleRate;
        for (auto& filter : filters)
        {
            filter.setSampleRate(sampleRate);
            filter.reset();
        }
        currentStep = 0;
        stepAccumulator = 0.0f;
        direction = true;
        gridStep = 0;
        typeFadePosition = 0;
        typeFadeLength = 0;
    }

    void setLegacyTuning(bool legacy)
    {
        if (legacy == appliedLegacyTuning)
            return;

        appliedLegacyTuning = legacy;
        const auto tuning = legacy ? Tweakbench::TBMultiModeFilter::Tuning::Legacy
                                   : Tweakbench::TBMultiModeFilter::Tuning::Accurate;
        for (auto& filter : filters)
            filter.setTuning(tuning);
        for (auto& tap : fadeTaps)
            for (auto& filter : tap)
                filter.setTuning(tuning);
        // The sample loop re-maps the smoothed cutoff / resonance every sample,
        // so the new coefficients land before the next sample is processed.
    }

    void setFilterType(int filterType)
    {
        for (auto& filter : filters)
            filter.setType(filterType);
    }

    void fadeToFilterType(int filterType, int fadeSamples)
    {
        const int type = std::max(0, std::min(numFadeTypes - 1, filterType));
        const int current = static_cast<int>(filters[0].getType());
        if (type == current)
            return;
        if (current >= numFadeTypes || fadeSamples < 1)
        {
            setFilterType(type);
            return;
        }

        if (typeFadePosition >= typeFadeLength)
        {
            for (int tap = 0; tap < numFadeTypes; ++tap)
            {
                const auto index = static_cast<size_t>(tap);
                fadeTaps[index] = filters;
                for (auto& filter : fadeTaps[index])
                    filter.setType(tap);
                fadeFrom[index] = tap == current ? 1.0f : 0.0f;
            }
        }
        else
        {
            fadeFrom = tapWeights(current, typeFadePosition);
        }

        typeFadePosition = 0;
        typeFadeLength = fadeSamples;
        setFilterType(type);
    }

    bool isFadingFilterType() const noexcept { return typeFadePosition < typeFadeLength; }

    void processFrame(float* const* channels, int numChannels, int sample,
                      bool gateEnabled, float cutoffNorm, float resonanceNorm, float mix,
                      float cutoffOffsetOctaves = 0.0f, float cutoffGlide = 0.0f)
    {
        // Calculate target cutoff (20 Hz to 20 kHz, exponential mapping)
        // When gate is off, slam cutoff to minimum (closes filter)
        if (gateEnabled)
        {
            // Exponential mapping: 20 * 2^(10*norm) gives range ~20Hz to ~20kHz
            targetCutoff = 20.0f * std::pow(2.0f, cutoffNorm * 10.0f);
            targetResonance = resonanceNorm * 0.9f; // Cap resonance at 0.9
        }
        else
        {
            targetCutoff = 20.0f; // Close filter when gated
            targetResonance = 0.0f;
        }

        // Smooth parameter changes
        if (cutoffGlide > 0.0f)
            currentCutoff = targetCutoff > currentCutoff
                ? glideInOctaves(currentCutoff, targetCutoff, cutoffGlide)
                : currentCutoff + (targetCutoff - currentCutoff) * std::min(cutoffGlide, 1.0f);
        else
            currentCutoff += (targetCutoff - currentCutoff) * 0.002f;
        currentResonance += (targetResonance - currentResonance) * 0.002f;

        const float cutoff = juce::exactlyEqual(cutoffOffsetOctaves, 0.0f)
            ? currentCutoff
            : std::min(20000.0f, currentCutoff * std::exp2(cutoffOffsetOctaves));

        for (auto& filter : filters)
            filterGain = Tweakbench::FilterRetune::applyMultiMode(filter, cutoff, currentResonance,
                                            sampleRate, appliedLegacyTuning);

        const bool fadingType = typeFadePosition < typeFadeLength;
        std::array<float, numFadeTypes> tapWeight {};
        if (fadingType)
        {
            const int target = static_cast<int>(filters[0].getType());
            if (target >= numFadeTypes)
            {
                typeFadePosition = typeFadeLength;   // switched to a type outside the fade set
            }
            else
            {
                tapWeight = tapWeights(target, typeFadePosition + 1);
                for (auto& tap : fadeTaps)
                    for (auto& filter : tap)
                        Tweakbench::FilterRetune::applyMultiMode(filter, cutoff, currentResonance,
                                                                 sampleRate, appliedLegacyTuning);
            }
        }
        const bool blendTaps = typeFadePosition < typeFadeLength;

        for (int channel = 0; channel < numChannels; ++channel)
        {
            float* channelData = channels[channel];
            float input = channelData[sample];

            float filtered = filters[static_cast<size_t>(channel)].process(input) * filterGain;

            if (blendTaps)
            {
                float blended = 0.0f;
                for (size_t tap = 0; tap < fadeTaps.size(); ++tap)
                    blended += tapWeight[tap] * fadeTaps[tap][static_cast<size_t>(channel)].process(input);
                filtered = blended * filterGain;
            }

            // Apply dry/wet mix
            channelData[sample] = input * (1.0f - mix) + filtered * mix;
        }

        if (blendTaps)
            ++typeFadePosition;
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
    static constexpr int numFadeTypes = 3;   // low / high / band pass

    static int gridParity(long long step) noexcept { return static_cast<int>(step & 1LL); }

    // The cutoff after one sample of a one-pole run on its octave position.
    static float glideInOctaves(float current, float target, float coefficient) noexcept
    {
        const float from = std::log2(std::max(current, 1.0f));
        const float to = std::log2(std::max(target, 1.0f));
        return std::exp2(from + (to - from) * std::min(coefficient, 1.0f));
    }

    // The share of each type's output `position` samples into the fade
    // toward `target`: from fadeFrom, linearly, reaching the target alone one
    // sample after the fade's last.
    std::array<float, numFadeTypes> tapWeights(int target, int position) const noexcept
    {
        const float progress = static_cast<float>(position) / static_cast<float>(typeFadeLength + 1);
        std::array<float, numFadeTypes> weights {};
        for (int tap = 0; tap < numFadeTypes; ++tap)
        {
            const auto index = static_cast<size_t>(tap);
            const float end = tap == target ? 1.0f : 0.0f;
            weights[index] = fadeFrom[index] + (end - fadeFrom[index]) * progress;
        }
        return weights;
    }

    int currentStep = 0;
    bool direction = true; // true = forward, false = backward (for bouncing)
    double stepAccumulator = 0.0f;
    long long gridStep = 0;   // grid steps since the bar origin / Play (swing pairs, chance)
    double sampleRate = 44100.0f;

    std::array<Tweakbench::TBMultiModeFilter, 2> filters;
    float currentCutoff = 1000.0f;
    float currentResonance = 0.0f;
    float targetCutoff = 1000.0f;
    float targetResonance = 0.0f;
    bool appliedLegacyTuning = true;
    float filterGain = 1.0f;

    std::array<std::array<Tweakbench::TBMultiModeFilter, 2>, numFadeTypes> fadeTaps;
    std::array<float, numFadeTypes> fadeFrom {};
    int typeFadePosition = 0;
    int typeFadeLength = 0;
};
