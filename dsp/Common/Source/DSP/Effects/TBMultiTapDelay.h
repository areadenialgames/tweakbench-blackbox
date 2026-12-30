// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace Tweakbench
{

/**
 * TBMultiTapDelay - a stereo tap-sequence delay: up to eight taps spread over
 * one sequence, which then repeats through the feedback path.
 *
 * The sequence is Time x Taps long. Tap i sits at
 *     length * warp((i + 1) / taps)
 * where the warp (SPACING) pushes the taps toward the start or the end of the
 * sequence while the last tap stays put, so the loop length never changes.
 * RAMP slopes the tap levels (positive fades the sequence out, negative fades
 * it in), SCATTER pans each tap to its own place, and REVERSE plays chosen
 * taps backwards through two cross-faded reverse heads.
 *
 * Feedback is taken at the sequence length and runs through HP/LP filters,
 * an "analog" soft saturator, a crossfeed and a caller-supplied insert (a
 * pitch shifter, a filter, anything) before it is written back. The insert is
 * a template functor so it costs nothing when it is a no-op.
 *
 * Mid/side mode runs the lines on M and S instead of L and R, so scatter
 * spreads taps between centre and sides rather than left and right.
 */
class TBMultiTapDelay
{
public:
    static constexpr int maxTaps = 8;

    enum class ReverseMode { off = 0, oddTaps, allTaps };

    void prepare(double newSampleRate, double maxSeconds)
    {
        sampleRate = newSampleRate > 0.0f ? newSampleRate : 44100.0f;
        const auto size = static_cast<size_t>(std::ceil(maxSeconds * sampleRate)) + 16U;
        lineL.assign(size, 0.0f);
        lineR.assign(size, 0.0f);
        timeCoeff = static_cast<float>(1.0f - std::exp(-1.0f / (0.12f * sampleRate)));
        reset();
    }

    void reset()
    {
        std::fill(lineL.begin(), lineL.end(), 0.0f);
        std::fill(lineR.begin(), lineR.end(), 0.0f);
        writePos = 0;
        hpStateL = hpStateR = lpStateL = lpStateR = 0.0f;
        reversePhase = 0.0f;
        currentTapSamples = targetTapSamples;
        timePrimed = false;
    }

    /** Time between taps (the sequence is this times the tap count). */
    void setTapTimeSeconds(float seconds) noexcept
    {
        const double maxTap = (static_cast<double>(lineL.size()) - 8.0f) / sampleRate / static_cast<double>(numTaps);
        targetTapSamples = static_cast<float>(std::max(0.002f, std::min(maxTap, static_cast<double>(seconds))) * sampleRate);
        if (!timePrimed)
        {
            currentTapSamples = targetTapSamples;
            timePrimed = true;
        }
    }

    void setNumTaps(int taps) noexcept { numTaps = std::max(1, std::min(maxTaps, taps)); updateTapShape(); }
    void setSpacing(float s) noexcept { spacing = std::max(-1.0f, std::min(1.0f, s)); updateTapShape(); }
    void setRamp(float r) noexcept { ramp = std::max(-1.0f, std::min(1.0f, r)); updateTapShape(); }
    void setScatter(float s) noexcept { scatter = std::max(0.0f, std::min(1.0f, s)); updateTapShape(); }
    void setReverseMode(ReverseMode mode) noexcept { reverseMode = mode; updateTapShape(); }
    void setFeedback(float fb) noexcept { feedback = std::max(0.0f, std::min(1.0f, fb)); }
    void setCrossfeed(float c) noexcept { crossfeed = std::max(0.0f, std::min(1.0f, c)); }
    void setMidSide(bool ms) noexcept { midSide = ms; }
    void setAnalog(float a) noexcept { analog = std::max(0.0f, std::min(1.0f, a)); }

    void setFeedbackFilters(float highPassHz, float lowPassHz) noexcept
    {
        const auto coeff = [this](float hz)
        {
            const float clamped = std::max(10.0f, std::min(static_cast<float>(sampleRate) * 0.45f, hz));
            return static_cast<float>(1.0f - std::exp(-2.0f * 3.14159265358979323846f * static_cast<double>(clamped) / sampleRate));
        };
        hpCoeff = coeff(highPassHz);
        lpCoeff = coeff(lowPassHz);
    }

    /** Clears the line (a "clear echoes" button). */
    void clear() noexcept
    {
        std::fill(lineL.begin(), lineL.end(), 0.0f);
        std::fill(lineR.begin(), lineR.end(), 0.0f);
    }

    /** Tap position (0..1 of the sequence) and level, for a display. */
    void getTapView(int tap, float& position, float& level, float& pan) const noexcept
    {
        const auto i = static_cast<size_t>(std::max(0, std::min(maxTaps - 1, tap)));
        position = tapPosition[i];
        level = tap < numTaps ? tapGain[i] : 0.0f;
        pan = tapPan[i];
    }
    int getNumTaps() const noexcept { return numTaps; }
    bool isTapReversed(int tap) const noexcept
    {
        return tapReversed[static_cast<size_t>(std::max(0, std::min(maxTaps - 1, tap)))];
    }
    float getSequenceSeconds() const noexcept
    {
        return currentTapSamples * static_cast<float>(numTaps) / static_cast<float>(sampleRate);
    }

    struct NoInsert
    {
        void operator()(float&, float&) const noexcept {}
    };

    template <typename Insert = NoInsert>
    void process(float inL, float inR, float& outL, float& outR, Insert&& insert = Insert {}) noexcept
    {
        const int size = static_cast<int>(lineL.size());
        if (size < 16)
        {
            outL = outR = 0.0f;
            return;
        }

        currentTapSamples += (targetTapSamples - currentTapSamples) * timeCoeff;
        const float length = currentTapSamples * static_cast<float>(numTaps);

        float a = inL, b = inR;
        if (midSide)
        {
            a = (inL + inR) * 0.5f;
            b = (inL - inR) * 0.5f;
        }

        // ---- Feedback: the sequence end, filtered, coloured, crossfed ------
        float fbA = read(lineL, static_cast<double>(length), size);
        float fbB = read(lineR, static_cast<double>(length), size);

        hpStateL += (fbA - hpStateL) * hpCoeff;
        hpStateR += (fbB - hpStateR) * hpCoeff;
        fbA -= hpStateL;
        fbB -= hpStateR;
        lpStateL += (fbA - lpStateL) * lpCoeff;
        lpStateR += (fbB - lpStateR) * lpCoeff;
        fbA = lpStateL;
        fbB = lpStateR;

        insert(fbA, fbB);

        // Analog colour: soft saturation that also tames runaway at 100%.
        const float drive = 1.0f + analog * 3.0f;
        fbA = std::tanh(fbA * drive) / drive;
        fbB = std::tanh(fbB * drive) / drive;

        const float keep = 1.0f - crossfeed * 0.5f;
        const float swap = crossfeed * 0.5f;
        const float crossA = fbA * keep + fbB * swap;
        const float crossB = fbB * keep + fbA * swap;

        // 100% feedback sits just under unity: near-infinite, never growing.
        const float fbGain = feedback * 0.995f;
        lineL[static_cast<size_t>(writePos)] = a + crossA * fbGain;
        lineR[static_cast<size_t>(writePos)] = b + crossB * fbGain;

        // ---- Taps ----------------------------------------------------------
        float sumA = 0.0f, sumB = 0.0f;
        reversePhase += 1.0f;
        for (int t = 0; t < numTaps; ++t)
        {
            const auto ti = static_cast<size_t>(t);
            const float delay = std::max(2.0f, length * tapPosition[ti]);
            float tapA, tapB;
            if (tapReversed[ti])
                readReverse(static_cast<double>(delay), size, tapA, tapB);
            else
            {
                tapA = read(lineL, static_cast<double>(delay), size);
                tapB = read(lineR, static_cast<double>(delay), size);
            }

            const float gain = tapGain[ti];
            const float pan = tapPan[ti];
            if (midSide)
            {
                // Pan moves a tap between the centre (M) and the sides (S).
                const float toSide = std::abs(pan);
                sumA += tapA * gain * (1.0f - toSide * 0.7f);
                sumB += (tapB + tapA * toSide * 0.7f * (pan < 0.0f ? -1.0f : 1.0f)) * gain;
            }
            else
            {
                const float left = pan > 0.0f ? 1.0f - pan : 1.0f;
                const float right = pan < 0.0f ? 1.0f + pan : 1.0f;
                sumA += tapA * gain * left;
                sumB += tapB * gain * right;
            }
        }

        if (++writePos >= size)
            writePos = 0;

        const float norm = 1.0f / std::sqrt(static_cast<float>(numTaps) * 0.6f + 0.4f);
        sumA *= norm;
        sumB *= norm;

        if (midSide)
        {
            outL = sumA + sumB;
            outR = sumA - sumB;
        }
        else
        {
            outL = sumA;
            outR = sumB;
        }
    }

private:
    void updateTapShape() noexcept
    {
        const float exponent = std::exp(-spacing * 1.2f);
        for (int t = 0; t < maxTaps; ++t)
        {
            const auto ti = static_cast<size_t>(t);
            const float x = static_cast<float>(t + 1) / static_cast<float>(numTaps);
            tapPosition[ti] = t < numTaps ? std::pow(std::min(1.0f, x), exponent) : 1.0f;

            const float along = numTaps > 1 ? static_cast<float>(t) / static_cast<float>(numTaps - 1) : 0.0f;
            const float g = ramp >= 0.0f ? 1.0f - ramp * along : 1.0f + ramp * (1.0f - along);
            tapGain[ti] = std::max(0.0f, std::min(1.0f, g));

            // Fixed, well-spread pan order (not random): alternate sides and
            // widen as the sequence goes on.
            struct panOrder_table { static constexpr size_t size() { return 8; } constexpr float operator[](size_t i) const { return i == 0 ? float(-0.35f) : i == 1 ? float(0.6f) : i == 2 ? float(-0.9f) : i == 3 ? float(0.25f) : i == 4 ? float(-0.6f) : i == 5 ? float(0.95f) : i == 6 ? float(-0.15f) : float(0.75f); } }; static constexpr panOrder_table panOrder {};
            tapPan[ti] = panOrder[ti] * scatter;

            tapReversed[ti] = reverseMode == ReverseMode::allTaps
                           || (reverseMode == ReverseMode::oddTaps && (t % 2) == 1);
        }
    }

    float read(const std::vector<float>& line, double delay, int size) const noexcept
    {
        return readAt(line, delay, size, writePos);
    }

    static float readAt(const std::vector<float>& line, double delay, int size, int origin) noexcept
    {
        double pos = static_cast<double>(origin) - delay;
        while (pos < 0.0f)
            pos += static_cast<double>(size);
        const int i0 = static_cast<int>(pos) % size;
        const int i1 = (i0 + 1) % size;
        const auto frac = static_cast<float>(pos - std::floor(pos));
        return line[static_cast<size_t>(i0)] + (line[static_cast<size_t>(i1)] - line[static_cast<size_t>(i0)]) * frac;
    }

    void readReverse(double centreDelay, int size, float& a, float& b) const noexcept
    {
        // The delay sweeps from centre - W to centre + W while time moves on W
        // samples, so the read position runs backwards at real speed. Two heads
        // half a window apart cross-fade with sin^2 / cos^2.
        const double window = std::max(64.0f, std::min(centreDelay * 0.5f - 2.0f, 0.5f * sampleRate));
        constexpr double pi = 3.14159265358979323846f;
        a = b = 0.0f;
        for (int head = 0; head < 2; ++head)
        {
            double phase = reversePhase / window + 0.5f * static_cast<double>(head);
            phase -= std::floor(phase);
            const double delay = centreDelay - window + 2.0f * phase * window;
            const auto gain = static_cast<float>(std::sin(pi * phase));
            a += read(lineL, std::max(2.0f, delay), size) * gain * gain;
            b += read(lineR, std::max(2.0f, delay), size) * gain * gain;
        }
    }

    double sampleRate = 44100.0f;
    std::vector<float> lineL, lineR;
    int writePos = 0;

    float targetTapSamples = 13230.0f;
    float currentTapSamples = 13230.0f;
    float timeCoeff = 0.0002f;
    bool timePrimed = false;

    int numTaps = 4;
    float spacing = 0.0f;
    float ramp = 0.0f;
    float scatter = 0.0f;
    ReverseMode reverseMode = ReverseMode::off;
    float feedback = 0.3f;
    float crossfeed = 0.0f;
    bool midSide = false;
    float analog = 0.0f;

    float hpCoeff = 0.01f, lpCoeff = 0.9f;
    float hpStateL = 0.0f, hpStateR = 0.0f, lpStateL = 0.0f, lpStateR = 0.0f;
    double reversePhase = 0.0f;

    std::array<float, maxTaps> tapPosition { 0.25f, 0.5f, 0.75f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };
    std::array<float, maxTaps> tapGain { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };
    std::array<float, maxTaps> tapPan {};
    std::array<bool, maxTaps> tapReversed {};
};

} // namespace Tweakbench
