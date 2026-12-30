// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cmath>
#include <vector>
#include <juce_audio_basics/juce_audio_basics.h>
#include "DSP/Utilities/TBDeterministicRandom.h"

class PicklerEngine
{
public:
    void prepare(double newSampleRate, float initialBrine)
    {
        sampleRate = newSampleRate > 0.0f ? newSampleRate : 44100.0f;
        const auto size = static_cast<size_t>(std::ceil(sampleRate * 0.05f)) + 8U;
        lineL.assign(size, 0.0f);
        lineR.assign(size, 0.0f);
        smoothedBrine.reset(sampleRate, 0.05f);
        smoothedBrine.setCurrentAndTargetValue(initialBrine);
        hissFall = coefficient(1.2f);
        hissRise = coefficient(0.02f);
        dropMove = coefficient(0.012f);
        driftMove = coefficient(0.35f);
        bumpCoeff = onePole(95.0f);
        hissHighPass = onePole(900.0f);
        clear();
    }

    void releaseResources() { clear(); }

    /** brine 0..1 (the parameter / 100). */
    void process(float* left, float* right, int numSamples, float targetBrine)
    {
        smoothedBrine.setTargetValue(targetBrine);
        if (targetBrine < 0.001f && !smoothedBrine.isSmoothing())
        {
            if (!idle)
                clear();
            return;
        }
        if (lineL.empty())
            return;
        idle = false;

        const int size = static_cast<int>(lineL.size());
        const auto rate = static_cast<float>(sampleRate);
        for (int i = 0; i < numSamples; ++i)
        {
            const float brine = smoothedBrine.getNextValue();
            const float dryL = left[i], dryR = right[i];

            // ---- Transport: wow, flutter and a slow wander ------------------
            wowPhase = wrap(wowPhase + 0.55f / sampleRate);
            flutterPhase = wrap(flutterPhase + 6.7f / sampleRate);
            if (--driftCountdown <= 0)
            {
                driftCountdown = static_cast<int>(0.4f * sampleRate);
                driftTarget = random.nextUnitFloat();
            }
            driftMid += (driftTarget - driftMid) * driftMove;
            drift += (driftMid - drift) * driftMove;

            const float wobble = smooth((brine - 0.08f) / 0.92f);
            const auto wow = 0.5f + 0.5f * static_cast<float>(std::sin(kTwoPi * wowPhase));
            const auto flutter = 0.5f + 0.5f * static_cast<float>(std::sin(kTwoPi * flutterPhase));
            const float delay = wobble * rate * (0.0085f * wow + 0.00032f * flutter + 0.012f * drift);

            lineL[static_cast<size_t>(writePos)] = dryL;
            lineR[static_cast<size_t>(writePos)] = dryR;
            float l = read(lineL, delay), r = read(lineR, delay);
            if (++writePos >= size)
                writePos = 0;

            // ---- Oxide: saturation, head bump, top-end loss -----------------
            const float drive = 1.0f + 3.2f * brine;
            const float level = 1.0f / (1.0f + 0.55f * (drive - 1.0f));
            l = std::tanh(l * drive) * level;
            r = std::tanh(r * drive) * level;

            bumpL += (l - bumpL) * bumpCoeff;
            bumpR += (r - bumpR) * bumpCoeff;
            l += bumpL * 0.35f * brine;
            r += bumpR * 0.35f * brine;

            // ---- Shedding: dropouts from half way ---------------------------
            const float shed = smooth((brine - 0.45f) / 0.55f);
            if (--dropCountdown <= 0)
            {
                if (dropping)
                {
                    dropping = false;
                    dropCountdown = static_cast<int>(rate * (0.25f + 1.5f * random.nextUnitFloat()));
                    dropTarget = 0.0f;
                }
                else
                {
                    dropping = true;
                    dropCountdown = static_cast<int>(rate * (0.04f + 0.13f * random.nextUnitFloat()));
                    dropTarget = 0.45f + 0.5f * random.nextUnitFloat();
                }
            }
            drop += (dropTarget - drop) * dropMove;
            const float lost = drop * shed;

            // The top goes first: 17 kHz new, 2.6 kHz fully pickled, less in a dropout.
            if (toneCountdown-- <= 0)
            {
                toneCountdown = 15;
                toneCoeff = onePole(static_cast<double>(17000.0f * std::exp2(-2.7f * brine - 1.6f * lost)));
            }
            toneL += (l - toneL) * toneCoeff;
            toneR += (r - toneR) * toneCoeff;
            tone2L += (toneL - tone2L) * toneCoeff;
            tone2R += (toneR - tone2R) * toneCoeff;
            const float keep = 1.0f - 0.85f * lost;
            l = tone2L * keep;
            r = tone2R * keep;

            // ---- Hiss, only while there is something under it ---------------
            const float heard = std::min(1.0f, 6.0f * std::max(std::abs(dryL), std::abs(dryR)));
            follow += (heard - follow) * (heard > follow ? hissRise : hissFall);
            const float hiss = follow * 0.022f * brine * brine;
            l += hiss * hissSample(hissLowL);
            r += hiss * hissSample(hissLowR);

            const float wet = smooth(brine / 0.04f);
            left[i] = dryL + (l - dryL) * wet;
            if (right != left)
                right[i] = dryR + (r - dryR) * wet;
        }
    }

private:
    static constexpr double kTwoPi = 6.283185307179586f;

