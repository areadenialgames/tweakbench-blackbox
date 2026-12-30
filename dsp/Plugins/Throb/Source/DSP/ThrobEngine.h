// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>

#include "DSP/TBSmoothedParam.h"

#include "ThrobClock.h"
#include "ThrobCurve.h"
#include "ThrobFilter.h"
#include "ThrobParamCore.h"
#include "ThrobTransientDetector.h"

#include <array>
#include <cmath>
#include <cstdint>

class ThrobEngine
{
public:
    enum class TriggerMode : int { sync = 0, midi, audio };
    enum class TriggerSource : int { input = 0, sidechain };

    struct Params
    {
        int rateIndex = Throb::Params::kDefaultRateIndex;
        float phase = 0.0f;               // 0..1 of the cycle
        float swing = 0.0f;               // 0..1 = 50..75 % long-short split
        float smoothMs = 4.0f;
        int triggerMode = 0;              // TriggerMode
        int triggerSource = 0;            // TriggerSource
        float triggerSensitivity = 0.5f;
        float volDepth = 1.0f;            // -1..1
        float volXoverHz = 20000.0f;
        bool filterLinked = true;
        float filtDepth = 0.0f;           // -1..1
        float filtCutoffHz = 12000.0f;
        float filtResonance = 0.2f;
        int filtType = 0;                 // ThrobFilter::Type
        bool panLinked = true;
        float panDepth = 0.0f;            // -1..1
        float mix = 1.0f;
        float outputDb = 0.0f;
        /** Volume, filter and pan tables (Throb::Target order). The filter and
            pan tables are only read while that target is unlinked. */
        std::array<const Throb::CurveTable*, 3> curves {};
    };

    struct Transport
    {
        bool isPlaying = false;
        bool hasBpm = false;
        double bpm = 120.0f;
        bool hasPpq = false;
        double ppq = 0.0f;
    };

    static constexpr int maxTriggersPerBlock = 64;

    void prepare(double newSampleRate, int samplesPerBlock, float filtDepthNow,
                 double rampSeconds = Tweakbench::TBSmoothedParam::kDefaultRampSeconds)
    {
        currentSampleRate = newSampleRate > 0.0f ? newSampleRate : 44100.0f;
        rampLength = rampSeconds;

        juce::dsp::ProcessSpec spec;
        spec.sampleRate = currentSampleRate;
        spec.maximumBlockSize = static_cast<juce::uint32>(juce::jmax(1, samplesPerBlock));
        spec.numChannels = 2;
        crossover.prepare(spec);
        crossover.setType(juce::dsp::LinkwitzRileyFilterType::lowpass);

        restart(filtDepthNow);
    }

    void restart(float filtDepthNow) noexcept
    {
        clock.reset();
        detector.prepare(currentSampleRate);
        filter.prepare(currentSampleRate);

        crossover.reset();
        appliedXoverHz = -1.0f;
        splitEngaged = false;

        curveLevelPrimed = false;
        filterBlend = std::abs(filtDepthNow) > 1.0e-4f ? 1.0f : 0.0f;
        filterBlendStep = static_cast<float>(1.0f / (0.02f * currentSampleRate));   // 20 ms

        volDepthSmoothed.reset(currentSampleRate, rampLength);
        filtDepthSmoothed.reset(currentSampleRate, rampLength);
        panDepthSmoothed.reset(currentSampleRate, rampLength);
        cutoffSmoothed.reset(currentSampleRate, rampLength);
        resoSmoothed.reset(currentSampleRate, rampLength);
        mixSmoothed.reset(currentSampleRate, rampLength);
        outputGainSmoothed.reset(currentSampleRate, rampLength);
        xoverLog2Smoothed.reset(currentSampleRate, rampLength);
        snapRequested = false;   // reset() already armed them
    }

    /** A whole patch just landed (state restore, program change, preset,
        roll): the next block's ramps jump to it rather than gliding. */
    void requestSnap() noexcept { snapRequested = true; }

