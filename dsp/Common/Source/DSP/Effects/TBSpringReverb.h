// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "DSP/Utilities/TBOnePole.h"
#include "DSP/Utilities/TBTransferCurves.h"
#include <juce_core/juce_core.h>
#include <cmath>
#include <vector>

#ifndef M_PI
#define M_PI 3.14159265358979323846f
#endif

/**
 * TBSpringReverb - Simple spring reverb emulation
 *
 * Models a small spring tank.
 * Uses a network of allpass filters and comb filters to create
 * the characteristic "boingy" spring sound.
 */
class TBSpringReverb
{
public:
    TBSpringReverb() = default;

    void prepare(double newSampleRate, int /*maxBlockSize*/)
    {
        sampleRate = newSampleRate;
        updateDampingCoefficients();

        const auto preDelaySamples = static_cast<size_t>(std::max(
            1.0f, std::round(PRE_DELAY_SECONDS * sampleRate)));
        preDelayBuffer.resize(preDelaySamples, 0.0f);

        // Initialize allpass delays
        for (int i = 0; i < NUM_ALLPASS; ++i)
        {
            auto delaySamples = static_cast<size_t>(ALLPASS_TIMES_MS[i] * sampleRate / 1000.0f);
            allpassDelays[i].resize(delaySamples + 1, 0.0f);
            allpassPos[i] = 0;
        }

        // Initialize comb delays
        for (int i = 0; i < NUM_COMBS; ++i)
        {
            auto delaySamples = static_cast<size_t>(COMB_TIMES_MS[i] * sampleRate / 1000.0f);
            combDelays[i].resize(delaySamples + 1, 0.0f);
            combPos[i] = 0;
            combFilterState[i] = 0.0f;
        }

        reset();
    }

    void reset()
    {
        for (int i = 0; i < NUM_ALLPASS; ++i)
        {
            std::fill(allpassDelays[i].begin(), allpassDelays[i].end(), 0.0f);
            allpassPos[i] = 0;
        }

        for (int i = 0; i < NUM_COMBS; ++i)
        {
            std::fill(combDelays[i].begin(), combDelays[i].end(), 0.0f);
            combPos[i] = 0;
            combFilterState[i] = 0.0f;
        }

        std::fill(preDelayBuffer.begin(), preDelayBuffer.end(), 0.0f);
        preDelayPos = 0;
    }

    void setDecay(float newDecay)
    {
        decay = juce::jlimit(0.0f, 0.99f, newDecay);
    }

    void setDamping(float newDamping)
    {
        damping = juce::jlimit(0.0f, 1.0f, newDamping);
        updateDampingCoefficients();
    }

    void setMix(float newMix)
    {
        mix = juce::jlimit(0.0f, 1.0f, newMix);
    }

    size_t getPreDelaySamples() const noexcept
    {
        return preDelayBuffer.size();
    }

    float getDampingInputCoefficient() const noexcept
    {
        return dampingInputCoefficient;
    }

    // Process mono input, return mono output
    float processSample(float input)
    {
        input = finiteOrZero(input);

        // Pre-delay (spring travel time ~30ms)
        float preDelayed = finiteOrZero(preDelayBuffer[preDelayPos]);
        preDelayBuffer[preDelayPos] = input;
        preDelayPos = (preDelayPos + 1) % preDelayBuffer.size();

        // Diffusion through the input allpass filters (indices 0..N-2).
        float diffused = preDelayed;
        for (int i = 0; i < NUM_ALLPASS - 1; ++i)
        {
            diffused = processAllpass(i, diffused);
        }

        // Parallel comb filters
        float combSum = 0.0f;
        for (int i = 0; i < NUM_COMBS; ++i)
        {
            combSum += processComb(i, diffused);
        }
        combSum /= static_cast<float>(NUM_COMBS);

        // Final output through a DEDICATED allpass (index N-1). Reusing a
        // diffusion allpass here (previously index 0) fed the comb-sum output
        // back into the comb input through the shared delay line — an unintended
        // feedback path that made the reverb self-oscillate at the default decay.
        float output = processAllpass(NUM_ALLPASS - 1, combSum * 0.5f);

        // Mix
        return finiteOrZero(input * (1.0f - mix) + output * mix);
    }

    // Process stereo (mono reverb with stereo spread)
    void process(float* leftChannel, float* rightChannel, int numSamples)
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const float dryL = finiteOrZero(leftChannel[i]);
            const float dryR = finiteOrZero(rightChannel[i]);
            float mono = (dryL + dryR) * 0.5f;
            float wet = processSample(mono) - mono * (1.0f - mix); // Just the wet part

