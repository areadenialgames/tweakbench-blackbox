// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cmath>
#include <vector>
#include <algorithm>
#include <random>
#include <cstdint>

#include <juce_core/juce_core.h>
#include "DSP/Utilities/TBInterpolation.h"

namespace Tweakbench {

/**
 * TBDattorroReverb - High-quality algorithmic reverb engine
 *
 * Based on Jon Dattorro's "Effect Design Part 1: Reverberator and Other Filters"
 * (J. Audio Eng. Soc., 1997). Uses a cross-coupled allpass loop topology with
 * modulated delay lines for lush, artifact-free reverb tails.
 *
 * Features:
 * - 8 reverb modes (Hall, Plate, Room, Chamber, Cathedral, Space, Nonlinear, Ambient)
 * - 3 color/era modes (Vintage, Retro, Modern)
 * - Modulated allpass stages for lush tails
 * - Frequency-dependent decay (hi damp + bass mult)
 * - Pre-delay up to 500ms
 * - Post-EQ (hi cut / lo cut)
 */
class TBDattorroReverb {
public:
    // Reverb modes
    enum Mode {
        Hall = 0,
        Plate,
        Room,
        Chamber,
        Cathedral,
        Space,
        Nonlinear,
        Ambient,
        NumModes
    };

    // Color/era modes
    enum Color {
        Vintage = 0,  // 1970s
        Retro,        // 1980s
        Modern,       // Now
        NumColors
    };

    static constexpr std::int64_t kNoiseRandomSeed = 0x524556454e414e54LL;

    TBDattorroReverb() = default;

    void prepare(double sr, int /*maxBlockSize*/) {
        sampleRate = sr;
        for (auto* m : { &memoInputHP, &memoInputLP, &memoHiDamp, &memoBass, &memoHiCut, &memoLoCut,
                         &memoVintage, &memoRetro, &memoShelf, &memoDecay, &memoBassDecay })
            *m = Memo {};

        // Pre-delay: max 500ms
        int maxPreDelaySamples = static_cast<int>(sr * TB_PREDELAY_S) + 1;
        preDelayBuffer.assign(static_cast<size_t>(maxPreDelaySamples), 0.0f);
        preDelayWritePos = 0;

        // Allocate all buffers at maximum size for the sample rate
        // Max delay times in ms for each component (generous max for Cathedral mode + large size)
        const float maxInputAPDelayMs = 20.0f;
        const float maxTankAPDelayMs = 30.0f;
        const float maxTankDelayMs = 200.0f;

        for (int i = 0; i < 4; ++i) {
            auto inputAPSize = static_cast<size_t>(sr * maxInputAPDelayMs / 1000.0f) + 16;
            inputAP[i].buffer.assign(inputAPSize, 0.0f);
            inputAP[i].writePos = 0;
        }

        for (int b = 0; b < 2; ++b) {
            auto modAPSize = static_cast<size_t>(sr * maxTankAPDelayMs / 1000.0f) + 64;
            tank[b].modAP.buffer.assign(modAPSize, 0.0f);
            tank[b].modAP.writePos = 0;

            auto delay1Size = static_cast<size_t>(sr * maxTankDelayMs / 1000.0f) + 16;
            tank[b].delay1.buffer.assign(delay1Size, 0.0f);
            tank[b].delay1.writePos = 0;

            auto fixedAPSize = static_cast<size_t>(sr * maxTankAPDelayMs / 1000.0f) + 16;
            tank[b].fixedAP.buffer.assign(fixedAPSize, 0.0f);
            tank[b].fixedAP.writePos = 0;

            auto delay2Size = static_cast<size_t>(sr * maxTankDelayMs / 1000.0f) + 16;
            tank[b].delay2.buffer.assign(delay2Size, 0.0f);
            tank[b].delay2.writePos = 0;

            tank[b].lpState = 0.0f;
            tank[b].hpState = 0.0f;
            tank[b].colorLPState = 0.0f;
            tank[b].colorShelfState = 0.0f;
        }

        lfoPhase[0] = 0.0f;
        lfoPhase[1] = 0.0f;

        // Pink noise generator state
        pinkB0 = pinkB1 = pinkB2 = pinkB3 = pinkB4 = pinkB5 = pinkB6 = 0.0f;
        noiseRng.setSeed(kNoiseRandomSeed);

        // Output post-EQ filter states
        hiCutStateL = hiCutStateR = 0.0f;
        loCutStateL = loCutStateR = 0.0f;

        applyModeConfig(currentMode);
    }

