// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include <juce_audio_basics/juce_audio_basics.h>

class CorkscrewEngine
{
public:
    struct Position
    {
        bool isPlaying = false;
        double bpm = 120.0f;
        bool hasPpq = false;
        double ppq = 0.0f;
    };

    void prepare(double newSampleRate, float initialTwist)
    {
        sampleRate = newSampleRate > 0.0f ? newSampleRate : 44100.0f;
        const auto size = static_cast<size_t>(std::ceil(sampleRate * (kEchoBeats * 60.0f / kMinBpm + 0.1f)));
        lineL.assign(size, 0.0f);
        lineR.assign(size, 0.0f);
        smoothedTwist.reset(sampleRate, 0.03f);
        smoothedTwist.setCurrentAndTargetValue(initialTwist);
        lowPassCoeff = onePole(6500.0f);
        highPassCoeff = onePole(160.0f);
        glide = 1.0f - std::exp(-1.0f / (0.08f * sampleRate));
        clear();
    }

    void releaseResources() { clear(); }

    /** twist 0..1 (the parameter / 100). */
    void process(float* left, float* right, int numSamples, float targetTwist, const Position& position)
    {
        smoothedTwist.setTargetValue(targetTwist);
        if (targetTwist < 0.001f && !smoothedTwist.isSmoothing())
        {
            if (!idle)
                clear();
            return;
        }
        if (lineL.empty())
            return;
        idle = false;

        const double bpm = std::isfinite(position.bpm) ? std::clamp(position.bpm, kMinBpm, 999.0f) : 120.0f;
        const double echoTarget = kEchoBeats * 60.0f / bpm * sampleRate;
        if (echoSamples < 0.0f)
            echoSamples = echoTarget;

        const int size = static_cast<int>(lineL.size());
        for (int i = 0; i < numSamples; ++i)
        {
            const float twist = smoothedTwist.getNextValue();
            echoSamples += (echoTarget - echoSamples) * glide;

            float echoL = read(lineL, echoSamples);
            float echoR = read(lineR, echoSamples);

            // 0.4 Hz (a slow phasing drift) to 45 Hz (each repeat a new pitch).
            const double shiftHz = 0.4f * std::pow(112.0f, static_cast<double>(twist));
            phase += shiftHz / sampleRate;
            phase -= std::floor(phase);
            const auto c = static_cast<float>(std::cos(kTwoPi * phase));
            const auto s = static_cast<float>(std::sin(kTwoPi * phase));
            float inPhase = 0.0f, quadrature = 0.0f;
            hilbert[0].process(echoL, inPhase, quadrature);
            echoL = inPhase * c + quadrature * s;     // up
            hilbert[1].process(echoR, inPhase, quadrature);
            echoR = inPhase * c - quadrature * s;     // down

            echoL = colour(echoL, lowL, highL);
            echoR = colour(echoR, lowR, highR);

            const float feedback = 0.25f + 0.62f * smooth(twist);
            lineL[static_cast<size_t>(writePos)] = left[i] + echoL * feedback;
            lineR[static_cast<size_t>(writePos)] = right[i] + echoR * feedback;
            if (++writePos >= size)
                writePos = 0;

            const float wet = 0.85f * smooth(twist / 0.6f);
            const float dry = 1.0f - 0.35f * smooth((twist - 0.6f) / 0.4f);
            const float outL = left[i] * dry + echoL * wet;
            const float outR = right[i] * dry + echoR * wet;
            if (right == left)
                left[i] = 0.5f * (outL + outR);
            else
            {
                left[i] = outL;
                right[i] = outR;
            }
        }
    }

private:
    static constexpr double kMinBpm = 60.0f;
    static constexpr double kEchoBeats = 0.75f;
    static constexpr double kTwoPi = 6.283185307179586f;

    /** 90-degree phase-difference all-pass pair (Olli Niemitalo's
        coefficients), the one in Pollen's Freq Shift echo. */
    struct Hilbert
    {
        std::array<float, 4> x1 {}, x2 {}, y1 {}, y2 {};
        std::array<float, 4> u1 {}, u2 {}, v1 {}, v2 {};
        float delayedB = 0.0f;

        void process(float x, float& i, float& q) noexcept
        {
            struct a_table { static constexpr size_t size() { return 4; } constexpr float operator[](size_t i) const { return i == 0 ? float(0.6923878f) : i == 1 ? float(0.9360654322959f) : i == 2 ? float(0.9882295226860f) : float(0.9987488452737f); } }; static constexpr a_table a {};
            struct b_table { static constexpr size_t size() { return 4; } constexpr float operator[](size_t i) const { return i == 0 ? float(0.4021921162426f) : i == 1 ? float(0.8561710882420f) : i == 2 ? float(0.9722909545651f) : float(0.9952884791278f); } }; static constexpr b_table b {};
            i = chain(a, x1, x2, y1, y2, x);
            q = delayedB;
            delayedB = chain(b, u1, u2, v1, v2, x);
        }

        template <class K> static __attribute__((always_inline)) inline float chain(const K& k, std::array<float, 4>& in1, std::array<float, 4>& in2,
                           std::array<float, 4>& out1, std::array<float, 4>& out2, float x) noexcept
        {
            for (size_t n = 0; n < 4; ++n)
            {
                const float y = k[n] * k[n] * (x + out2[n]) - in2[n];
                in2[n] = in1[n]; in1[n] = x;
                out2[n] = out1[n]; out1[n] = y;
                x = y;
            }
            return x;
        }
    };

    void clear()
    {
        std::fill(lineL.begin(), lineL.end(), 0.0f);
        std::fill(lineR.begin(), lineR.end(), 0.0f);
        writePos = 0;
        echoSamples = -1.0f;
        phase = 0.0f;
        hilbert = {};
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
        return static_cast<float>(1.0f - std::exp(-kTwoPi * std::min(hz, sampleRate * 0.45f) / sampleRate));
    }

    float colour(float x, float& low, float& high) const noexcept
    {
        low += (x - low) * lowPassCoeff;
        high += (low - high) * highPassCoeff;
        return std::tanh(low - high);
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
    double echoSamples = -1.0f;
    double glide = 0.001f;
    double phase = 0.0f;
    std::array<Hilbert, 2> hilbert {};
    float lowPassCoeff = 0.5f, highPassCoeff = 0.02f;
    float lowL = 0.0f, lowR = 0.0f, highL = 0.0f, highR = 0.0f;
    juce::SmoothedValue<float> smoothedTwist;
    bool idle = true;
};