            // The reverb is summed on top of its input (a send, not a crossfade),
            // so a hot feed plus a resonant tail can exceed full scale. Bound the
            // summed output — transparent below the knee — so it can never
            // overload, without flattening ordinary reverb levels.
            leftChannel[i] = Tweakbench::TransferCurves::identityKneeLimit(
                finiteOrZero(dryL + wet * mix),
                OUTPUT_LIMIT_KNEE, OUTPUT_LIMIT_CEILING);
            rightChannel[i] = Tweakbench::TransferCurves::identityKneeLimit(
                finiteOrZero(dryR + wet * mix * 0.95f), // Slight difference for width
                OUTPUT_LIMIT_KNEE, OUTPUT_LIMIT_CEILING);
        }
    }

private:
    // 4 allpasses: indices 0..2 diffuse the input, index 3 is a dedicated output
    // diffuser (see processSample — it must NOT be one of the diffusion allpasses
    // or the comb output feeds back into the comb input and self-oscillates).
    static constexpr int NUM_ALLPASS = 4;
    static constexpr int NUM_COMBS = 4;
    static constexpr double PRE_DELAY_SECONDS = 0.03f;
    static constexpr size_t PRE_DELAY_SAMPLES_44K1 = 1323;

    // Summed-output safety limiter (see process()). A little lower than the tape
    // delay's wet ceiling to leave headroom for the tape-hiss layer Maelcum adds
    // afterwards, so the final signal stays within full scale.
    static constexpr float OUTPUT_LIMIT_KNEE = 0.72f;
    static constexpr float OUTPUT_LIMIT_CEILING = 0.92f;

    // Allpass delay times (ms) - prime-ish numbers for diffusion; the 4th is the
    // dedicated output diffuser.
    struct ALLPASS_TIMES_MS_table { static constexpr size_t size() { return 4; } constexpr float operator[](size_t i) const { return i == 0 ? float(5.1f) : i == 1 ? float(7.3f) : i == 2 ? float(11.7f) : float(13.9f); } }; static constexpr ALLPASS_TIMES_MS_table ALLPASS_TIMES_MS {};
    static constexpr float ALLPASS_COEFF = 0.6f;

    // Comb filter delay times (ms) - characteristic spring bounce
    struct COMB_TIMES_MS_table { static constexpr size_t size() { return 4; } constexpr float operator[](size_t i) const { return i == 0 ? float(29.7f) : i == 1 ? float(37.1f) : i == 2 ? float(41.1f) : float(43.7f); } }; static constexpr COMB_TIMES_MS_table COMB_TIMES_MS {};

    double sampleRate = 44100.0f;
    float decay = 0.7f;
    float damping = 0.3f;
    float dampingInputCoefficient = 0.7f;
    float dampingStateCoefficient = 0.3f;
    float mix = 0.3f;

    // Allpass filter state
    std::vector<float> allpassDelays[NUM_ALLPASS];
    int allpassPos[NUM_ALLPASS] = {};

    // Comb filter state
    std::vector<float> combDelays[NUM_COMBS];
    int combPos[NUM_COMBS] = {};
    float combFilterState[NUM_COMBS] = {};

    // Pre-delay buffer
    std::vector<float> preDelayBuffer = std::vector<float>(PRE_DELAY_SAMPLES_44K1, 0.0f);
    size_t preDelayPos = 0;

    void updateDampingCoefficients()
    {
        const float referenceInputCoefficient = 1.0f - damping;
        dampingInputCoefficient = Tweakbench::rateMatchOnePoleCoefficient(
            referenceInputCoefficient, sampleRate);
        dampingStateCoefficient = Tweakbench::isOnePoleReferenceSampleRate(sampleRate)
            ? damping
            : 1.0f - dampingInputCoefficient;
    }

    float processAllpass(int index, float input)
    {
        auto& delayLine = allpassDelays[index];
        int& pos = allpassPos[index];

        input = finiteOrZero(input);
        float delayed = finiteOrZero(delayLine[static_cast<size_t>(pos)]);
        float output = -input * ALLPASS_COEFF + delayed;
        delayLine[static_cast<size_t>(pos)] = finiteOrZero(
            input + delayed * ALLPASS_COEFF);

        pos = static_cast<int>((static_cast<size_t>(pos) + 1) % delayLine.size());

        return finiteOrZero(output);
    }

    float processComb(int index, float input)
    {
        auto& delayLine = combDelays[index];
        int& pos = combPos[index];
        float& filterSt = combFilterState[index];

        // Read from delay
        input = finiteOrZero(input);
        float delayed = finiteOrZero(delayLine[static_cast<size_t>(pos)]);
        filterSt = finiteOrZero(filterSt);

        // Lowpass filter in feedback (damping)
        filterSt = delayed * dampingInputCoefficient + filterSt * dampingStateCoefficient;
        filterSt = finiteOrZero(filterSt);

        // Write to delay with feedback
        delayLine[static_cast<size_t>(pos)] = finiteOrZero(
            input + filterSt * decay);

        pos = static_cast<int>((static_cast<size_t>(pos) + 1) % delayLine.size());

        return delayed;
    }

    static float finiteOrZero(float value) noexcept
    {
        return std::isfinite(value) ? value : 0.0f;
    }
};