    void reset() {
        noiseRng.setSeed(kNoiseRandomSeed);
        for (auto& ap : inputAP) {
            std::fill(ap.buffer.begin(), ap.buffer.end(), 0.0f);
            ap.writePos = 0;
        }
        for (auto& branch : tank) {
            std::fill(branch.modAP.buffer.begin(), branch.modAP.buffer.end(), 0.0f);
            branch.modAP.writePos = 0;
            std::fill(branch.delay1.buffer.begin(), branch.delay1.buffer.end(), 0.0f);
            branch.delay1.writePos = 0;
            std::fill(branch.fixedAP.buffer.begin(), branch.fixedAP.buffer.end(), 0.0f);
            branch.fixedAP.writePos = 0;
            std::fill(branch.delay2.buffer.begin(), branch.delay2.buffer.end(), 0.0f);
            branch.delay2.writePos = 0;
            branch.lpState = 0.0f;
            branch.hpState = 0.0f;
            branch.colorLPState = 0.0f;
            branch.colorShelfState = 0.0f;
        }
        std::fill(preDelayBuffer.begin(), preDelayBuffer.end(), 0.0f);
        preDelayWritePos = 0;
        lfoPhase[0] = lfoPhase[1] = 0.0f;
        inputHPState = inputLPState = 0.0f;
        hiCutStateL = hiCutStateR = 0.0f;
        loCutStateL = loCutStateR = 0.0f;
        pinkB0 = pinkB1 = pinkB2 = pinkB3 = pinkB4 = pinkB5 = pinkB6 = 0.0f;
    }

    // --- Parameter setters ---
    void setMix(float v) { targetMix = clamp01(v); }
    void setPreDelay(float ms) { targetPreDelayMs = std::max(0.0f, std::min(500.0f, ms)); }
    void setDecay(float seconds) { targetDecaySeconds = std::max(0.2f, std::min(70.0f, seconds)); }
    void setSize(float v) { targetSize = clamp01(v); }
    void setAttack(float v) { targetAttack = clamp01(v); }
    void setEarlyDiff(float v) { targetEarlyDiff = clamp01(v); }
    void setLateDiff(float v) { targetLateDiff = clamp01(v); }
    void setModRate(float v) { targetModRate = clamp01(v); }
    void setModDepth(float v) { targetModDepth = clamp01(v); }
    void setHiDamp(float hz) { targetHiDampHz = std::max(200.0f, std::min(20000.0f, hz)); }
    void setHiShelf(float v) { targetHiShelf = clamp01(v); }
    void setBassFreq(float hz) { targetBassFreqHz = std::max(50.0f, std::min(1000.0f, hz)); }
    void setBassMult(float v) { targetBassMult = std::max(0.25f, std::min(4.0f, v)); }
    void setHiCut(float hz) { targetHiCutHz = std::max(200.0f, std::min(20000.0f, hz)); }
    void setLoCut(float hz) { targetLoCutHz = std::max(20.0f, std::min(2000.0f, hz)); }

    void setMode(int m) {
        auto newMode = static_cast<Mode>(std::max(0, std::min(static_cast<int>(NumModes) - 1, m)));
        if (newMode != currentMode) {
            currentMode = newMode;
            applyModeConfig(currentMode);
        }
    }

    void setColor(int c) {
        currentColor = static_cast<Color>(std::max(0, std::min(static_cast<int>(NumColors) - 1, c)));
    }

