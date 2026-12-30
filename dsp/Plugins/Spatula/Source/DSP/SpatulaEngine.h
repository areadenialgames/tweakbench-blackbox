// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>
#include <juce_audio_basics/juce_audio_basics.h>

class SpatulaEngine
{
public:
    struct Position
    {
        bool isPlaying = false;
        double bpm = 120.0f;
        bool hasPpq = false;
        double ppq = 0.0f;
    };

    void prepare(double newSampleRate, float initialFlip)
    {
        sampleRate = newSampleRate > 0.0f ? newSampleRate : 44100.0f;
        // A beat at the slowest tempo, read back over twice its length, plus the
        // cross-fade.
        const auto size = static_cast<size_t>(std::ceil(sampleRate * (2.0f * 60.0f / kMinBpm + 0.1f)));
        lineL.assign(size, 0.0f);
        lineR.assign(size, 0.0f);
        smoothedFlip.reset(sampleRate, 0.03f);
        smoothedFlip.setCurrentAndTargetValue(initialFlip);
        fadeSamples = std::max(16, static_cast<int>(0.012f * sampleRate));
        lowPassCoeff = onePole(5200.0f);
        highPassCoeff = onePole(140.0f);
        clear();
    }

    void releaseResources() { clear(); }

    /** flip 0..1 (the parameter / 100). */
    void process(float* left, float* right, int numSamples, float targetFlip, const Position& position)
    {
        smoothedFlip.setTargetValue(targetFlip);
        if (targetFlip < 0.001f && !smoothedFlip.isSmoothing())
        {
            if (!idle)
                clear();
            return;
        }
        if (lineL.empty())
            return;
        idle = false;

        const double bpm = std::isfinite(position.bpm) ? std::clamp(position.bpm, kMinBpm, 999.0f) : 120.0f;
        const double beatsPerSample = bpm / (60.0f * sampleRate);
        if (position.isPlaying && position.hasPpq && std::isfinite(position.ppq))
            beat = position.ppq;

        const double echoTarget = 0.75f / beatsPerSample;
        if (echoSamples < 0.0f)
            echoSamples = echoTarget;

        const int size = static_cast<int>(lineL.size());
        for (int i = 0; i < numSamples; ++i)
        {
            const float flip = smoothedFlip.getNextValue();

            // A new beat (or a jump on the timeline): turn the last one over.
            // The tiny nudge keeps rounding from putting a beat one sample late.
            const auto beatIndex = static_cast<std::int64_t>(std::floor(beat + 1.0e-7f));
            if (beatIndex != currentBeat)
            {
                currentBeat = beatIndex;
                previous = current;
                current.origin = writePos;
                current.played = 0;
                fade = 0;
            }
            beat += beatsPerSample;

            float reverseL = 0.0f, reverseR = 0.0f;
            const float in = std::min(1.0f, static_cast<float>(fade) / static_cast<float>(fadeSamples));
            readReverse(current, in, reverseL, reverseR);
            if (fade < fadeSamples)
            {
                readReverse(previous, 1.0f - in, reverseL, reverseR);
                ++fade;
            }

            echoSamples += (echoTarget - echoSamples) * 0.0005f;
            const float echoL = read(lineL, echoSamples);
            const float echoR = read(lineR, echoSamples);

            const float echoGain = 0.55f * smooth(flip / 0.25f) * (1.0f - smooth((flip - 0.3f) / 0.4f));
            const float reverseGain = 1.05f * smooth((flip - 0.12f) / 0.55f);
            const float dryGain = 1.0f - smooth((flip - 0.5f) / 0.5f);

            const float wetL = echoL * echoGain + reverseL * reverseGain;
            const float wetR = echoR * echoGain + reverseR * reverseGain;

            // Repeats darken and thin a little each time round.
            const float feedback = 0.25f + 0.25f * flip;
            lineL[static_cast<size_t>(writePos)] = left[i] + colour(wetL, lowL, highL) * feedback;
            lineR[static_cast<size_t>(writePos)] = right[i] + colour(wetR, lowR, highR) * feedback;
            if (++writePos >= size)
                writePos = 0;

            left[i] = left[i] * dryGain + wetL;
            right[i] = right[i] * dryGain + wetR;
        }
    }

private:
    static constexpr double kMinBpm = 70.0f;

    /** One flipped beat: reads backwards from `origin`. */
    struct Head
    {
        int origin = 0;
        int played = -1;   // -1 = nothing to play yet
    };

    void clear()
    {
        std::fill(lineL.begin(), lineL.end(), 0.0f);
        std::fill(lineR.begin(), lineR.end(), 0.0f);
        writePos = 0;
        beat = 0.0f;
        currentBeat = std::numeric_limits<std::int64_t>::min();
        current = {};
        previous = {};
        fade = fadeSamples;
        echoSamples = -1.0f;
        lowL = lowR = highL = highR = 0.0f;
        idle = true;
    }

    static float smooth(float x) noexcept
    {
        x = std::clamp(x, 0.0f, 1.0f);
        return x * x * (3.0f - 2.0f * x);
    }

    float onePole(double hz) const noexcept
    {
        return static_cast<float>(1.0f - std::exp(-6.283185307179586f * std::min(hz, sampleRate * 0.45f) / sampleRate));
    }

    float colour(float x, float& low, float& high) const noexcept
    {
        low += (x - low) * lowPassCoeff;
        high += (low - high) * highPassCoeff;
        return std::tanh(low - high);
    }

    void readReverse(Head& head, float gain, float& outL, float& outR) noexcept
    {
        const int size = static_cast<int>(lineL.size());
        if (head.played < 0)
            return;
        // Past the oldest sample still in the line the head just stops.
        if (2 * head.played + 2 < size)
        {
            int index = head.origin - 1 - head.played;
            if (index < 0)
                index += size;
            outL += lineL[static_cast<size_t>(index)] * gain;
            outR += lineR[static_cast<size_t>(index)] * gain;
        }
        ++head.played;
    }

    float read(const std::vector<float>& line, double delay) const noexcept
    {
        const int size = static_cast<int>(line.size());
        double pos = static_cast<double>(writePos) - std::clamp(delay, 1.0f, static_cast<double>(size) - 2.0f);
        if (pos < 0.0f)
            pos += static_cast<double>(size);
        const int i0 = static_cast<int>(pos) % size;
        const int i1 = (i0 + 1) % size;
        const auto frac = static_cast<float>(pos - std::floor(pos));
        return line[static_cast<size_t>(i0)] + (line[static_cast<size_t>(i1)] - line[static_cast<size_t>(i0)]) * frac;
    }

    double sampleRate = 44100.0f;
    std::vector<float> lineL, lineR;
    int writePos = 0;
    double beat = 0.0f;
    std::int64_t currentBeat = std::numeric_limits<std::int64_t>::min();
    Head current, previous;
    int fade = 0;
    int fadeSamples = 512;
    double echoSamples = -1.0f;
    float lowPassCoeff = 0.5f, highPassCoeff = 0.02f;
    float lowL = 0.0f, lowR = 0.0f, highL = 0.0f, highR = 0.0f;
    juce::SmoothedValue<float> smoothedFlip;
    bool idle = true;
};
