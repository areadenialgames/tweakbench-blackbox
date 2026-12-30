// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cmath>
#include <juce_audio_basics/juce_audio_basics.h>
#include "DSP/Effects/TBLadderFilter.h"
#include "DSP/Effects/TBFilterRetune.h"
#include "DSP/Effects/TBClassicLadder.h"
#include "DSP/Effects/TBSoftDistortion.h"
#include "DSP/Modulators/TBADSR.h"

class CairoEngine
{
public:

    struct Params
    {
        float speed = 5.0f, attack = 0.01f, decay = 0.1f, sustain = 0.7f, release = 0.1f;
        float filterCutoff = 8000.0f, filterRes = 0.0f, filterLevel = 0.5f;
        float distLevel = 0.0f, distShape = 0.5f, distLimit = 1.0f, mix = 1.0f;
    };

    struct Position
    {
        bool hasPosition = false;
        bool hasBpm = false;
        double bpm = 120.0f;
        bool isPlaying = false;
        bool hasPpq = false;
        double ppq = 0.0f;
    };

    void prepare(double sampleRate, bool legacyFilterTuning, const Params& p,
                 double paramRampSeconds = 0.01f)
    {
        currentSampleRate = sampleRate;

        // Initialize envelopes
        gateEnvL.setSampleRate(sampleRate);
        gateEnvR.setSampleRate(sampleRate);

        // Initialize filters
        filterL.setSampleRate(sampleRate);
        filterR.setSampleRate(sampleRate);
        filterL.reset();
        filterR.reset();
        ladderL.setSampleRate(sampleRate);
        ladderR.setSampleRate(sampleRate);
        ladderL.reset();
        ladderR.reset();
        ladderRequestHz = -1.0f;   // the mapping depends on the sample rate
        appliedLegacyTuning = legacyFilterTuning;

        // Reset distortion
        distL.reset();
        distR.reset();

        // Reset timing
        samplesSinceLastTrigger = 0.0f;
        samplesPerTrigger = 0.0f;

        for (auto* smoothed : { &cutoffSmoothed, &filterLevelSmoothed, &distLevelSmoothed, &mixSmoothed })
            smoothed->reset(sampleRate, paramRampSeconds);
        cutoffSmoothed.setCurrentAndTargetValue(p.filterCutoff);
        filterLevelSmoothed.setCurrentAndTargetValue(p.filterLevel);
        distLevelSmoothed.setCurrentAndTargetValue(p.distLevel);
        mixSmoothed.setCurrentAndTargetValue(p.mix);
    }

    void releaseResources()
    {
        filterL.reset();
        filterR.reset();
        ladderL.reset();
        ladderR.reset();
    }

    void applyFilterTuning(bool legacy)
    {
        if (legacy == appliedLegacyTuning)
            return;

        appliedLegacyTuning = legacy;
        // The pair that just went inactive starts clean if the flag flips back;
        // the pair becoming active was reset when it went inactive, or in
        // prepareToPlay.
        if (legacy) {
            ladderL.reset();
            ladderR.reset();
        } else {
            filterL.reset();
            filterR.reset();
        }
        ladderRequestHz = -1.0f;   // remap on the next sample
    }