    // --- Main process ---
    int coefTick = 0;
    void process(float inL, float inR, float& outL, float& outR) {
        coefTick = (coefTick + 1) & 15;
        // Smooth parameters
        smoothParam(currentMix, targetMix);
        smoothParam(currentPreDelayMs, targetPreDelayMs, 0.999f);
        smoothParam(currentDecaySeconds, targetDecaySeconds, 0.999f);
        smoothParam(currentSize, targetSize, 0.999f);
        smoothParam(currentAttack, targetAttack);
        smoothParam(currentEarlyDiff, targetEarlyDiff);
        smoothParam(currentLateDiff, targetLateDiff);
        smoothParam(currentModRate, targetModRate);
        smoothParam(currentModDepth, targetModDepth);
        smoothParam(currentHiDampHz, targetHiDampHz, 0.999f);
        smoothParam(currentHiShelf, targetHiShelf);
        smoothParam(currentBassFreqHz, targetBassFreqHz, 0.999f);
        smoothParam(currentBassMult, targetBassMult);
        smoothParam(currentHiCutHz, targetHiCutHz, 0.999f);
        smoothParam(currentLoCutHz, targetLoCutHz, 0.999f);

        // True bypass at zero mix
        if (currentMix < 0.0001f) {
            outL = inL;
            outR = inR;
            return;
        }

        // Input sum to mono
        float monoIn = (inL + inR) * 0.5f;

        // --- Pre-delay ---
        int preDelaySamples = static_cast<int>(currentPreDelayMs * static_cast<float>(sampleRate) / 1000.0f);
        preDelaySamples = std::max(0, std::min(preDelaySamples, static_cast<int>(preDelayBuffer.size()) - 1));

        preDelayBuffer[static_cast<size_t>(preDelayWritePos)] = monoIn;
        int preDelayReadPos = preDelayWritePos - preDelaySamples;
        if (preDelayReadPos < 0) preDelayReadPos += static_cast<int>(preDelayBuffer.size());
        float preDelayed = preDelayBuffer[static_cast<size_t>(preDelayReadPos)];
        preDelayWritePos = (preDelayWritePos + 1) % static_cast<int>(preDelayBuffer.size());

        // --- Input filtering ---
        // Highpass: prevent low-frequency buildup in feedback loop
        inputHPState += onePole(memoInputHP, 100.0f) * (preDelayed - inputHPState);
        float inputFiltered = preDelayed - inputHPState;
        flushDenormal(inputHPState);

        // Lowpass: bandwidth limit to prevent HF aliasing in recirculation
        inputLPState += onePole(memoInputLP, 18000.0f) * (inputFiltered - inputLPState);
        inputFiltered = inputLPState;
        flushDenormal(inputLPState);

        // --- Input Diffusion ---
        float inputDiffCoeff1 = 0.5f + currentEarlyDiff * 0.3f;  // 0.5 to 0.8
        float inputDiffCoeff2 = 0.3f + currentEarlyDiff * 0.3f;  // 0.3 to 0.6

        float diffused = inputFiltered;
        // Scale input AP delay times by size
        float sizeScale = modeConfig.sizeScaleMin + currentSize * (modeConfig.sizeScaleMax - modeConfig.sizeScaleMin);

        for (int i = 0; i < 4; ++i) {
            float coeff = (i < 2) ? inputDiffCoeff1 : inputDiffCoeff2;
            int delaySamples = static_cast<int>(modeConfig.inputAPDelays[i] * static_cast<float>(sampleRate) / 1000.0f * sizeScale);
            delaySamples = std::max(1, std::min(delaySamples, static_cast<int>(inputAP[i].buffer.size()) - 1));
            diffused = processAllpass(inputAP[i], diffused, coeff, delaySamples);
        }

        // --- Attack control ---
        // Attack blends between early reflections (diffused input) and tank output
        float earlyLevel = 1.0f - currentAttack * 0.7f;
        float tankInputLevel = 0.3f + currentAttack * 0.7f;

        // For Nonlinear mode, Attack controls envelope shape (handled at output)
        if (currentMode == Nonlinear) {
            earlyLevel = 0.0f;
            tankInputLevel = 1.0f;
        }

        float tankInput = diffused * tankInputLevel;

        // --- Tank processing ---
        // Calculate decay feedback gain based on decay time and delay lengths
        float totalTankDelay = 0.0f;
        for (int i = 0; i < 4; ++i)
            totalTankDelay += modeConfig.tankDelays[i] * sizeScale;
        for (int i = 0; i < 4; ++i)
            totalTankDelay += modeConfig.tankAPDelays[i] * sizeScale;
        float totalTankDelaySec = totalTankDelay / 1000.0f;
        float loopsToDecay = currentDecaySeconds / std::max(0.001f, totalTankDelaySec);
        if (memoDecay.in < 0.0f || (coefTick == 0 && !juce::exactlyEqual(loopsToDecay, memoDecay.in))) {   // every 16 samples
            memoDecay.in = loopsToDecay;
            memoDecay.out = std::pow(0.001f, 1.0f / std::max(1.0f, loopsToDecay));
        }
        float decayGain = memoDecay.out;
        decayGain = std::min(decayGain, 0.9995f);

        // Damping filter coefficients
        float hiDampCoeff = onePole(memoHiDamp, currentHiDampHz);
        float hiShelfAmount = currentHiShelf;
        float bassHPCoeff = onePole(memoBass, currentBassFreqHz);

        // LFO modulation
        float modRateHz = 0.1f + currentModRate * 4.9f;  // 0.1 to 5.0 Hz
        float modDepthSamples = currentModDepth * 10.0f;  // 0 to 10 samples excursion

        // Advance LFOs
        double lfoInc0 = modRateHz / sampleRate;
        double lfoInc1 = modRateHz * 0.87f / sampleRate;  // Irrational ratio
        lfoPhase[0] += lfoInc0;
        if (lfoPhase[0] >= 1.0f) lfoPhase[0] -= 1.0f;
        lfoPhase[1] += lfoInc1;
        if (lfoPhase[1] >= 1.0f) lfoPhase[1] -= 1.0f;

        float lfo0 = std::sin(static_cast<float>(lfoPhase[0] * 2.0f * 3.14159265358979323846f));
        float lfo1 = std::sin(static_cast<float>(lfoPhase[1] * 2.0f * 3.14159265358979323846f));

        // Late diffusion coefficient
        float lateDiffCoeff = 0.3f + currentLateDiff * 0.45f;  // 0.3 to 0.75

        // Cross-coupled tank: Branch A gets input + feedback from Branch B, and vice versa
        float branchAIn = tankInput + tank[1].lastOutput * decayGain;
        float branchBIn = tankInput + tank[0].lastOutput * decayGain;

        // Process Branch A
        float branchAOut = processTankBranch(tank[0], branchAIn, lateDiffCoeff, sizeScale,
                                              lfo0, modDepthSamples,
                                              hiDampCoeff, hiShelfAmount, bassHPCoeff, currentBassMult, decayGain,
                                              0);

        // Process Branch B
        float branchBOut = processTankBranch(tank[1], branchBIn, lateDiffCoeff, sizeScale,
                                              lfo1, modDepthSamples,
                                              hiDampCoeff, hiShelfAmount, bassHPCoeff, currentBassMult, decayGain,
                                              1);

        // Store outputs for next iteration's cross-coupling
        tank[0].lastOutput = branchAOut;
        tank[1].lastOutput = branchBOut;

        // --- Output taps ---
        // Tap from multiple positions in the delay lines for stereo decorrelation
        float wetL = tapDelay(tank[0].delay1, 0.35f, sizeScale)
                   + tapDelay(tank[0].delay2, 0.55f, sizeScale)
                   - tapDelay(tank[1].fixedAP, 0.62f, sizeScale)
                   + tapDelay(tank[1].delay2, 0.38f, sizeScale);

        float wetR = tapDelay(tank[1].delay1, 0.35f, sizeScale)
                   + tapDelay(tank[1].delay2, 0.55f, sizeScale)
                   - tapDelay(tank[0].fixedAP, 0.62f, sizeScale)
                   + tapDelay(tank[0].delay2, 0.38f, sizeScale);

        wetL *= 0.3f * modeConfig.gainCompensation;
        wetR *= 0.3f * modeConfig.gainCompensation;

        // Add early reflections
        wetL += diffused * earlyLevel * 0.3f;
        wetR += diffused * earlyLevel * 0.3f;

        // Nonlinear mode: apply envelope shaping
        if (currentMode == Nonlinear) {
            applyNonlinearEnvelope(wetL, wetR, monoIn);
        }

        // --- Post-EQ ---
        float hiCutCoeff = onePole(memoHiCut, currentHiCutHz);
        float loCutCoeff = onePole(memoLoCut, currentLoCutHz);

        // Hi cut (lowpass)
        hiCutStateL += hiCutCoeff * (wetL - hiCutStateL);
        wetL = hiCutStateL;
        hiCutStateR += hiCutCoeff * (wetR - hiCutStateR);
        wetR = hiCutStateR;

        // Lo cut (highpass)
        loCutStateL += loCutCoeff * (wetL - loCutStateL);
        wetL -= loCutStateL;
        loCutStateR += loCutCoeff * (wetR - loCutStateR);
        wetR -= loCutStateR;

        // Flush denormals
        flushDenormal(hiCutStateL);
        flushDenormal(hiCutStateR);
        flushDenormal(loCutStateL);
        flushDenormal(loCutStateR);

        // --- Dry/Wet mix ---
        outL = inL * (1.0f - currentMix) + wetL * currentMix;
        outR = inR * (1.0f - currentMix) + wetR * currentMix;
    }

private:
    // --- Internal structures ---
    struct DelayLine {
        std::vector<float> buffer;
        int writePos = 0;
    };

