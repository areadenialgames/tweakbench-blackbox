// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <juce_core/juce_core.h>
#include "DSP/Utilities/TBInterpolation.h"
#include "DSP/Utilities/TBOnePole.h"
#include "DSP/Utilities/TBTransferCurves.h"
#include <cmath>
#include "DSP/TBSmoothedParam.h"
#include <random>

#ifndef M_PI
#define M_PI 3.14159265358979323846f
#endif

class TBTapeDelay
{
public:
    // RE-201 head delay time ranges (in milliseconds)
    static constexpr float HEAD1_MIN_MS = 69.0f;
    static constexpr float HEAD1_MAX_MS = 177.0f;
    static constexpr float HEAD2_MIN_MS = 131.0f;
    static constexpr float HEAD2_MAX_MS = 337.0f;
    static constexpr float HEAD3_MIN_MS = 189.0f;
    static constexpr float HEAD3_MAX_MS = 489.0f;

    // Synced head-1 range: down to a 1/32 at fast tempos, up to the buffer reach.
    static constexpr float SYNC_MIN_MS = 10.0f;
    static constexpr float SYNC_MAX_MS = 1450.0f;

    // Maximum delay buffer size (enough for ~2.5s at 192kHz for extended manual mode)
    static constexpr int MAX_DELAY_SAMPLES = 36000;

    // Wet-path safety limiter. The multi-head sum can peak near sqrt(3) and hot
    // feedback keeps the recirculating buffer near full scale, so the wet signal
    // is bounded before it is mixed with the dry path — transparent below the
    // knee, smoothly asymptotic to the ceiling above it. Only the wet term is
    // limited; the dry passthrough is never touched, so a clean input is never
    // squashed (a randomized patch simply cannot overload the output).
    static constexpr float WET_LIMIT_KNEE = 0.80f;
    static constexpr float WET_LIMIT_CEILING = 0.97f;

    static constexpr float HEAD2_RATIO = 1.9f;
    static constexpr float HEAD3_RATIO = 2.75f;

    // Mode definitions (which heads are active)
    // Modes 1-4: Echo only, Modes 5-11: Echo+Reverb, Mode 12: Reverb only
    struct Mode {
        bool head1;
        bool head2;
        bool head3;
        bool reverb;
    };

    static Mode modeAt(int m) { return { (725 >> m & 1) != 0, (870 >> m & 1) != 0, (1144 >> m & 1) != 0, m >= 4 }; }

    // Tape age presets
    enum class TapeAge { New, Used, Old };

    TBTapeDelay()
    {
        reset();
    }

    void prepare(double newSampleRate, int /*maxBlockSize*/)
    {
        mix.reset(newSampleRate);
        sampleRate = newSampleRate;
        updateFilterCoefficients();

        // Initialize delay buffers
        for (int ch = 0; ch < 2; ++ch)
        {
            delayBuffer[ch].resize(static_cast<size_t>(MAX_DELAY_SAMPLES), 0.0f);
        }

        // Initialize filters for each head (one-pole lowpass)
        for (int h = 0; h < 3; ++h)
        {
            headFilterState[0][h] = 0.0f;
            headFilterState[1][h] = 0.0f;
        }

        // Feedback filter state
        feedbackFilterState[0] = 0.0f;
        feedbackFilterState[1] = 0.0f;

        // Initialize noise generator
        noiseGen.seed(42);

        reset();
    }

    void reset()
    {
        writePos = 0;

        for (int ch = 0; ch < 2; ++ch)
        {
            std::fill(delayBuffer[ch].begin(), delayBuffer[ch].end(), 0.0f);
            feedbackSample[ch] = 0.0f;

            for (int h = 0; h < 3; ++h)
            {
                headFilterState[ch][h] = 0.0f;
            }
            feedbackFilterState[ch] = 0.0f;
        }

        wowPhase = 0.0f;
        flutterPhase = 0.0f;
        noiseState = 0.0f;
    }