    /**
     * One block. `channels` (1 or 2) are processed in place; `sidechain` may
     * be null / 0 channels. `midiTriggerOffsets` are the block's note-on
     * sample offsets in order (at most maxTriggersPerBlock are used).
     * Returns the number of MIDI/audio triggers fired in the block.
     */
    std::uint32_t process(float* const* channels, int numChannels, int numSamples,
                          const float* const* sidechain, int sidechainChannels,
                          const Params& params, const Transport& transport,
                          const int* midiTriggerOffsets = nullptr, int numMidiOffsets = 0) noexcept
    {
        numChannels = juce::jmin(2, numChannels);
        sidechainChannels = sidechain != nullptr ? juce::jmin(2, sidechainChannels) : 0;
        if (numSamples <= 0 || numChannels <= 0)
            return 0U;

        // ---- Host timeline -----------------------------------------------------
        const bool hostPlaying = transport.isPlaying;
        bool hasHostPpq = false;
        double hostPpq = 0.0f;
        if (transport.hasBpm && transport.bpm > 0.0f && std::isfinite(transport.bpm))
            lastKnownBpm = transport.bpm;
        if (transport.hasPpq && std::isfinite(transport.ppq))
        {
            hasHostPpq = true;
            hostPpq = transport.ppq;
        }

        // ---- Parameters (raw values are denormalised) --------------------------
        const int rateIndex = params.rateIndex;
        const double cycleQuarterNotes = Throb::Params::rateQuarterNotes(rateIndex);
        const double cycleSeconds = cycleQuarterNotes * 60.0f / lastKnownBpm;
        const double cyclesPerSample = 1.0f / juce::jmax(1.0f, cycleSeconds * currentSampleRate);
        const double swingRatio = 0.5f + 0.25f * static_cast<double>(params.swing);
        const double phaseOffset = static_cast<double>(params.phase);

        const float smoothMs = juce::jmax(0.05f, params.smoothMs);
        const float smoothCoefficient = static_cast<float>(
            1.0f - std::exp(-1.0f / (static_cast<double>(smoothMs) * 0.001f * currentSampleRate)));

        const int triggerMode = juce::jlimit(0, 2, params.triggerMode);
        const bool syncMode = triggerMode == static_cast<int>(TriggerMode::sync);
        const bool midiMode = triggerMode == static_cast<int>(TriggerMode::midi);
        const bool audioMode = triggerMode == static_cast<int>(TriggerMode::audio);
        const bool useSidechain = sidechainChannels > 0
            && params.triggerSource == static_cast<int>(TriggerSource::sidechain);

        if (triggerMode != lastTriggerMode)
        {
            lastTriggerMode = triggerMode;
            clock.reset();
            detector.reset();
        }

        detector.setSensitivity(params.triggerSensitivity);
        detector.setHoldOffSeconds(juce::jlimit(0.03f, 0.12f, cycleSeconds * 0.5f));

        // A linked target reads the volume curve.
        const bool filterLinked = params.filterLinked;
        const bool panLinked = params.panLinked;
        const auto& volumeTable = *params.curves[static_cast<size_t>(Throb::Target::volume)];
        const auto& filterTable = *params.curves[static_cast<size_t>(filterLinked ? Throb::Target::volume
                                                                                  : Throb::Target::filter)];
        const auto& panTable = *params.curves[static_cast<size_t>(panLinked ? Throb::Target::volume
                                                                            : Throb::Target::pan)];

        // A whole patch just landed: every ramp jumps to it rather than gliding.
        if (snapRequested)
        {
            snapRequested = false;
            volDepthSmoothed.arm();
            filtDepthSmoothed.arm();
            panDepthSmoothed.arm();
            cutoffSmoothed.arm();
            resoSmoothed.arm();
            mixSmoothed.arm();
            outputGainSmoothed.arm();
            xoverLog2Smoothed.arm();
        }

        volDepthSmoothed.set(params.volDepth);
        const float filtDepthTarget = params.filtDepth;
        filtDepthSmoothed.set(filtDepthTarget);
        panDepthSmoothed.set(params.panDepth);
        cutoffSmoothed.set(params.filtCutoffHz);
        resoSmoothed.set(params.filtResonance);
        mixSmoothed.set(params.mix);
        outputGainSmoothed.set(juce::Decibels::decibelsToGain(params.outputDb));

        filter.setType(static_cast<Throb::ThrobFilter::Type>(juce::jlimit(0, 2, params.filtType)));
        const float filterBlendTarget = std::abs(filtDepthTarget) > 1.0e-4f ? 1.0f : 0.0f;

        // XOVER: at FULL the split is bypassed outright, so a default Throb with
        // its depths at zero is bit-transparent rather than an all-pass. While
        // the split is engaged the crossover frequency ramps (in log2 Hz) instead
        // of jumping once per block; it snaps whenever the split re-engages.
        const float xoverHz = params.volXoverHz;
        const bool splitBands = xoverHz < Throb::Params::kXoverFullHz;
        bool rampXover = false;
        if (splitBands)
        {
            const float clamped = juce::jlimit(40.0f, static_cast<float>(currentSampleRate * 0.45f), xoverHz);
            if (!splitEngaged)
            {
                crossover.reset();
                xoverLog2Smoothed.arm();
                appliedXoverHz = -1.0f;
                splitEngaged = true;
            }
            xoverLog2Smoothed.set(std::log2(clamped));
            rampXover = xoverLog2Smoothed.isSmoothing();
            if (!rampXover)
            {
                const float settledHz = std::exp2(xoverLog2Smoothed.current());
                if (!juce::approximatelyEqual(settledHz, appliedXoverHz))
                {
                    crossover.setCutoffFrequency(settledHz);
                    appliedXoverHz = settledHz;
                }
            }
        }
        else
        {
            splitEngaged = false;   // snap and reset the split the next time it engages
        }

        // ---- MIDI triggers -----------------------------------------------------
        int numMidiTriggers = 0;
        if (midiMode && midiTriggerOffsets != nullptr)
        {
            for (int i = 0; i < numMidiOffsets; ++i)
            {
                if (numMidiTriggers >= maxTriggersPerBlock)
                    break;
                midiTriggerOffsets_[static_cast<size_t>(numMidiTriggers++)] =
                    juce::jlimit(0, numSamples - 1, midiTriggerOffsets[i]);
            }
        }
        int nextMidiTrigger = 0;

        // While the host plays, the synced position comes from the timeline every
        // block; it only free-runs between those anchors and while stopped.
        if (syncMode && hostPlaying && hasHostPpq)
            clock.anchorToHost(hostPpq, cycleQuarterNotes);

        const float volumeRest = Throb::restLevel(volumeTable);
        const float filterRest = Throb::restLevel(filterTable);
        const float panRest = Throb::restLevel(panTable);
        float* const channelData[2] = { channels[0], numChannels > 1 ? channels[1] : nullptr };
        const float* const sidechainData[2] = {
            sidechainChannels > 0 ? sidechain[0] : nullptr,
            sidechainChannels > 1 ? sidechain[1] : nullptr };

        double lastPhase = 0.0f;
        bool lastPhaseResting = false;
        std::uint32_t newTriggers = 0U;

        for (int n = 0; n < numSamples; ++n)
        {
            // ---- Triggers ------------------------------------------------------
            while (nextMidiTrigger < numMidiTriggers
                   && midiTriggerOffsets_[static_cast<size_t>(nextMidiTrigger)] <= n)
            {
                clock.trigger();
                ++newTriggers;
                ++nextMidiTrigger;
            }

            if (audioMode)
            {
                float detectorInput = 0.0f;
                if (useSidechain)
                {
                    detectorInput = sidechainData[0][n];
                    if (sidechainData[1] != nullptr)
                        detectorInput = 0.5f * (detectorInput + sidechainData[1][n]);
                }
                else
                {
                    detectorInput = channelData[0][n];
                    if (channelData[1] != nullptr)
                        detectorInput = 0.5f * (detectorInput + channelData[1][n]);
                }

                if (detector.process(detectorInput))
                {
                    clock.trigger();
                    ++newTriggers;
                }
            }

            // ---- Curves --------------------------------------------------------
            // One playhead for all three; a linked target reuses the volume read.
            float volumeTarget = volumeRest, filterTarget = filterRest, panTarget = panRest;
            if (syncMode)
            {
                lastPhase = clock.nextSyncedPhase(cyclesPerSample, swingRatio, phaseOffset);
                lastPhaseResting = false;
                volumeTarget = Throb::evaluateCurve(volumeTable, lastPhase, true);
                filterTarget = filterLinked ? volumeTarget : Throb::evaluateCurve(filterTable, lastPhase, true);
                panTarget = panLinked ? volumeTarget : Throb::evaluateCurve(panTable, lastPhase, true);
            }
            else
            {
                lastPhase = clock.nextOneShotPhase(cyclesPerSample);
                lastPhaseResting = lastPhase >= 1.0f;
                if (!lastPhaseResting)
                {
                    volumeTarget = Throb::evaluateCurve(volumeTable, lastPhase, false);
                    filterTarget = filterLinked ? volumeTarget : Throb::evaluateCurve(filterTable, lastPhase, false);
                    panTarget = panLinked ? volumeTarget : Throb::evaluateCurve(panTable, lastPhase, false);
                }
            }

            // SMOOTH, applied to each target's level separately.
            auto& levels = curveLevels;
            if (!curveLevelPrimed)
            {
                levels = { volumeTarget, filterTarget, panTarget };
                curveLevelPrimed = true;
            }
            else
            {
                levels[0] += (volumeTarget - levels[0]) * smoothCoefficient;
                levels[1] += (filterTarget - levels[1]) * smoothCoefficient;
                levels[2] += (panTarget - levels[2]) * smoothCoefficient;
            }
            const float level = levels[0];
            const float filterLevel = levels[1];
            const float panLevel = levels[2];

            // ---- Per-sample control values -------------------------------------
            const float volDepth = volDepthSmoothed.next();
            const float filtDepth = filtDepthSmoothed.next();
            const float panDepth = panDepthSmoothed.next();
            const float baseCutoff = cutoffSmoothed.next();
            const float resonance = resoSmoothed.next();
            const float mix = mixSmoothed.next();
            const float outputGain = outputGainSmoothed.next();

            // Positive depth ducks where the curve is low; negative depth inverts
            // the curve (ducks where it is high). Gain never exceeds unity.
            const float volumeGain = volDepth >= 0.0f ? 1.0f - volDepth * (1.0f - level)
                                                      : 1.0f + volDepth * level;

            if (filterBlend < filterBlendTarget)
            {
                if (filterBlend <= 0.0f)
                    filter.reset();
                filterBlend = juce::jmin(1.0f, filterBlend + filterBlendStep);
            }
            else if (filterBlend > filterBlendTarget)
            {
                filterBlend = juce::jmax(0.0f, filterBlend - filterBlendStep);
            }
            const bool filterRunning = filterBlend > 0.0f;
            if (filterRunning)
            {
                // Positive depth closes the filter as the curve dips; negative
                // depth opens it.
                const float octaves = -filtDepth * Throb::Params::kFilterDepthOctaves * (1.0f - filterLevel);
                filter.setParameters(baseCutoff * std::exp2(octaves), resonance);
            }

            float panLeft = 1.0f, panRight = 1.0f;
            if (numChannels > 1)
                balanceGains(panDepth * (2.0f * panLevel - 1.0f), panLeft, panRight);

            // XOVER ramp: advanced once per sample, before the channel loop.
            if (rampXover)
            {
                const float xoverNow = std::exp2(xoverLog2Smoothed.next());
                crossover.setCutoffFrequency(xoverNow);
                appliedXoverHz = xoverNow;
                rampXover = xoverLog2Smoothed.isSmoothing();
            }

            // ---- Audio ---------------------------------------------------------
            for (int channel = 0; channel < numChannels; ++channel)
            {
                const float input = channelData[channel][n];

                float dry = input;
                float wet = input * volumeGain;
                if (splitBands)
                {
                    float low = 0.0f, high = 0.0f;
                    crossover.processSample(channel, input, low, high);
                    // low + high is an all-passed input; the dry path takes the
                    // same phase so MIX stays comb-free.
                    dry = low + high;
                    wet = low * volumeGain + high;
                }

                if (filterRunning)
                    wet += (filter.process(channel, wet) - wet) * filterBlend;

                wet *= channel == 0 ? panLeft : panRight;

                channelData[channel][n] = (dry + (wet - dry) * mix) * outputGain;
            }
        }

        if (splitBands)
            crossover.snapToZero();

        displayPhaseValue = lastPhaseResting ? -1.0f : static_cast<float>(lastPhase);
        return newTriggers;
    }