    struct AllpassStage {
        std::vector<float> buffer;
        int writePos = 0;
    };

    struct TankBranch {
        AllpassStage modAP;       // Modulated allpass
        DelayLine delay1;          // First delay line
        AllpassStage fixedAP;     // Fixed allpass
        DelayLine delay2;          // Second delay line

        float lpState = 0.0f;     // Hi-frequency damping LP
        float hpState = 0.0f;     // Low-frequency damping HP

        float colorLPState = 0.0f;
        float colorShelfState = 0.0f;

        float lastOutput = 0.0f;  // For cross-coupling
    };

    struct ModeConfig {
        float inputAPDelays[4];    // Input allpass delay times (ms)
        float tankAPDelays[4];     // Tank allpass delay times (ms) [modAP_A, fixedAP_A, modAP_B, fixedAP_B]
        float tankDelays[4];       // Tank delay line times (ms) [delay1_A, delay2_A, delay1_B, delay2_B]
        float sizeScaleMin;        // Size parameter scales delays: min
        float sizeScaleMax;        // Size parameter scales delays: max
        float gainCompensation;    // Output gain factor to normalize levels across modes
    };

    // --- Mode configurations ---
    static BBI void modeAt(int m, ModeConfig& c) { volatile float* f = (volatile float*) &c;
        asm volatile("" : "+r"(m)); if (m == 0) { f[0] = 4.771f; f[1] = 3.595f; f[2] = 12.735f; f[3] = 9.307f; f[4] = 22.580f; f[5] = 13.530f; f[6] = 20.110f; f[7] = 11.840f; f[8] = 67.067f; f[9] = 89.244f; f[10] = 72.353f; f[11] = 96.831f; f[12] = 0.4f; f[13] = 1.6f; f[14] = 1.0f; }
        asm volatile("" : "+r"(m)); if (m == 1) { f[0] = 3.163f; f[1] = 2.437f; f[2] = 8.573f; f[3] = 6.271f; f[4] = 12.607f; f[5] = 7.443f; f[6] = 11.370f; f[7] = 6.897f; f[8] = 29.687f; f[9] = 37.133f; f[10] = 33.543f; f[11] = 41.123f; f[12] = 0.5f; f[13] = 1.3f; f[14] = 0.82f; }
        asm volatile("" : "+r"(m)); if (m == 2) { f[0] = 2.113f; f[1] = 1.627f; f[2] = 5.137f; f[3] = 3.881f; f[4] = 8.133f; f[5] = 5.007f; f[6] = 7.347f; f[7] = 4.613f; f[8] = 14.763f; f[9] = 19.543f; f[10] = 16.927f; f[11] = 22.123f; f[12] = 0.3f; f[13] = 1.0f; f[14] = 0.72f; }
        asm volatile("" : "+r"(m)); if (m == 3) { f[0] = 3.617f; f[1] = 2.753f; f[2] = 10.037f; f[3] = 7.533f; f[4] = 15.843f; f[5] = 9.667f; f[6] = 14.127f; f[7] = 8.573f; f[8] = 42.533f; f[9] = 56.543f; f[10] = 48.367f; f[11] = 62.747f; f[12] = 0.4f; f[13] = 1.4f; f[14] = 0.88f; }
        asm volatile("" : "+r"(m)); if (m == 4) { f[0] = 6.907f; f[1] = 5.353f; f[2] = 18.103f; f[3] = 13.373f; f[4] = 30.167f; f[5] = 18.773f; f[6] = 26.843f; f[7] = 16.367f; f[8] = 103.567f; f[9] = 142.343f; f[10] = 118.767f; f[11] = 156.107f; f[12] = 0.5f; f[13] = 2.0f; f[14] = 1.15f; }
        asm volatile("" : "+r"(m)); if (m == 5) { f[0] = 5.333f; f[1] = 4.107f; f[2] = 14.373f; f[3] = 10.567f; f[4] = 24.347f; f[5] = 14.933f; f[6] = 21.667f; f[7] = 13.107f; f[8] = 78.133f; f[9] = 104.567f; f[10] = 85.343f; f[11] = 112.747f; f[12] = 0.4f; f[13] = 1.8f; f[14] = 1.05f; }
        asm volatile("" : "+r"(m)); if (m == 6) { f[0] = 3.163f; f[1] = 2.437f; f[2] = 8.573f; f[3] = 6.271f; f[4] = 14.267f; f[5] = 8.567f; f[6] = 12.767f; f[7] = 7.733f; f[8] = 35.367f; f[9] = 47.133f; f[10] = 40.567f; f[11] = 53.747f; f[12] = 0.4f; f[13] = 1.2f; f[14] = 0.82f; }
        asm volatile("" : "+r"(m)); if (m == 7) { f[0] = 2.617f; f[1] = 2.013f; f[2] = 6.733f; f[3] = 4.967f; f[4] = 10.467f; f[5] = 6.367f; f[6] = 9.267f; f[7] = 5.767f; f[8] = 20.367f; f[9] = 27.133f; f[10] = 23.567f; f[11] = 30.747f; f[12] = 0.3f; f[13] = 1.1f; f[14] = 0.75f; }
    }