    // Set delay time as normalized 0-1 (maps to RE-201 repeat rate range)
    void setDelayTime(float normalized)
    {
        delayTimeNorm = juce::jlimit(0.0f, 1.0f, normalized);
        useSyncDelay = false;
        updateDelayTimes();
    }

    // Set delay time in milliseconds directly (for manual/extended mode)
    // This bypasses the RE-201 head range limits for longer delays
    void setDelayTimeMs(float ms)
    {
        // For manual mode, allow full range up to 2500ms
        static constexpr float MANUAL_MIN_MS = 50.0f;
        static constexpr float MANUAL_MAX_MS = 1450.0f;

        ms = juce::jlimit(MANUAL_MIN_MS, MANUAL_MAX_MS, ms);

        // Store the actual delay time in ms and calculate samples directly
        manualDelayMs = ms;
        useManualDelay = true;
        useSyncDelay = false;
        updateDelayTimes();
    }

    // Set delay time synced to tempo (uses RE-201 accurate ranges)
    void setDelayTimeSync(double bpm, float noteDivision)
    {
        // noteDivision: 1.0 = quarter note, 0.5 = eighth, 2.0 = half, etc.
        float beatMs = (60000.0f / static_cast<float>(juce::jmax(1.0f, bpm))) * noteDivision;

        // The division itself, not the RE-201 head-1 range: clamping to
        // 69-177 ms meant almost every synced setting ignored the tempo.
        // Heads 2 and 3 sit at 2x and 3x (near the tape's 1.9/2.75 spacing,
        // but on the grid), each within the buffer's 2.5 s reach.
        syncHead1Ms = juce::jlimit(SYNC_MIN_MS, SYNC_MAX_MS, beatMs);
        useManualDelay = false;
        useSyncDelay = true;
        updateDelayTimes();
    }

    void setMode(int modeIndex)
    {
        currentMode = juce::jlimit(0, 11, modeIndex);
    }

    void setFeedback(float fb)
    {
        feedback = juce::jlimit(0.0f, 1.1f, fb); // Allow slight over 1.0 for self-oscillation
    }

    void setMix(float wet)
    {
        mix.set(juce::jlimit(0.0f, 1.0f, wet));
    }

    void setWowFlutter(float amount)
    {
        wowFlutterAmount = juce::jlimit(0.0f, 1.0f, amount);
    }

    void setTapeAge(TapeAge age)
    {
        // Maelcum refreshes this parameter every block.
        if (tapeAge == age)
            return;

        tapeAge = age;
        updateTapeCharacter();
    }

    void setTapeNoise(float level)
    {
        noiseLevel = juce::jlimit(0.0f, 1.0f, level);
    }

    void setBass(float db)
    {
        bassGain = std::pow(10.0f, juce::jlimit(-12.0f, 12.0f, db) / 20.0f);
    }

    void setTreble(float db)
    {
        // Treble affects the head filter cutoff
        trebleGain = std::pow(10.0f, juce::jlimit(-12.0f, 12.0f, db) / 20.0f);
        updateHeadFilters();
    }

    void setInputGain(float gain)
    {
        inputGain = juce::jlimit(0.0f, 4.0f, gain);
    }