    void process(float* leftChannel, float* rightChannel, int numSamples, const Params& p, const Position& position)
    {
        // Get tempo and transport from host
        if (position.hasPosition) {
            if (position.hasBpm) {
                currentTempo = position.bpm;
            }
            isPlaying = position.isPlaying;

            // Sync to host position
            if (position.hasPpq) {
                double ppq = position.ppq;
                int speedIndex = static_cast<int>(p.speed);
                double divisionBeats = getDivisionInBeats(speedIndex);

                // Calculate samples per trigger
                double secondsPerBeat = 60.0f / currentTempo;
                double secondsPerTrigger = secondsPerBeat * divisionBeats;
                samplesPerTrigger = secondsPerTrigger * currentSampleRate;

                // Calculate position within current division
                double ppqInDivision = std::fmod(ppq, divisionBeats);
                samplesSinceLastTrigger = (ppqInDivision / divisionBeats) * samplesPerTrigger;
            }
        }

        // Get parameters
        int speedIndex = static_cast<int>(p.speed);
        float attack = p.attack;
        float decay = p.decay;
        float sustain = p.sustain;
        float release = p.release;
        float filterCutoff = p.filterCutoff;
        float filterRes = p.filterRes;
        float distLevel = p.distLevel;
        float distShape = p.distShape;
        float distLimit = p.distLimit;
        cutoffSmoothed.setTargetValue(filterCutoff);
        filterLevelSmoothed.setTargetValue(p.filterLevel);
        distLevelSmoothed.setTargetValue(distLevel);
        mixSmoothed.setTargetValue(p.mix);

        // Update envelope parameters
        gateEnvL.setAttack(attack);
        gateEnvL.setDecay(decay);
        gateEnvL.setSustain(sustain);
        gateEnvL.setRelease(release);
        gateEnvR.setParameters(attack, decay, sustain, release);

        if (appliedLegacyTuning) {
            filterL.setCutoff(filterCutoff);
            filterL.setResonance(filterRes);
            filterR.setCutoff(filterCutoff);
            filterR.setResonance(filterRes);
        } else {
            updateLadders(filterCutoff, filterRes);
        }

        // Update distortion
        distL.setShape(distShape);
        distL.setLimit(distLimit);
        distL.setDrive(1.0f + distLevel * 3.0f);  // Drive increases with level
        distR.setShape(distShape);
        distR.setLimit(distLimit);
        distR.setDrive(1.0f + distLevel * 3.0f);

        // Calculate samples per trigger
        double secondsPerBeat = 60.0f / currentTempo;
        double divisionBeats = getDivisionInBeats(speedIndex);
        double secondsPerTrigger = secondsPerBeat * divisionBeats;
        samplesPerTrigger = secondsPerTrigger * currentSampleRate;

        for (int i = 0; i < numSamples; ++i) {
            // Check for gate trigger
            if (isPlaying && samplesPerTrigger > 0) {
                samplesSinceLastTrigger += 1.0f;
                if (samplesSinceLastTrigger >= samplesPerTrigger) {
                    samplesSinceLastTrigger -= samplesPerTrigger;
                    // Trigger envelopes
                    gateEnvL.noteOn();
                    gateEnvR.noteOn();

                    // Schedule note off after attack+decay to enter release
                    // Actually we let the envelope run its full cycle
                }

                // Release after sustain period (half the division time)
                double holdTime = samplesPerTrigger * 0.5f;
                if (samplesSinceLastTrigger >= holdTime && gateEnvL.isActive()) {
                    gateEnvL.noteOff();
                    gateEnvR.noteOff();
                }
            }

            // Ramp cutoff and drive per sample only while a change is in flight;
            // the settled values were set above, so a still render is unchanged.
            if (cutoffSmoothed.isSmoothing()) {
                const float cutoff = cutoffSmoothed.getNextValue();
                if (appliedLegacyTuning) {
                    filterL.setCutoff(cutoff);
                    filterR.setCutoff(cutoff);
                } else {
                    updateLadders(cutoff, filterRes);
                }
            }
            const float filterLevel = filterLevelSmoothed.getNextValue();
            if (distLevelSmoothed.isSmoothing()) {
                distLevel = distLevelSmoothed.getNextValue();
                distL.setDrive(1.0f + distLevel * 3.0f);
                distR.setDrive(1.0f + distLevel * 3.0f);
            }
            const float mix = mixSmoothed.getNextValue();

            // Get input samples
            float inL = leftChannel[i];
            float inR = rightChannel[i];

            // Get envelope values
            float envL = gateEnvL.getNextValue();
            float envR = gateEnvR.getNextValue();
            lastEnvelope = envL;

            // Apply gate
            float gatedL = inL * envL;
            float gatedR = inR * envR;

            float filteredL, filteredR;
            if (appliedLegacyTuning) {
                filteredL = filterL.process(gatedL);
                filteredR = filterR.process(gatedR);
            } else {
                filteredL = ladderL.process(gatedL) * ladderGain;
                filteredR = ladderR.process(gatedR) * ladderGain;
            }
            float postFilterL = gatedL * (1.0f - filterLevel) + filteredL * filterLevel;
            float postFilterR = gatedR * (1.0f - filterLevel) + filteredR * filterLevel;

            // Apply distortion with wet/dry mix
            float distortedL = distL.process(postFilterL);
            float distortedR = distR.process(postFilterR);
            float wetL = postFilterL * (1.0f - distLevel) + distortedL * distLevel;
            float wetR = postFilterR * (1.0f - distLevel) + distortedR * distLevel;

            // Final wet/dry mix
            float outL = inL * (1.0f - mix) + wetL * mix;
            float outR = inR * (1.0f - mix) + wetR * mix;

            leftChannel[i] = outL;
            rightChannel[i] = outR;
        }
    }