    // --- Allpass processing ---
    float processAllpass(AllpassStage& ap, float input, float coeff, int delaySamples) {
        int bufSize = static_cast<int>(ap.buffer.size());
        delaySamples = std::min(delaySamples, bufSize - 1);

        int readPos = ap.writePos - delaySamples;
        if (readPos < 0) readPos += bufSize;

        float delayed = ap.buffer[static_cast<size_t>(readPos)];
        float temp = input + delayed * coeff;
        ap.buffer[static_cast<size_t>(ap.writePos)] = temp;
        ap.writePos = (ap.writePos + 1) % bufSize;

        float output = delayed - temp * coeff;
        flushDenormal(output);
        return output;
    }

    // Modulated allpass with Hermite interpolation
    float processModulatedAllpass(AllpassStage& ap, float input, float coeff,
                                   int baseDelaySamples, float lfoVal, float modDepth) {
        int bufSize = static_cast<int>(ap.buffer.size());

        // Modulated read position (fractional)
        float readOffset = static_cast<float>(baseDelaySamples) + lfoVal * modDepth;
        readOffset = std::max(1.0f, std::min(readOffset, static_cast<float>(bufSize - 4)));

        float readPosF = static_cast<float>(ap.writePos) - readOffset;
        if (readPosF < 0.0f) readPosF += static_cast<float>(bufSize);

        // Hermite interpolation for smooth modulated reads
        float delayed = readHermiteCircular(ap.buffer.data(), bufSize, readPosF);

        float temp = input + delayed * coeff;
        ap.buffer[static_cast<size_t>(ap.writePos)] = temp;
        ap.writePos = (ap.writePos + 1) % bufSize;

        float output = delayed - temp * coeff;
        flushDenormal(output);
        return output;
    }