    // Process stereo audio
    void process(float* leftChannel, float* rightChannel, int numSamples)
    {
        const Mode mode = modeAt(currentMode);

        const int activeHeadCount = (mode.head1 ? 1 : 0)
            + (mode.head2 ? 1 : 0) + (mode.head3 ? 1 : 0);
        const float feedbackGain = activeHeadCount > 1
            ? feedback / std::sqrt(static_cast<float>(activeHeadCount))
            : feedback;

        for (int i = 0; i < numSamples; ++i)
        {
            const float dryL = finiteOrZero(leftChannel[i]);
            const float dryR = finiteOrZero(rightChannel[i]);

            // Get modulation for this sample
            float modulation = getWowFlutterModulation();

            // Input with saturation
            float inL = saturate(dryL * inputGain);
            float inR = saturate(dryR * inputGain);

            // Add feedback to input (before writing to buffer). feedbackGain is
            // the head-count-compensated coefficient (see above) that keeps the
            // loop stable for multi-head modes.
            float toBufferL =
                inL + finiteOrZero(feedbackSample[0]) * feedbackGain;
            float toBufferR =
                inR + finiteOrZero(feedbackSample[1]) * feedbackGain;

            // Soft limit the feedback loop
            toBufferL = softLimit(toBufferL);
            toBufferR = softLimit(toBufferR);

            // Write to delay buffer
            delayBuffer[0][static_cast<size_t>(writePos)] = toBufferL;
            delayBuffer[1][static_cast<size_t>(writePos)] = toBufferR;

            // Read from each head with modulation
            float wetL = 0.0f;
            float wetR = 0.0f;
            int activeHeads = 0;

            if (mode.head1)
            {
                float delayMs = head1DelayMs + modulation * wowFlutterAmount * 3.0f;
                wetL += readHead(0, 0, delayMs);
                wetR += readHead(1, 0, delayMs);
                activeHeads++;
            }

            if (mode.head2)
            {
                float delayMs = head2DelayMs + modulation * wowFlutterAmount * 3.0f;
                wetL += readHead(0, 1, delayMs);
                wetR += readHead(1, 1, delayMs);
                activeHeads++;
            }

            if (mode.head3)
            {
                float delayMs = head3DelayMs + modulation * wowFlutterAmount * 3.0f;
                wetL += readHead(0, 2, delayMs);
                wetR += readHead(1, 2, delayMs);
                activeHeads++;
            }

            // Normalize if multiple heads
            if (activeHeads > 1)
            {
                float norm = 1.0f / std::sqrt(static_cast<float>(activeHeads));
                wetL *= norm;
                wetR *= norm;
            }

            // Apply feedback filter (progressive darkening)
            feedbackSample[0] = applyFeedbackFilter(0, wetL);
            feedbackSample[1] = applyFeedbackFilter(1, wetR);

            // Add tape noise
            if (noiseLevel > 0.0f)
            {
                float noise = generateNoise() * noiseLevel * 0.01f;
                wetL += noise;
                wetR += noise;
            }

            // Bound the wet signal so no combination of mode, feedback, and
            // multi-head summing can drive the output past full scale. The dry
            // path below is deliberately left unlimited.
            wetL = Tweakbench::TransferCurves::identityKneeLimit(
                wetL, WET_LIMIT_KNEE, WET_LIMIT_CEILING);
            wetR = Tweakbench::TransferCurves::identityKneeLimit(
                wetR, WET_LIMIT_KNEE, WET_LIMIT_CEILING);

            // Mix dry/wet, ramped per sample so moving MIX does not step the
            // crossfade at a block boundary (Maelcum, +10.4 dB).
            const float mixNow = mix.next();
            leftChannel[i] = finiteOrZero(
                dryL * (1.0f - mixNow) + wetL * mixNow);
            rightChannel[i] = finiteOrZero(
                dryR * (1.0f - mixNow) + wetR * mixNow);

            // Advance write position
            writePos = (writePos + 1) % MAX_DELAY_SAMPLES;

            // Advance modulation phases
            advanceModulation();
        }
    }

    // Get current delay times for display
    float getHead1DelayMs() const { return head1DelayMs; }
    float getHead2DelayMs() const { return head2DelayMs; }
    float getHead3DelayMs() const { return head3DelayMs; }

    // Check if reverb should be active for current mode
    bool isReverbActive() const { return modeAt(currentMode).reverb; }

private:
    double sampleRate = 44100.0f;

    // Delay buffers (stereo)
    std::vector<float> delayBuffer[2];
    int writePos = 0;

    // Current delay times
    float delayTimeNorm = 0.5f;
    float head1DelayMs = 120.0f;
    float head2DelayMs = 228.0f;
    float head3DelayMs = 330.0f;

    // Manual delay mode (for extended range)
    bool useManualDelay = false;
    bool useSyncDelay = false;
    float syncHead1Ms = 125.0f;
    float manualDelayMs = 300.0f;

