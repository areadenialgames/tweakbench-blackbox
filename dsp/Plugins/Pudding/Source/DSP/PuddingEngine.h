// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include "DSP/Effects/TBGranulator.h"
#include "DSP/Effects/TBDelay.h"

class PuddingEngine
{
public:
    // Tempo sync divisions (in beats)
    static constexpr int NUM_SYNC_OPTIONS = 16;
    struct SYNC_VALUES_table { static constexpr size_t size() { return 16; } constexpr float operator[](size_t i) const { return i == 0 ? float(1.0f/32.0f) : i == 1 ? float(1.0f/16.0f) : i == 2 ? float(1.0f/8.0f) : i == 3 ? float(1.0f/6.0f) : i == 4 ? float(1.0f/4.0f) : i == 5 ? float(1.0f/3.0f) : i == 6 ? float(1.0f/2.0f) : i == 7 ? float(2.0f/3.0f) : i == 8 ? float(1.0f) : i == 9 ? float(4.0f/3.0f) : i == 10 ? float(3.0f/2.0f) : i == 11 ? float(2.0f) : i == 12 ? float(3.0f) : i == 13 ? float(4.0f) : i == 14 ? float(6.0f) : float(8.0f); } }; static constexpr SYNC_VALUES_table SYNC_VALUES {};

    // Length multipliers
    static constexpr int NUM_LENGTH_OPTIONS = 8;
    struct LENGTH_VALUES_table { static constexpr size_t size() { return 8; } constexpr float operator[](size_t i) const { return i == 0 ? float(0.5f) : i == 1 ? float(1.0f) : i == 2 ? float(2.0f) : i == 3 ? float(3.0f) : i == 4 ? float(4.0f) : i == 5 ? float(6.0f) : i == 6 ? float(8.0f) : float(16.0f); } }; static constexpr LENGTH_VALUES_table LENGTH_VALUES {};

    // Window/envelope types
    static constexpr int NUM_WINDOW_OPTIONS = 7;

    static constexpr float kMaxDelaySeconds = 1.5f;

    struct Params
    {
        float grainPitch = 0.0f, grainRand = 0.0f, windowType = 1.0f, grainRate = 4.0f;
        float rateRand = 0.0f, grainSize = 4.0f, sizeRand = 0.0f;
        float delayFeedback = 0.3f, delaySync = 6.0f, lengthMulti = 1.0f, mix = 0.5f;
    };

    void prepare(double sampleRate)
    {
        currentSampleRate = sampleRate;

        granulatorL.setSampleRate(sampleRate);
        granulatorR.setSampleRate(sampleRate);
        delay.setMaxDelaySeconds(kMaxDelaySeconds);
        delay.setSampleRate(sampleRate);
    }

    void releaseResources()
    {
        granulatorL.reset();
        granulatorR.reset();
        delay.reset();
    }

    /** hasBpm/bpm: the host tempo for this block, when it reports one. */
    void process(float* leftChannel, float* rightChannel, int numSamples, const Params& p,
                 bool hasBpm, double bpm)
    {
        // Update parameters
        updateParameters(p, hasBpm, bpm);

        float mix = p.mix;

        for (int i = 0; i < numSamples; ++i) {
            float inL = leftChannel[i];
            float inR = rightChannel[i];

            // Process through granulators
            float granL = granulatorL.process(inL);
            float granR = granulatorR.process(inR);

            // Process through delay (already has wet/dry mix)
            float outL, outR;
            delay.process(granL, granR, outL, outR);

            // Final mix: dry input + wet processed
            leftChannel[i] = inL * (1.0f - mix) + outL * mix;
            rightChannel[i] = inR * (1.0f - mix) + outR * mix;
        }
    }

private:
    float beatsToMs(float beats) const
    {
        // Convert beats to milliseconds at current tempo
        // beats * (60000 ms/min) / BPM
        return beats * 60000.0f / static_cast<float>(currentBPM);
    }

    void updateParameters(const Params& p, bool hasBpm, double bpm)
    {
        // Get tempo from host
        if (hasBpm)
            currentBPM = bpm;

        // Update granulator parameters
        float pitchSemitones = p.grainPitch;
        float pitchRand = p.grainRand;
        int windowType = static_cast<int>(p.windowType);
        int grainRateIdx = static_cast<int>(p.grainRate);
        float rateRand = p.rateRand;
        int grainSizeIdx = static_cast<int>(p.grainSize);
        float sizeRand = p.sizeRand;

        // Convert sync indices to milliseconds
        float grainRateBeats = SYNC_VALUES[std::min(grainRateIdx, NUM_SYNC_OPTIONS - 1)];
        float grainSizeBeats = SYNC_VALUES[std::min(grainSizeIdx, NUM_SYNC_OPTIONS - 1)];
        float grainRateMs = beatsToMs(grainRateBeats);
        float grainSizeMs = beatsToMs(grainSizeBeats);

        // Apply to both granulators
        granulatorL.setPitch(pitchSemitones);
        granulatorL.setPitchVariation(pitchRand);
        granulatorL.setEnvelopeType(windowType);
        granulatorL.setGrainRate(grainRateMs);
        granulatorL.setGrainRateVariation(rateRand);
        granulatorL.setGrainSize(grainSizeMs);
        granulatorL.setGrainSizeVariation(sizeRand);

        granulatorR.setPitch(pitchSemitones);
        granulatorR.setPitchVariation(pitchRand);
        granulatorR.setEnvelopeType(windowType);
        granulatorR.setGrainRate(grainRateMs);
        granulatorR.setGrainRateVariation(rateRand);
        granulatorR.setGrainSize(grainSizeMs);
        granulatorR.setGrainSizeVariation(sizeRand);

        // Update delay parameters
        float feedback = p.delayFeedback;
        int delaySyncIdx = static_cast<int>(p.delaySync);
        int lengthMultiIdx = static_cast<int>(p.lengthMulti);

        float delaySyncBeats = SYNC_VALUES[std::min(delaySyncIdx, NUM_SYNC_OPTIONS - 1)];
        float lengthMulti = LENGTH_VALUES[std::min(lengthMultiIdx, NUM_LENGTH_OPTIONS - 1)];
        float delayMs = beatsToMs(delaySyncBeats) * lengthMulti;

        // The synced time goes straight to the delay. It used to be squeezed into
        // TBDelay's 50-500 ms setTime() range, so a quarter note stuck at 500 ms
        // below 120 BPM and the long divisions never followed the tempo. Times
        // past kMaxDelaySeconds hold there.
        delay.setTimeSeconds(std::clamp(delayMs * 0.001f, 0.001f, kMaxDelaySeconds));
        delay.setFeedback(feedback);
        delay.setAmount(p.mix);

        // Set granulator mix (granulator feeds into delay)
        granulatorL.setMix(1.0f);  // Granulator always fully wet internally
        granulatorR.setMix(1.0f);
    }

    Tweakbench::TBGranulator granulatorL;
    Tweakbench::TBGranulator granulatorR;
    Tweakbench::TBDelay delay;
    double currentSampleRate = 44100.0f;
    double currentBPM = 120.0f;
};