    // --- Delay line operations ---
    void writeDelay(DelayLine& dl, float sample) {
        dl.buffer[static_cast<size_t>(dl.writePos)] = sample;
        dl.writePos = (dl.writePos + 1) % static_cast<int>(dl.buffer.size());
    }

    float readDelay(DelayLine& dl, int delaySamples) {
        int bufSize = static_cast<int>(dl.buffer.size());
        delaySamples = std::min(delaySamples, bufSize - 1);
        int readPos = dl.writePos - delaySamples - 1;
        if (readPos < 0) readPos += bufSize;
        return dl.buffer[static_cast<size_t>(readPos)];
    }

    float tapDelay(DelayLine& dl, float fraction, float sizeScale) {
        int bufSize = static_cast<int>(dl.buffer.size());
        int totalUsed = std::max(1, static_cast<int>(static_cast<float>(bufSize) * sizeScale * 0.5f));
        totalUsed = std::min(totalUsed, bufSize - 1);
        int tapPos = static_cast<int>(static_cast<float>(totalUsed) * fraction);
        tapPos = std::max(1, std::min(tapPos, bufSize - 1));

        int readPos = dl.writePos - tapPos;
        if (readPos < 0) readPos += bufSize;
        return dl.buffer[static_cast<size_t>(readPos)];
    }

    // Overload for allpass stage taps
    float tapDelay(AllpassStage& ap, float fraction, float sizeScale) {
        int bufSize = static_cast<int>(ap.buffer.size());
        int totalUsed = std::max(1, static_cast<int>(static_cast<float>(bufSize) * sizeScale * 0.5f));
        totalUsed = std::min(totalUsed, bufSize - 1);
        int tapPos = static_cast<int>(static_cast<float>(totalUsed) * fraction);
        tapPos = std::max(1, std::min(tapPos, bufSize - 1));

        int readPos = ap.writePos - tapPos;
        if (readPos < 0) readPos += bufSize;
        return ap.buffer[static_cast<size_t>(readPos)];
    }

    // --- Tank branch processing ---
    float processTankBranch(TankBranch& branch, float input, float lateDiffCoeff, float sizeScale,
                            float lfoVal, float modDepth,
                            float hiDampCoeff, float hiShelfAmt, float bassHPCoeff, float bassMult,
                            float decayGain, int branchIdx) {
        // Modulated allpass
        int modAPDelay = static_cast<int>(modeConfig.tankAPDelays[branchIdx * 2] *
                                          static_cast<float>(sampleRate) / 1000.0f * sizeScale);
        modAPDelay = std::max(1, std::min(modAPDelay, static_cast<int>(branch.modAP.buffer.size()) - 4));

        float afterModAP = processModulatedAllpass(branch.modAP, input, lateDiffCoeff,
                                                    modAPDelay, lfoVal, modDepth);

        // Delay line 1
        int delay1Samples = static_cast<int>(modeConfig.tankDelays[branchIdx * 2] *
                                              static_cast<float>(sampleRate) / 1000.0f * sizeScale);
        delay1Samples = std::max(1, std::min(delay1Samples, static_cast<int>(branch.delay1.buffer.size()) - 1));

        writeDelay(branch.delay1, afterModAP);
        float afterDelay1 = readDelay(branch.delay1, delay1Samples);

        // Damping: Hi-frequency lowpass
        float dampTarget = afterDelay1;
        branch.lpState += hiDampCoeff * (dampTarget - branch.lpState);
        // Blend between damped and undamped based on hi shelf amount
        float afterDamp = dampTarget * (1.0f - hiShelfAmt) + branch.lpState * hiShelfAmt;

        // Damping: Bass frequency control
        branch.hpState += bassHPCoeff * (afterDamp - branch.hpState);
        float bassComponent = branch.hpState;
        float highComponent = afterDamp - bassComponent;
        // Bass mult scales the bass feedback gain
        if (memoBassDecay.in < 0.0f || (coefTick == 0 && (!juce::exactlyEqual(decayGain, memoBassDecay.in) || !juce::exactlyEqual(bassMult, memoBassDecay.in2)))) {
            memoBassDecay.in = decayGain;
            memoBassDecay.in2 = bassMult;
            memoBassDecay.out = std::pow(decayGain, 1.0f / std::max(0.25f, bassMult));
        }
        float bassDecayMod = memoBassDecay.out;
        float afterBassDamp = highComponent + bassComponent * (bassDecayMod / std::max(0.001f, decayGain));

        flushDenormal(branch.lpState);
        flushDenormal(branch.hpState);

        // Color processing (inside feedback loop)
        float afterColor = applyColor(branch, afterBassDamp);

        // Apply decay gain
        float afterDecay = afterColor * decayGain;

        // Fixed allpass
        int fixedAPDelay = static_cast<int>(modeConfig.tankAPDelays[branchIdx * 2 + 1] *
                                             static_cast<float>(sampleRate) / 1000.0f * sizeScale);
        fixedAPDelay = std::max(1, std::min(fixedAPDelay, static_cast<int>(branch.fixedAP.buffer.size()) - 1));

        float afterFixedAP = processAllpass(branch.fixedAP, afterDecay, lateDiffCoeff, fixedAPDelay);

        // Delay line 2
        int delay2Samples = static_cast<int>(modeConfig.tankDelays[branchIdx * 2 + 1] *
                                              static_cast<float>(sampleRate) / 1000.0f * sizeScale);
        delay2Samples = std::max(1, std::min(delay2Samples, static_cast<int>(branch.delay2.buffer.size()) - 1));

        writeDelay(branch.delay2, afterFixedAP);
        float afterDelay2 = readDelay(branch.delay2, delay2Samples);

        return afterDelay2;
    }

