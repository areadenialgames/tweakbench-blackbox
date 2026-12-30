// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "DSP/Effects/TBPitchShifter.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace Pollen
{

/**
 * CLOUD - a two-stage reverb: an early-reflection cluster, then an 8-line
 * feedback delay network.
 *
 * Early stage: 12 taps per channel over 10..150 ms (SIZE). ATTACK reshapes
 * the tap levels from decaying (a normal room) to rising (a swell that builds
 * toward the tail - the reverse-reverb feel), then two all-passes smear them.
 *
 * Late stage: eight delay lines mixed by a fast Walsh-Hadamard matrix. Each
 * line has three-band decay - the low and high bands' times are the decay
 * time times LOW and HIGH - then a damping low-pass. Four lines are gently
 * modulated so long tails don't ring metallic. SIZE glides the line lengths
 * (a slow pitch bend, never a click). At the top of DECAY the loop gain is
 * exactly unity: the tail never dies (infinite / freeze).
 *
 * SHIMMER takes the tank output, pitch-shifts it by two blendable intervals
 * and feeds it back into the tank, so each pass climbs another interval.
 *
 * The caller can put an insert (the SHAPE filter) inside the loop on two of
 * the eight lines.
 */
class Cloud
{
public:
    struct Settings
    {
        float attack = 0.1f;          // 0..1
        float size = 0.6f;            // 0..1
        float decaySeconds = 4.5f;
        bool infinite = false;
        float dampHz = 7000.0f;
        float lowMult = 1.2f;
        float highMult = 0.7f;
        float balance = 0.7f;         // 0 early .. 1 late
        float diffusion = 0.7f;       // how much of the early stage feeds the tank
        float preDelayMs = 20.0f;
        float preFeedback = 0.0f;
        float modDepth = 0.3f;
        float modRateHz = 0.6f;
        float shimmer = 0.0f;
        float shimmerA = 12.0f;
        float shimmerB = 7.0f;
        float shimmerBlend = 0.0f;
        float width = 1.0f;
    };

    void prepare(double newSampleRate)
    {
        sampleRate = newSampleRate > 0.0f ? newSampleRate : 44100.0f;
        const auto sr = sampleRate;

        preLine[0].assign(static_cast<size_t>(0.06f * sr) + 8U, 0.0f);
        preLine[1].assign(static_cast<size_t>(0.06f * sr) + 8U, 0.0f);
        earlyLine[0].assign(static_cast<size_t>(0.2f * sr) + 8U, 0.0f);
        earlyLine[1].assign(static_cast<size_t>(0.2f * sr) + 8U, 0.0f);
        for (auto& ap : earlyAllpass)
            ap.line.assign(static_cast<size_t>(0.03f * sr) + 8U, 0.0f);
        for (auto& line : lines)
            line.buffer.assign(static_cast<size_t>(0.32f * sr) + 64U, 0.0f);
        for (auto& shifter : shifters)
            shifter.prepare(sr, 0.2f);

        reset();
    }

    void reset()
    {
        for (auto& l : preLine)
            std::fill(l.begin(), l.end(), 0.0f);
        for (auto& l : earlyLine)
            std::fill(l.begin(), l.end(), 0.0f);
        for (auto& ap : earlyAllpass)
        {
            std::fill(ap.line.begin(), ap.line.end(), 0.0f);
            ap.pos = 0;
        }
        for (auto& line : lines)
        {
            std::fill(line.buffer.begin(), line.buffer.end(), 0.0f);
            line.lowState = line.highState = line.dampState = 0.0f;
        }
        for (auto& shifter : shifters)
            shifter.reset();
        prePos = earlyPos = linePos = 0;
        shimmerL = shimmerR = 0.0f;
        shimmerHpL = shimmerHpR = 0.0f;
        modPhase = 0.0f;
        currentScale = -1.0f;
        currentPreDelay = -1.0f;
        level = 0.0f;
    }

    /** Once per control block. */
    void update(const Settings& s, int blockLength)
    {
        settings = s;
        const auto sr = static_cast<float>(sampleRate);

        const float targetScale = 0.35f + std::max(0.0f, std::min(1.0f, s.size)) * 1.6f;
        if (currentScale < 0.0f)
            currentScale = targetScale;
        // SIZE glides over ~0.3 s: a sweep bends pitch slightly, never steps.
        const auto glide = static_cast<float>(1.0f - std::exp(-static_cast<double>(blockLength) / (0.3f * sampleRate)));
        currentScale += (targetScale - currentScale) * glide;

        const float targetPre = std::max(0.0f, std::min(500.0f, s.preDelayMs)) * 0.001f * sr;
        if (currentPreDelay < 0.0f)
            currentPreDelay = targetPre;
        const auto preGlide = static_cast<float>(1.0f - std::exp(-static_cast<double>(blockLength) / (0.05f * sampleRate)));
        currentPreDelay += (targetPre - currentPreDelay) * preGlide;

        // Early taps: decaying -> rising with ATTACK; span follows SIZE.
        const float span = (0.01f + 0.14f * std::max(0.0f, std::min(1.0f, s.size))) * sr;
        float total = 0.0f;
        for (int k = 0; k < kEarlyTaps; ++k)
        {
            const auto ki = static_cast<size_t>(k);
            const float x = static_cast<float>(k) / static_cast<float>(kEarlyTaps - 1);
            const float falling = (1.0f - x) * (1.0f - x) * 0.9f + 0.1f;
            const float rising = x * x * 0.9f + 0.1f;
            const float a = std::max(0.0f, std::min(1.0f, s.attack));
            earlyGain[ki] = falling * (1.0f - a) + rising * a;
            total += earlyGain[ki];
            earlyDelay[0][ki] = std::max(1.0f, kEarlyPattern[ki] * span);
            earlyDelay[1][ki] = std::max(1.0f, kEarlyPatternR[ki] * span);
        }
        for (auto& g : earlyGain)
            g *= 2.2f / total;

        // Per-line, per-band feedback gains from RT60: g = 10^(-3 L / (RT fs)).
        const float rt = std::max(0.2f, s.decaySeconds);
        const float rtLow = rt * std::max(0.1f, s.lowMult);
        const float rtHigh = rt * std::max(0.05f, s.highMult);
        for (size_t i = 0; i < kLines; ++i)
        {
            auto& line = lines[i];
            line.length = kLineMs[i] * 0.001f * sr * currentScale;
            if (s.infinite)
            {
                line.gainLow = line.gainMid = line.gainHigh = 1.0f;
            }
            else
            {
                const float seconds = line.length / sr;
                line.gainLow = std::pow(10.0f, -3.0f * seconds / rtLow);
                line.gainMid = std::pow(10.0f, -3.0f * seconds / rt);
                line.gainHigh = std::pow(10.0f, -3.0f * seconds / rtHigh);
            }
        }

        lowCoeff = onePole(250.0f);
        highCoeff = onePole(3500.0f);
        // Infinite decay keeps the damping light, or the frozen tail would
        // slowly lose all its top end.
        dampCoeff = onePole(s.infinite ? std::max(s.dampHz, 12000.0f) : s.dampHz);

        modDepthSamples = std::max(0.0f, std::min(1.0f, s.modDepth)) * 0.0016f * sr;
        modIncrement = static_cast<double>(std::max(0.02f, std::min(8.0f, s.modRateHz))) / sampleRate;

        shifters[0].setSemitones(s.shimmerA);
        shifters[1].setSemitones(s.shimmerA);
        shifters[2].setSemitones(s.shimmerB);
        shifters[3].setSemitones(s.shimmerB);
    }

    struct NoInsert
    {
        void operator()(float&, float&) const noexcept {}
    };

    template <typename Insert = NoInsert>
    void process(float inL, float inR, float& outL, float& outR, Insert&& insert = Insert {}) noexcept
    {
        // ---- Pre-delay (with its own feedback: an echo before the space) ----
        const int preSize = static_cast<int>(preLine[0].size());
        const float preDelayed[2] = {
            readLinear(preLine[0], prePos, static_cast<double>(std::max(1.0f, currentPreDelay)), preSize),
            readLinear(preLine[1], prePos, static_cast<double>(std::max(1.0f, currentPreDelay)), preSize)
        };
        const float preFb = std::max(0.0f, std::min(0.9f, settings.preFeedback));
        preLine[0][static_cast<size_t>(prePos)] = inL + preDelayed[0] * preFb;
        preLine[1][static_cast<size_t>(prePos)] = inR + preDelayed[1] * preFb;
        if (++prePos >= preSize)
            prePos = 0;

        // ---- Early reflections ----------------------------------------------
        const int earlySize = static_cast<int>(earlyLine[0].size());
        earlyLine[0][static_cast<size_t>(earlyPos)] = preDelayed[0];
        earlyLine[1][static_cast<size_t>(earlyPos)] = preDelayed[1];
        float early[2] = { 0.0f, 0.0f };
        for (size_t c = 0; c < 2; ++c)
            for (size_t k = 0; k < static_cast<size_t>(kEarlyTaps); ++k)
                early[c] += earlyLine[c][static_cast<size_t>(wrap(earlyPos - static_cast<int>(earlyDelay[c][k]), earlySize))]
                          * earlyGain[k] * ((k & 1U) != 0 ? -1.0f : 1.0f);
        if (++earlyPos >= earlySize)
            earlyPos = 0;
        early[0] = allpass(earlyAllpass[0], early[0], 0.0113f, 0.6f);
        early[0] = allpass(earlyAllpass[1], early[0], 0.0071f, 0.6f);
        early[1] = allpass(earlyAllpass[2], early[1], 0.0127f, 0.6f);
        early[1] = allpass(earlyAllpass[3], early[1], 0.0063f, 0.6f);

        // ---- Tank input -------------------------------------------------------
        const float diff = std::max(0.0f, std::min(1.0f, settings.diffusion));
        float tankL = preDelayed[0] * (1.0f - diff) + early[0] * diff * 0.7f + shimmerL;
        float tankR = preDelayed[1] * (1.0f - diff) + early[1] * diff * 0.7f + shimmerR;
        // A pushed shimmer must saturate, not explode.
        tankL = std::tanh(tankL * 0.5f) * 2.0f;
        tankR = std::tanh(tankR * 0.5f) * 2.0f;

        // ---- FDN ------------------------------------------------------------
        modPhase += modIncrement;
        modPhase -= std::floor(modPhase);
        constexpr double twoPi = 6.283185307179586f;

        std::array<float, kLines> out {};
        const int lineSize = static_cast<int>(lines[0].buffer.size());
        for (size_t i = 0; i < kLines; ++i)
        {
            auto& line = lines[i];
            float delay = line.length;
            if (i < 4)
            {
                const double phase = modPhase * kModRatio[i] + 0.25f * static_cast<double>(i);
                delay += modDepthSamples * static_cast<float>(std::sin(twoPi * phase));
            }
            delay = std::max(4.0f, std::min(static_cast<float>(lineSize) - 4.0f, delay));
            float y = readLinear(line.buffer, linePos, static_cast<double>(delay), lineSize);

            // Three-band decay: split low / high with one-poles.
            line.lowState += (y - line.lowState) * lowCoeff;
            line.highState += (y - line.highState) * highCoeff;
            const float low = line.lowState;
            const float high = y - line.highState;
            const float mid = y - low - high;
            y = low * line.gainLow + mid * line.gainMid + high * line.gainHigh;

            line.dampState += (y - line.dampState) * dampCoeff;
            out[i] = line.dampState;
        }

        insert(out[0], out[4]);

        // Fast Walsh-Hadamard transform (orthogonal after the 1/sqrt(8) scale).
        std::array<float, kLines> mixed = out;
        for (size_t h = 1; h < kLines; h <<= 1)
            for (size_t i = 0; i < kLines; i += h << 1)
                for (size_t j = i; j < i + h; ++j)
                {
                    const float a = mixed[j];
                    const float b = mixed[j + h];
                    mixed[j] = a + b;
                    mixed[j + h] = a - b;
                }
        constexpr float hadamardScale = 0.35355339f;   // 1 / sqrt(8)

        for (size_t i = 0; i < kLines; ++i)
        {
            const float injection = (i & 1U) == 0 ? tankL : tankR;
            lines[i].buffer[static_cast<size_t>(linePos)] = mixed[i] * hadamardScale + injection * 0.4f;
        }
        if (++linePos >= lineSize)
            linePos = 0;

        const float lateL = (out[0] - out[2] + out[4] - out[6]) * 0.55f;
        const float lateR = (out[1] - out[3] + out[5] - out[7]) * 0.55f;

        // ---- Shimmer: pitch the tail and feed it back -------------------------
        const float shimmer = std::max(0.0f, std::min(1.0f, settings.shimmer));
        if (shimmer > 0.0001f)
        {
            // High-pass so the octave loop never piles up mud.
            shimmerHpL += (lateL - shimmerHpL) * 0.02f;
            shimmerHpR += (lateR - shimmerHpR) * 0.02f;
            const float srcL = lateL - shimmerHpL;
            const float srcR = lateR - shimmerHpR;
            const float blend = std::max(0.0f, std::min(1.0f, settings.shimmerBlend));
            const float pitchedL = shifters[0].process(srcL) * (1.0f - blend) + shifters[2].process(srcL) * blend;
            const float pitchedR = shifters[1].process(srcR) * (1.0f - blend) + shifters[3].process(srcR) * blend;
            shimmerL = pitchedR * shimmer * 0.55f;   // cross the channels: it spreads
            shimmerR = pitchedL * shimmer * 0.55f;
        }
        else
        {
            shimmerL = shimmerR = 0.0f;
        }

        // ---- Output -----------------------------------------------------------
        const float balance = std::max(0.0f, std::min(1.0f, settings.balance));
        float wetL = early[0] * (1.0f - balance) * 0.8f + lateL * balance;
        float wetR = early[1] * (1.0f - balance) * 0.8f + lateR * balance;

        const float w = std::max(0.0f, std::min(1.0f, settings.width));
        const float m = (wetL + wetR) * 0.5f;
        const float sd = (wetL - wetR) * 0.5f * w;
        outL = m + sd;
        outR = m - sd;

        level += (std::abs(outL) + std::abs(outR) - level) * 0.0005f;
    }

    float getLevel() const noexcept { return level; }

private:
    static constexpr size_t kLines = 8;
    static constexpr int kEarlyTaps = 12;
    struct kLineMs_table { static constexpr size_t size() { return 8; } constexpr float operator[](size_t i) const { return i == 0 ? float(29.7f) : i == 1 ? float(37.1f) : i == 2 ? float(41.1f) : i == 3 ? float(43.7f) : i == 4 ? float(53.3f) : i == 5 ? float(59.9f) : i == 6 ? float(67.7f) : float(73.1f); } }; static constexpr kLineMs_table kLineMs {};
    struct kModRatio_table { static constexpr size_t size() { return 4; } constexpr double operator[](size_t i) const { return i == 0 ? double(1.0f) : i == 1 ? double(1.13f) : i == 2 ? double(0.87f) : double(1.27f); } }; static constexpr kModRatio_table kModRatio {};
    struct kEarlyPattern_table { static constexpr size_t size() { return 12; } constexpr float operator[](size_t i) const { return i == 0 ? float(0.04f) : i == 1 ? float(0.09f) : i == 2 ? float(0.15f) : i == 3 ? float(0.22f) : i == 4 ? float(0.29f) : i == 5 ? float(0.37f) : i == 6 ? float(0.46f) : i == 7 ? float(0.55f) : i == 8 ? float(0.64f) : i == 9 ? float(0.74f) : i == 10 ? float(0.86f) : float(1.0f); } }; static constexpr kEarlyPattern_table kEarlyPattern {};
    struct kEarlyPatternR_table { static constexpr size_t size() { return 12; } constexpr float operator[](size_t i) const { return i == 0 ? float(0.05f) : i == 1 ? float(0.11f) : i == 2 ? float(0.17f) : i == 3 ? float(0.24f) : i == 4 ? float(0.32f) : i == 5 ? float(0.40f) : i == 6 ? float(0.48f) : i == 7 ? float(0.58f) : i == 8 ? float(0.67f) : i == 9 ? float(0.78f) : i == 10 ? float(0.89f) : float(0.97f); } }; static constexpr kEarlyPatternR_table kEarlyPatternR {};

    struct Line
    {
        std::vector<float> buffer;
        float length = 1000.0f;
        float gainLow = 0.9f, gainMid = 0.9f, gainHigh = 0.8f;
        float lowState = 0.0f, highState = 0.0f, dampState = 0.0f;
    };

    struct Allpass
    {
        std::vector<float> line;
        int pos = 0;
    };

    float onePole(float hz) const noexcept
    {
        const double clamped = std::max(10.0f, std::min(sampleRate * 0.45f, static_cast<double>(hz)));
        return static_cast<float>(1.0f - std::exp(-6.283185307179586f * clamped / sampleRate));
    }

    static int wrap(int index, int size) noexcept
    {
        index %= size;
        return index < 0 ? index + size : index;
    }

    static float readLinear(const std::vector<float>& buffer, int writeIndex, double delay, int size) noexcept
    {
        double pos = static_cast<double>(writeIndex) - delay;
        while (pos < 0.0f)
            pos += static_cast<double>(size);
        const int i0 = static_cast<int>(pos) % size;
        const int i1 = (i0 + 1) % size;
        const auto frac = static_cast<float>(pos - std::floor(pos));
        return buffer[static_cast<size_t>(i0)] + (buffer[static_cast<size_t>(i1)] - buffer[static_cast<size_t>(i0)]) * frac;
    }

    float allpass(Allpass& ap, float x, float seconds, float g) const noexcept
    {
        const int size = static_cast<int>(ap.line.size());
        const int len = std::max(1, std::min(size - 1, static_cast<int>(seconds * static_cast<float>(sampleRate) * std::min(1.4f, currentScale))));
        const float delayed = ap.line[static_cast<size_t>(wrap(ap.pos - len, size))];
        const float v = x + g * delayed;
        ap.line[static_cast<size_t>(ap.pos)] = v;
        if (++ap.pos >= size)
            ap.pos = 0;
        return delayed - g * v;
    }

    double sampleRate = 44100.0f;
    Settings settings;

    std::array<std::vector<float>, 2> preLine;
    int prePos = 0;
    float currentPreDelay = -1.0f;

    std::array<std::vector<float>, 2> earlyLine;
    int earlyPos = 0;
    std::array<float, 12> earlyGain {};
    std::array<std::array<float, 12>, 2> earlyDelay {};
    std::array<Allpass, 4> earlyAllpass;

    std::array<Line, kLines> lines;
    int linePos = 0;
    float currentScale = -1.0f;
    float lowCoeff = 0.03f, highCoeff = 0.4f, dampCoeff = 0.6f;
    float modDepthSamples = 20.0f;
    double modPhase = 0.0f;
    double modIncrement = 0.00001f;

    std::array<Tweakbench::TBPitchShifter, 4> shifters;
    float shimmerL = 0.0f, shimmerR = 0.0f;
    float shimmerHpL = 0.0f, shimmerHpR = 0.0f;

    float level = 0.0f;
};

} // namespace Pollen
