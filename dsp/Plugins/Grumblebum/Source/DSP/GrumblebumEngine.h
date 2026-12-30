// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cmath>
#include "DSP/Oscillators/TBAnalogOscillator.h"
#include "DSP/Effects/TBMultiModeFilter.h"
#include "DSP/Effects/TBFilterRetune.h"
#include "DSP/Modulators/TBADSR.h"
#include "DSP/Modulators/TBEnvelopeFollower.h"
#include "DSP/Modulators/TBPitchDetector.h"
#include "DSP/TBSmoothedParam.h"

class GrumblebumEngine
{
public:

    struct Params
    {
        float process = 0.0f, snapping = 0.0f, wave = 0.0f, pitch = 0.0f;
        float preType = 0.0f, preCut = 2000.0f, preRez = 0.0f;
        float postType = 0.0f, postCut = 4000.0f, postRez = 0.0f;
        float mix = 0.5f, attack = 0.01f, decay = 0.1f, sustain = 0.7f, release = 0.3f;
    };

    void prepare(double sampleRate, bool legacyFilterTuning,
                 double paramRampSeconds = Tweakbench::TBSmoothedParam::kDefaultRampSeconds)
    {
        currentSampleRate = sampleRate;
        mixSmoothed.reset(sampleRate, paramRampSeconds);
        postCutLog.reset(sampleRate, paramRampSeconds);
        postRezSmoothed.reset(sampleRate, paramRampSeconds);

        // Setup envelope followers
        envFollowerL.setSampleRate(sampleRate);
        envFollowerR.setSampleRate(sampleRate);
        envFollowerL.setAttackTime(0.005f);
        envFollowerR.setAttackTime(0.005f);
        envFollowerL.setReleaseTime(0.05f);
        envFollowerR.setReleaseTime(0.05f);

        // Setup pitch detectors
        pitchDetectorL.setSampleRate(sampleRate);
        pitchDetectorR.setSampleRate(sampleRate);

        // Setup oscillators
        oscillatorL.setSampleRate(sampleRate);
        oscillatorR.setSampleRate(sampleRate);

        // Setup filters
        preFilterL.setSampleRate(sampleRate);
        preFilterR.setSampleRate(sampleRate);
        postFilterL.setSampleRate(sampleRate);
        postFilterR.setSampleRate(sampleRate);
        preFilterL.reset();
        preFilterR.reset();
        postFilterL.reset();
        postFilterR.reset();
        applyFilterTuning(legacyFilterTuning);

        // Setup ADSRs
        adsrL.setSampleRate(sampleRate);
        adsrR.setSampleRate(sampleRate);
        adsrL.reset();
        adsrR.reset();

        // Reset trigger state
        wasTriggeredL = false;
        wasTriggeredR = false;
    }

    void releaseResources()
    {
        preFilterL.reset();
        preFilterR.reset();
        postFilterL.reset();
        postFilterR.reset();
        adsrL.reset();
        adsrR.reset();
    }

    /** Pushes the filter-tuning flag into the four filters when it changed. */
    void applyFilterTuning(bool legacy)
    {
        if (legacy == appliedLegacyTuning)
            return;

        appliedLegacyTuning = legacy;
        const auto tuning = legacy ? Tweakbench::TBMultiModeFilter::Tuning::Legacy
                                   : Tweakbench::TBMultiModeFilter::Tuning::Accurate;
        preFilterL.setTuning(tuning);
        preFilterR.setTuning(tuning);
        postFilterL.setTuning(tuning);
        postFilterR.setTuning(tuning);
        // processBlock re-maps every knob on every block, so the new cutoffs and
        // resonances land before the next sample is processed.
    }

    /** A whole patch arrived (state restore, program or preset load): the
     *  next block starts exactly as authored instead of ramping in. */
    void armSmoothers()
    {
            mixSmoothed.arm();
            postCutLog.arm();
            postRezSmoothed.arm();
        }

    float trackedFrequency() const { return lastFrequencyL; }
    float envelopeLevel() const { return lastEnvelopeL; }
    bool isTriggered() const { return wasTriggeredL; }