    // Parameters
    int currentMode = 0;
    float feedback = 0.5f;
    Tweakbench::TBSmoothedParam mix { 0.5f };
    float wowFlutterAmount = 0.3f;
    float noiseLevel = 0.2f;
    float bassGain = 1.0f;
    float trebleGain = 1.0f;
    float inputGain = 1.0f;
    TapeAge tapeAge = TapeAge::Used;

    // Modulation state
    float wowPhase = 0.0f;
    float flutterPhase = 0.0f;
    float wowRate = 0.8f;      // Hz
    float flutterRate = 6.0f;  // Hz
    float wowDepth = 1.0f;     // ms
    float flutterDepth = 0.3f; // ms

    // Filter states (per channel, per head)
    float headFilterState[2][3] = {};
    float headFilterReferenceCoeff = 0.3f;
    float headFilterCoeff = 0.3f;

    // Feedback filter
    float feedbackFilterState[2] = {};
    float feedbackFilterReferenceCoeff = 0.2f;
    float feedbackFilterCoeff = 0.2f;

    // Feedback samples for recirculation
    float feedbackSample[2] = {};

    // Noise generator
    std::mt19937 noiseGen;
    std::uniform_real_distribution<float> noiseDist{-1.0f, 1.0f};
    float noiseState = 0.0f;
    float noiseFilterCoeff = 0.1f;

    void updateDelayTimes()
    {
        if (useManualDelay)
        {
            // Manual mode: use direct ms value for all heads (no multi-head)
            // In manual mode, all active heads use the same delay time
            head1DelayMs = manualDelayMs;
            head2DelayMs = manualDelayMs;
            head3DelayMs = manualDelayMs;
        }
        else if (useSyncDelay)
        {
            head1DelayMs = syncHead1Ms;
            head2DelayMs = juce::jmin(SYNC_MAX_MS, syncHead1Ms * 2.0f);
            head3DelayMs = juce::jmin(SYNC_MAX_MS, syncHead1Ms * 3.0f);
        }
        else
        {
            head1DelayMs = HEAD1_MIN_MS + delayTimeNorm * (HEAD1_MAX_MS - HEAD1_MIN_MS);

            head2DelayMs = head1DelayMs * HEAD2_RATIO;
            head3DelayMs = head1DelayMs * HEAD3_RATIO;

            // Clamp to valid RE-201 ranges
            head2DelayMs = juce::jlimit(HEAD2_MIN_MS, HEAD2_MAX_MS, head2DelayMs);
            head3DelayMs = juce::jlimit(HEAD3_MIN_MS, HEAD3_MAX_MS, head3DelayMs);
        }
    }

    void updateTapeCharacter()
    {
        switch (tapeAge)
        {
            case TapeAge::New:
                wowDepth = 0.5f;
                flutterDepth = 0.15f;
                headFilterReferenceCoeff = 0.4f;  // Brighter
                feedbackFilterReferenceCoeff = 0.3f;
                break;

            case TapeAge::Used:
                wowDepth = 1.0f;
                flutterDepth = 0.3f;
                headFilterReferenceCoeff = 0.3f;  // Medium
                feedbackFilterReferenceCoeff = 0.2f;
                break;

            case TapeAge::Old:
                wowDepth = 2.0f;
                flutterDepth = 0.5f;
                headFilterReferenceCoeff = 0.2f;  // Darker
                feedbackFilterReferenceCoeff = 0.15f;
                break;
        }

        updateFilterCoefficients();
    }

    void updateHeadFilters()
    {
        // Treble affects the filter brightness
        updateFilterCoefficients();
    }

    void updateFilterCoefficients() noexcept
    {
        const float headReferenceCoeff = juce::jlimit(
            0.05f, 0.95f, headFilterReferenceCoeff * trebleGain);
        headFilterCoeff = Tweakbench::rateMatchOnePoleCoefficient(
            headReferenceCoeff, sampleRate);
        feedbackFilterCoeff = Tweakbench::rateMatchOnePoleCoefficient(
            feedbackFilterReferenceCoeff, sampleRate);
        noiseFilterCoeff = Tweakbench::rateMatchOnePoleCoefficient(0.1f, sampleRate);
    }