    // --- Color/era processing ---
    float applyColor(TankBranch& branch, float sample) {
        switch (currentColor) {
            case Vintage: {
                // 1970s: bandwidth limit to ~12kHz
                float vintageCoeff = onePole(memoVintage, 12000.0f);
                branch.colorLPState += vintageCoeff * (sample - branch.colorLPState);
                sample = branch.colorLPState;
                flushDenormal(branch.colorLPState);

                // Subtle bit reduction (14-bit equivalent — accumulates over loop iterations)
                float scale = 16384.0f;
                sample = std::round(sample * scale) / scale;

                // Pink noise floor
                sample += generatePinkNoise() * 0.000005f;
                break;
            }
            case Retro: {
                // 1980s: bandwidth to ~16kHz
                float retroCoeff = onePole(memoRetro, 16000.0f);
                branch.colorLPState += retroCoeff * (sample - branch.colorLPState);
                sample = branch.colorLPState;
                flushDenormal(branch.colorLPState);

                // Gentle tanh saturation (subtle per iteration, accumulates over loop)
                const float tanhOneOhFive = 0.78180636f;
                sample = std::tanh(sample * 1.05f) / tanhOneOhFive;

                // Subtle low-mid shelf warmth
                float shelfCoeff = onePole(memoShelf, 300.0f);
                branch.colorShelfState += shelfCoeff * (sample - branch.colorShelfState);
                sample = sample + branch.colorShelfState * 0.02f;
                flushDenormal(branch.colorShelfState);
                break;
            }
            case Modern:
            case NumColors:
            default:
                // Clean pass-through
                break;
        }
        return sample;
    }

    // --- Nonlinear envelope ---
    void applyNonlinearEnvelope(float& wetL, float& wetR, float /*dryMono*/) {
        // Attack parameter controls envelope shape:
        // 0.0 = truncated (hard gate), 0.5 = flat gate, 1.0 = reverse
        float envTime = 0.1f + currentSize * 0.9f;  // Size controls duration in Nonlinear mode
        float envSamples = envTime * static_cast<float>(sampleRate);

        // Simple gate envelope based on energy tracking
        nonlinEnvCounter++;
        float envPos = static_cast<float>(nonlinEnvCounter) / std::max(1.0f, envSamples);

        if (envPos > 1.0f) {
            // Past the envelope window
            float fadeout = std::max(0.0f, 1.0f - (envPos - 1.0f) * 10.0f);
            wetL *= fadeout;
            wetR *= fadeout;
        } else if (currentAttack > 0.5f) {
            // Reverse: ramp up
            float ramp = envPos;
            float reverseAmount = (currentAttack - 0.5f) * 2.0f;
            float envelope = 1.0f * (1.0f - reverseAmount) + ramp * reverseAmount;
            wetL *= envelope;
            wetR *= envelope;
        }
        // else: flat gate (no envelope shaping)

        // Reset counter when input energy is detected
        float energy = std::abs(wetL) + std::abs(wetR);
        if (energy > 0.01f && nonlinEnvCounter > static_cast<int>(envSamples * 0.5f)) {
            nonlinEnvCounter = 0;
        }
    }

    // --- Utilities ---
    static float clamp01(float v) { return std::max(0.0f, std::min(1.0f, v)); }

    static void flushDenormal(float& v) {
        if (std::abs(v) < 1e-15f) v = 0.0f;
    }