    void process(float* leftChannel, float* rightChannel, int numSamples, const Params& p)
    {
        // Get parameters - SYSTEM
        int processMode = static_cast<int>(p.process);
        int snappingMode = static_cast<int>(p.snapping);
        int wave = static_cast<int>(p.wave);
        int pitch = static_cast<int>(p.pitch);

        // FILTERS
        int preType = static_cast<int>(p.preType);
        float preCut = p.preCut;
        float preRez = p.preRez;
        int postType = static_cast<int>(p.postType);
        float postCut = p.postCut;
        float postRez = p.postRez;

        // MIX/ENV
        // Ramped per sample below; the first set after prepareToPlay snaps.
        mixSmoothed.set(p.mix);
        float attack = p.attack;
        float decay = p.decay;
        float sustain = p.sustain;
        float release = p.release;

        // Update envelope followers
        envFollowerL.setMode(processMode);
        envFollowerR.setMode(processMode);

        // Update pitch detectors
        pitchDetectorL.setSnapMode(snappingMode);
        pitchDetectorR.setSnapMode(snappingMode);
        pitchDetectorL.setPitchOffset(static_cast<float>(pitch * 12));  // Octaves to semitones
        pitchDetectorR.setPitchOffset(static_cast<float>(pitch * 12));

        // Analog mode = slower, more warbly pitch tracking
        float pitchSmoothing = (processMode == 0) ? 0.08f : 0.015f;  // Digital vs Analog
        pitchDetectorL.setSmoothingCoef(pitchSmoothing);
        pitchDetectorR.setSmoothingCoef(pitchSmoothing);

        // Update oscillators
        oscillatorL.setWaveform(wave);
        oscillatorR.setWaveform(wave);

        preFilterL.setType(preType);
        preFilterR.setType(preType);
        postFilterL.setType(postType);
        postFilterR.setType(postType);

        preFilterGain = Tweakbench::FilterRetune::applyMultiMode(preFilterL, preCut, preRez, currentSampleRate, appliedLegacyTuning);
        static_cast<void>(Tweakbench::FilterRetune::applyMultiMode(preFilterR, preCut, preRez, currentSampleRate, appliedLegacyTuning));
        postFilterGain = Tweakbench::FilterRetune::applyMultiMode(postFilterL, postCut, postRez, currentSampleRate, appliedLegacyTuning);
        static_cast<void>(Tweakbench::FilterRetune::applyMultiMode(postFilterR, postCut, postRez, currentSampleRate, appliedLegacyTuning));

        // Post cutoff ramp (see postCutLog), in both tunings. The first set
        // after prepareToPlay, a state restore or a program / preset load snaps;
        // later moves ramp, and while one is moving the per-sample re-tune in
        // the loop overrides the block-rate one above.
        postCutLog.set(std::log2(std::max(postCut, 1.0f)));
        bool rampPostCut = postCutLog.isSmoothing();
        postRezSmoothed.set(postRez);
        bool rampPostRez = postRezSmoothed.isSmoothing();

        // Update ADSRs
        adsrL.setParameters(attack, decay, sustain, release);
        adsrR.setParameters(attack, decay, sustain, release);

        // Process audio
        if (leftChannel == nullptr) return;

        for (int i = 0; i < numSamples; ++i) {
            // Get input samples
            float inL = leftChannel[i];
            float inR = rightChannel[i];

            // Envelope following
            float envL = envFollowerL.process(inL);
            float envR = envFollowerR.process(inR);

            // Trigger detection with hysteresis
            if (!wasTriggeredL && envL > TRIGGER_THRESHOLD) {
                wasTriggeredL = true;
                adsrL.noteOn();
            } else if (wasTriggeredL && envL < RELEASE_THRESHOLD) {
                wasTriggeredL = false;
                adsrL.noteOff();
            }

            if (!wasTriggeredR && envR > TRIGGER_THRESHOLD) {
                wasTriggeredR = true;
                adsrR.noteOn();
            } else if (wasTriggeredR && envR < RELEASE_THRESHOLD) {
                wasTriggeredR = false;
                adsrR.noteOff();
            }

            // Pitch detection
            float freqL = pitchDetectorL.process(inL);
            float freqR = pitchDetectorR.process(inR);
            lastFrequencyL = freqL;

            // Update oscillator frequencies
            oscillatorL.setFrequency(freqL);
            oscillatorR.setFrequency(freqR);

            // Generate oscillator output - but only if we have signal
            // This prevents high-frequency noise when idle
            float oscL = 0.0f;
            float oscR = 0.0f;

            // Only run oscillator if envelope is above noise floor
            // This gates the oscillator when there's no input signal
            if (envL > 0.001f || wasTriggeredL) {
                oscL = oscillatorL.process();
            }
            if (envR > 0.001f || wasTriggeredR) {
                oscR = oscillatorR.process();
            }

            float filteredL = preFilterL.process(oscL) * preFilterGain;
            float filteredR = preFilterR.process(oscR) * preFilterGain;

            // Post-filter. Each ramp's last sample hands over the exact knob
            // value, so the next block's block-rate re-tune is the same filter.
            if (rampPostCut || rampPostRez) {
                float cut = postCut;
                if (rampPostCut) {
                    const float logCut = postCutLog.next();
                    rampPostCut = postCutLog.isSmoothing();
                    cut = rampPostCut ? std::exp2(logCut) : postCut;
                }
                float rez = postRez;
                const bool movedRez = rampPostRez;
                if (rampPostRez) {
                    const float value = postRezSmoothed.next();
                    rampPostRez = postRezSmoothed.isSmoothing();
                    rez = rampPostRez ? value : postRez;
                }
                if (appliedLegacyTuning) {
                    if (movedRez) {
                        postFilterL.setResonance(rez);
                        postFilterR.setResonance(rez);
                    }
                    postFilterL.setCutoff(cut);
                    postFilterR.setCutoff(cut);
                } else {
                    postFilterGain = Tweakbench::FilterRetune::applyMultiMode(postFilterL, cut, rez, currentSampleRate, false);
                    static_cast<void>(Tweakbench::FilterRetune::applyMultiMode(postFilterR, cut, rez, currentSampleRate, false));
                }
            }
            filteredL = postFilterL.process(filteredL) * postFilterGain;
            filteredR = postFilterR.process(filteredR) * postFilterGain;

            // Apply ADSR envelope
            float adsrValueL = adsrL.getNextValue();
            float adsrValueR = adsrR.getNextValue();
            lastEnvelopeL = adsrValueL;

            // Additional gating: if ADSR is essentially zero, mute completely
            if (adsrValueL < 0.0001f) filteredL = 0.0f;
            if (adsrValueR < 0.0001f) filteredR = 0.0f;

            float wetL = filteredL * adsrValueL;
            float wetR = filteredR * adsrValueR;

            // NaN protection on wet signal
            if (!std::isfinite(wetL)) wetL = 0.0f;
            if (!std::isfinite(wetR)) wetR = 0.0f;

            // Mix wet/dry
            const float mix = mixSmoothed.next();
            float outL = inL * (1.0f - mix) + wetL * mix;
            float outR = inR * (1.0f - mix) + wetR * mix;

            // Final NaN protection - fallback to dry signal
            leftChannel[i] = std::isfinite(outL) ? outL : inL;
            rightChannel[i] = std::isfinite(outR) ? outR : inR;
        }
    }

private:
    // DSP components (stereo)
    Tweakbench::TBEnvelopeFollower envFollowerL;
    Tweakbench::TBEnvelopeFollower envFollowerR;
    Tweakbench::TBPitchDetector pitchDetectorL;
    Tweakbench::TBPitchDetector pitchDetectorR;
    Tweakbench::TBAnalogOscillator oscillatorL;
    Tweakbench::TBAnalogOscillator oscillatorR;
    Tweakbench::TBMultiModeFilter preFilterL;
    Tweakbench::TBMultiModeFilter preFilterR;
    Tweakbench::TBMultiModeFilter postFilterL;
    Tweakbench::TBMultiModeFilter postFilterR;
    Tweakbench::TBADSR adsrL;
    Tweakbench::TBADSR adsrR;

    double currentSampleRate = 44100.0f;

    // Dry/wet mix, ramped per sample: applied to every sample from a
    // once-per-block read, measured at +14.1 dB over the surrounding material.
    Tweakbench::TBSmoothedParam mixSmoothed { 1.0f };

    Tweakbench::TBSmoothedParam postCutLog { std::log2(8000.0f) };

    Tweakbench::TBSmoothedParam postRezSmoothed { 0.0f };

    bool appliedLegacyTuning = true;
    float preFilterGain = 1.0f;
    float postFilterGain = 1.0f;

    // State for envelope-driven triggering
    bool wasTriggeredL = false;
    bool wasTriggeredR = false;
    float lastFrequencyL = 0.0f;   // read-only taps, see trackedFrequency()
    float lastEnvelopeL = 0.0f;
    static constexpr float TRIGGER_THRESHOLD = 0.05f;
    static constexpr float RELEASE_THRESHOLD = 0.02f;

};