    float getWowFlutterModulation()
    {
        float wow = std::sin(wowPhase * 2.0f * static_cast<float>(M_PI)) * wowDepth;
        float flutter = std::sin(flutterPhase * 2.0f * static_cast<float>(M_PI)) * flutterDepth;

        // Add subtle random component for organic feel
        float random = noiseDist(noiseGen) * 0.1f * wowFlutterAmount;

        return wow + flutter + random;
    }

    void advanceModulation()
    {
        wowPhase += wowRate / static_cast<float>(sampleRate);
        if (wowPhase >= 1.0f) wowPhase -= 1.0f;

        flutterPhase += flutterRate / static_cast<float>(sampleRate);
        if (flutterPhase >= 1.0f) flutterPhase -= 1.0f;
    }

    // Read from delay buffer with hermite interpolation
    float readHead(int channel, int headIndex, float delayMs)
    {
        float delaySamples = (delayMs / 1000.0f) * static_cast<float>(sampleRate);

        // Calculate read position
        float readPosFloat = static_cast<float>(writePos) - delaySamples;
        while (readPosFloat < 0.0f) readPosFloat += static_cast<float>(MAX_DELAY_SAMPLES);

        // Hermite interpolation for smooth modulation
        int pos0 = static_cast<int>(readPosFloat);
        float frac = readPosFloat - static_cast<float>(pos0);

        int posM1 = (pos0 - 1 + MAX_DELAY_SAMPLES) % MAX_DELAY_SAMPLES;
        int pos1 = (pos0 + 1) % MAX_DELAY_SAMPLES;
        int pos2 = (pos0 + 2) % MAX_DELAY_SAMPLES;
        pos0 = pos0 % MAX_DELAY_SAMPLES;

        float xm1 = finiteOrZero(
            delayBuffer[channel][static_cast<size_t>(posM1)]);
        float x0 = finiteOrZero(
            delayBuffer[channel][static_cast<size_t>(pos0)]);
        float x1 = finiteOrZero(
            delayBuffer[channel][static_cast<size_t>(pos1)]);
        float x2 = finiteOrZero(
            delayBuffer[channel][static_cast<size_t>(pos2)]);

        float sample = Tweakbench::hermite4(xm1, x0, x1, x2, frac);

        // Apply head filter (tape head frequency response)
        sample = applyHeadFilter(channel, headIndex, sample);

        return sample;
    }

    float applyHeadFilter(int channel, int headIndex, float input)
    {
        auto& state = headFilterState[channel][headIndex];
        state = finiteOrZero(state);

        // One-pole lowpass filter (simulates tape head HF rolloff)
        state = finiteOrZero(input) * headFilterCoeff
            + state * (1.0f - headFilterCoeff);

        state = finiteOrZero(state);
        return state;
    }

    float applyFeedbackFilter(int channel, float input)
    {
        auto& state = feedbackFilterState[channel];
        state = finiteOrZero(state);

        // Progressive darkening in feedback loop
        state = finiteOrZero(input) * feedbackFilterCoeff
            + state * (1.0f - feedbackFilterCoeff);

        state = finiteOrZero(state);
        return state;
    }

    // Odd-symmetric tape saturation (soft clipping with odd harmonics)
    float saturate(float x)
    {
        return Tweakbench::TransferCurves::tapeSaturation(x);
    }

    // Soft limiter for feedback loop
    float softLimit(float x)
    {
        return std::tanh(finiteOrZero(x));
    }

    // Generate filtered noise (tape hiss)
    float generateNoise()
    {
        float white = noiseDist(noiseGen);

        // Simple lowpass for pink-ish noise
        noiseState = white * noiseFilterCoeff
            + finiteOrZero(noiseState) * (1.0f - noiseFilterCoeff);
        noiseState = finiteOrZero(noiseState);

        return noiseState;
    }

    static float finiteOrZero(float value) noexcept
    {
        return std::isfinite(value) ? value : 0.0f;
    }
};