    void clear()
    {
        std::fill(lineL.begin(), lineL.end(), 0.0f);
        std::fill(lineR.begin(), lineR.end(), 0.0f);
        random = Tweakbench::TBDeterministicRandom(kSeed);
        writePos = 0;
        wowPhase = flutterPhase = 0.0f;
        driftCountdown = toneCountdown = 0;
        dropCountdown = static_cast<int>(0.6f * sampleRate);
        dropping = false;
        drift = driftMid = driftTarget = 0.0f;
        drop = dropTarget = follow = 0.0f;
        toneL = toneR = tone2L = tone2R = bumpL = bumpR = hissLowL = hissLowR = 0.0f;
        idle = true;
    }

    static double wrap(double phase) noexcept { return phase >= 1.0f ? phase - 1.0f : phase; }

    static float smooth(float x) noexcept
    {
        x = std::clamp(x, 0.0f, 1.0f);
        return x * x * (3.0f - 2.0f * x);
    }

    float coefficient(double seconds) const noexcept
    {
        return static_cast<float>(1.0f - std::exp(-1.0f / (seconds * sampleRate)));
    }

    float onePole(double hz) const noexcept
    {
        return static_cast<float>(1.0f - std::exp(-kTwoPi * std::min(hz, sampleRate * 0.45f) / sampleRate));
    }

    float hissSample(float& low) noexcept
    {
        const float white = random.nextUnitFloat() * 2.0f - 1.0f;
        low += (white - low) * hissHighPass;
        return white - low;
    }

    /** `delay` samples behind the sample just written; 0 is that sample. */
    float read(const std::vector<float>& line, float delay) const noexcept
    {
        const int size = static_cast<int>(line.size());
        const float clamped = std::clamp(delay, 0.0f, static_cast<float>(size - 3));
        const int whole = static_cast<int>(clamped);
        const float frac = clamped - static_cast<float>(whole);
        const int i0 = (writePos - whole + size) % size;
        const int i1 = (i0 - 1 + size) % size;
        return line[static_cast<size_t>(i0)] + (line[static_cast<size_t>(i1)] - line[static_cast<size_t>(i0)]) * frac;
    }

    static constexpr std::uint64_t kSeed = 0x9B12E5ULL;   // same tape every time

    double sampleRate = 44100.0f;
    std::vector<float> lineL, lineR;
    int writePos = 0;
    Tweakbench::TBDeterministicRandom random { kSeed };
    double wowPhase = 0.0f, flutterPhase = 0.0f;
    int driftCountdown = 0, dropCountdown = 0, toneCountdown = 0;
    bool dropping = false;
    float drift = 0.0f, driftMid = 0.0f, driftTarget = 0.0f;
    float drop = 0.0f, dropTarget = 0.0f, follow = 0.0f;
    float hissFall = 0.0f, hissRise = 0.0f, dropMove = 0.0f, driftMove = 0.0f, bumpCoeff = 0.0f, hissHighPass = 0.0f;
    float toneCoeff = 1.0f;
    float toneL = 0.0f, toneR = 0.0f, tone2L = 0.0f, tone2R = 0.0f, bumpL = 0.0f, bumpR = 0.0f;
    float hissLowL = 0.0f, hissLowR = 0.0f;
    juce::SmoothedValue<float> smoothedBrine;
    bool idle = true;
};