    // ---- Feedback (read after process) ------------------------------------
    /** Curve phase 0..1 at the end of the last block, or -1 while a triggered
        curve is resting. */
    float displayPhase() const noexcept { return displayPhaseValue; }
    /** The smoothed curve level applied to a target (Throb::Target), 0..1. */
    float level(int target) const noexcept { return curveLevels[static_cast<size_t>(target)]; }

    /** Unity-at-centre balance law: panning one way only ever attenuates the
        opposite channel, so a centred curve is bit-transparent. */
    static void balanceGains(float pan, float& left, float& right) noexcept
    {
        constexpr float halfPi = 1.5707963267948966f;
        pan = juce::jlimit(-1.0f, 1.0f, pan);
        left = pan > 0.0f ? std::cos(pan * halfPi) : 1.0f;
        right = pan < 0.0f ? std::cos(-pan * halfPi) : 1.0f;
    }

private:
    double currentSampleRate = 44100.0f;
    double rampLength = Tweakbench::TBSmoothedParam::kDefaultRampSeconds;
    double lastKnownBpm = 120.0f;
    Throb::ThrobClock clock;
    Throb::ThrobTransientDetector detector;
    Throb::ThrobFilter filter;
    juce::dsp::LinkwitzRileyFilter<float> crossover;
    float appliedXoverHz = -1.0f;
    bool splitEngaged = false;