    void gateOn() { gateEnvL.noteOn(); gateEnvR.noteOn(); }
    void gateOff() { gateEnvL.noteOff(); gateEnvR.noteOff(); }

    /** The left gate envelope's value at the last processed sample (0..1). */
    float envelope() const { return lastEnvelope; }

    static double getDivisionInBeats(int speedIndex)
    {
        // Map speed index to beat divisions
        // 0=1/64, 1=1/32, 2=1/24, 3=1/16, 4=1/12, 5=1/8, 6=1/4, 7=1/3, 8=1/2, 9=1
        switch (speedIndex) {
            case 0: return 1.0f / 16.0f;   // 1/64 = 1/16 beat
            case 1: return 1.0f / 8.0f;    // 1/32 = 1/8 beat
            case 2: return 1.0f / 6.0f;    // 1/24 = triplet sixteenth
            case 3: return 1.0f / 4.0f;    // 1/16 = 1/4 beat
            case 4: return 1.0f / 3.0f;    // 1/12 = triplet eighth
            case 5: return 1.0f / 2.0f;    // 1/8 = half beat
            case 6: return 1.0f;          // 1/4 = one beat
            case 7: return 4.0f / 3.0f;    // 1/3 = dotted quarter
            case 8: return 2.0f;          // 1/2 = two beats
            case 9: return 4.0f;          // 1 = one bar (4 beats)
            default: return 1.0f;
        }
    }

private:
    void updateLadders(float requestHz, float resonance)
    {
        if (juce::approximatelyEqual(requestHz, ladderRequestHz)
            && juce::approximatelyEqual(resonance, ladderResonanceIn))
            return;
        ladderRequestHz = requestHz;
        ladderResonanceIn = resonance;
        const auto settings = Tweakbench::FilterRetune::classicToLadder(
            requestHz, resonance, 0.0f, currentSampleRate,
            // This filter is on the summed mix, so nothing ends a
            // self-oscillation; it would ring on after key release.
            Tweakbench::FilterRetune::SelfOscillation::Damped);
        ladderL.setCutoffNormalized(settings.cutoffOverFs);
        ladderL.setResonance(settings.resonance);
        ladderR.setCutoffNormalized(settings.cutoffOverFs);
        ladderR.setResonance(settings.resonance);
        ladderGain = settings.outputGain;
    }

    // DSP components (stereo)
    Tweakbench::TBADSR gateEnvL;
    Tweakbench::TBADSR gateEnvR;
    Tweakbench::TBClassicLadder filterL;
    Tweakbench::TBClassicLadder filterR;
    Tweakbench::TBLadderFilter ladderL;
    Tweakbench::TBLadderFilter ladderR;
    bool appliedLegacyTuning = false;
    float ladderRequestHz = -1.0f;      // last request the ladders were mapped for
    float ladderResonanceIn = -1.0f;    // (cutoffSmoothed moves it per sample)
    float ladderGain = 1.0f;
    Tweakbench::TBSoftDistortion distL;
    Tweakbench::TBSoftDistortion distR;

    // BPM sync state
    double currentSampleRate = 44100.0f;
    double currentTempo = 120.0f;
    double samplesSinceLastTrigger = 0.0f;
    double samplesPerTrigger = 0.0f;
    bool isPlaying = false;
    float lastEnvelope = 0.0f;

    juce::SmoothedValue<float> cutoffSmoothed;
    juce::SmoothedValue<float> filterLevelSmoothed;
    juce::SmoothedValue<float> distLevelSmoothed;
    juce::SmoothedValue<float> mixSmoothed;
};