    void smoothParam(float& current, float target, float coeff = 0.995f) {
        current += (target - current) * (1.0f - coeff);
    }

    struct Memo { float in = -1.0f, in2 = -1.0f, out = 0.0f; };
    Memo memoInputHP, memoInputLP, memoHiDamp, memoBass, memoHiCut, memoLoCut, memoVintage, memoRetro, memoShelf;
    Memo memoDecay, memoBassDecay;

    float onePole(Memo& memo, float freqHz) {
        if (!juce::exactlyEqual(freqHz, memo.in)) {
            memo.in = freqHz;
            memo.out = calcOnePoleCoeff(freqHz);
        }
        return memo.out;
    }

    float calcOnePoleCoeff(float freqHz) const {
        // One-pole lowpass coefficient: coeff = 1 - e^(-2π * freq / sampleRate)
        float w = 2.0f * 3.14159265f * freqHz / static_cast<float>(sampleRate);
        return 1.0f - std::exp(-w);
    }

    float generatePinkNoise() {
        // Paul Kellet's pink noise algorithm
        float white = noiseRng.nextFloat() * 2.0f - 1.0f;
        pinkB0 = 0.99886f * pinkB0 + white * 0.0555179f;
        pinkB1 = 0.99332f * pinkB1 + white * 0.0750759f;
        pinkB2 = 0.96900f * pinkB2 + white * 0.1538520f;
        pinkB3 = 0.86650f * pinkB3 + white * 0.3104856f;
        pinkB4 = 0.55000f * pinkB4 + white * 0.5329522f;
        pinkB5 = -0.7616f * pinkB5 - white * 0.0168980f;
        float pink = pinkB0 + pinkB1 + pinkB2 + pinkB3 + pinkB4 + pinkB5 + pinkB6 + white * 0.5362f;
        pinkB6 = white * 0.115926f;
        return pink * 0.11f;  // Normalize
    }

    void applyModeConfig(Mode mode) {
        modeAt(static_cast<int>(mode), modeConfig);
    }

    // --- State ---
    double sampleRate = 44100.0f;

    // Pre-delay
    std::vector<float> preDelayBuffer;
    int preDelayWritePos = 0;

    // Input diffusion
    AllpassStage inputAP[4];

    // Tank branches
    TankBranch tank[2];

    // LFOs
    double lfoPhase[2] = {0.0f, 0.0f};

    // Current mode config
    ModeConfig modeConfig;
    Mode currentMode = Hall;
    Color currentColor = Modern;

    // Nonlinear envelope state
    int nonlinEnvCounter = 0;

    // Pink noise state
    float pinkB0 = 0.0f, pinkB1 = 0.0f, pinkB2 = 0.0f, pinkB3 = 0.0f;
    float pinkB4 = 0.0f, pinkB5 = 0.0f, pinkB6 = 0.0f;

    // Per-instance RNG for the pink-noise generator - fixed-seeded and
    // reseeded in prepare()/reset() so renders are deterministic. Replaces
    // the previous bare rand()/RAND_MAX (process-global, non-reproducible
    // and not thread-safe).
    juce::Random noiseRng { kNoiseRandomSeed };

    // Input filter states
    float inputHPState = 0.0f;
    float inputLPState = 0.0f;

    // Post-EQ filter states
    float hiCutStateL = 0.0f, hiCutStateR = 0.0f;
    float loCutStateL = 0.0f, loCutStateR = 0.0f;

    // Smoothed parameters (current values)
    float currentMix = 0.3f;
    float currentPreDelayMs = 0.0f;
    float currentDecaySeconds = 2.0f;
    float currentSize = 0.5f;
    float currentAttack = 0.5f;
    float currentEarlyDiff = 0.7f;
    float currentLateDiff = 0.8f;
    float currentModRate = 0.3f;
    float currentModDepth = 0.4f;
    float currentHiDampHz = 8000.0f;
    float currentHiShelf = 0.5f;
    float currentBassFreqHz = 200.0f;
    float currentBassMult = 1.0f;
    float currentHiCutHz = 16000.0f;
    float currentLoCutHz = 20.0f;

    // Target parameters (from setters)
    float targetMix = 0.3f;
    float targetPreDelayMs = 0.0f;
    float targetDecaySeconds = 2.0f;
    float targetSize = 0.5f;
    float targetAttack = 0.5f;
    float targetEarlyDiff = 0.7f;
    float targetLateDiff = 0.8f;
    float targetModRate = 0.3f;
    float targetModDepth = 0.4f;
    float targetHiDampHz = 8000.0f;
    float targetHiShelf = 0.5f;
    float targetBassFreqHz = 200.0f;
    float targetBassMult = 1.0f;
    float targetHiCutHz = 16000.0f;
    float targetLoCutHz = 20.0f;
};

} // namespace Tweakbench