    // Smoothed level per target. A linked target tracks the volume curve with
    // the same coefficient from the same start, so it is sample-identical to
    // the volume level; switching the link glides at the SMOOTH rate.
    std::array<float, 3> curveLevels { 1.0f, 1.0f, 1.0f };
    bool curveLevelPrimed = false;
    int lastTriggerMode = 0;

    float filterBlend = 0.0f;         // 0 = bypassed, 1 = fully in circuit
    float filterBlendStep = 0.001f;

    Tweakbench::TBSmoothedParam volDepthSmoothed { 1.0f };
    Tweakbench::TBSmoothedParam filtDepthSmoothed { 0.0f };
    Tweakbench::TBSmoothedParam panDepthSmoothed { 0.0f };
    Tweakbench::TBSmoothedParam cutoffSmoothed { 12000.0f };
    Tweakbench::TBSmoothedParam resoSmoothed { 0.2f };
    Tweakbench::TBSmoothedParam mixSmoothed { 1.0f };
    Tweakbench::TBSmoothedParam outputGainSmoothed { 1.0f };
    // XOVER ramps in log2(Hz), so a sweep moves evenly through the octaves.
    Tweakbench::TBSmoothedParam xoverLog2Smoothed { 14.287712f };   // log2(20 kHz)

    bool snapRequested = false;

    std::array<int, maxTriggersPerBlock> midiTriggerOffsets_ {};
    float displayPhaseValue = 0.0f;
};
