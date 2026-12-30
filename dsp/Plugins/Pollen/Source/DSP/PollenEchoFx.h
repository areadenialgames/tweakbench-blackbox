// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "DSP/Effects/TBPitchShifter.h"
#include "PollenParamCore.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace Pollen
{

/**
 * The ECHO stage's effect slot. One effect at a time, placed on the echo
 * input, inside the feedback loop (where it compounds on every repeat), or on
 * the echo output.
 *
 *   Diffuse     - four all-passes: repeats smear into a wash.
 *   Wobble      - wow and flutter on a short modulated delay.
 *   Shimmer +12 / Shimmer +7 / Sub -12 - pitch shift (TBPitchShifter); in the
 *                 loop each repeat climbs (or falls) another interval.
 *   Freq Shift  - single-sideband shift (Hilbert pair); in the loop the
 *                 repeats spiral away from the original pitch.
 *   Texture     - drive and a darkening low-pass.
 *
 * AMOUNT is the wet blend for every type except Freq Shift, where it sets
 * the shift (2..50 Hz) and the effect is fully wet.
 */
class EchoFx
{
public:
    void prepare(double newSampleRate)
    {
        sampleRate = newSampleRate > 0.0f ? newSampleRate : 44100.0f;
        for (auto& shifter : shifters)
            shifter.prepare(sampleRate, 0.2f);
        for (auto& line : diffuseLines)
            line.assign(static_cast<size_t>(0.05f * sampleRate) + 4U, 0.0f);
        for (auto& line : wobbleLines)
            line.assign(static_cast<size_t>(0.03f * sampleRate) + 4U, 0.0f);
        reset();
    }

    void reset()
    {
        for (auto& shifter : shifters)
            shifter.reset();
        for (auto& line : diffuseLines)
            std::fill(line.begin(), line.end(), 0.0f);
        for (auto& line : wobbleLines)
            std::fill(line.begin(), line.end(), 0.0f);
        diffusePos = wobblePos = 0;
        wobblePhaseSlow = wobblePhaseFast = 0.0f;
        for (auto& ch : hilbert)
            ch = {};
        shiftPhase = 0.0f;
        texLp = { 0.0f, 0.0f };
    }

    void setType(Params::EchoFx newType) noexcept
    {
        if (newType == type)
            return;
        type = newType;
        if (type == Params::EchoFx::shimmerUp)
            setShift(12.0f);
        else if (type == Params::EchoFx::shimmerFifth)
            setShift(7.0f);
        else if (type == Params::EchoFx::subOctave)
            setShift(-12.0f);
    }

    void setAmount(float a) noexcept { amount = std::max(0.0f, std::min(1.0f, a)); }
    bool isActive() const noexcept { return type != Params::EchoFx::none; }

    void process(float& l, float& r) noexcept
    {
        switch (type)
        {
            case Params::EchoFx::none:
                return;
            case Params::EchoFx::diffuse:     diffuse(l, r); return;
            case Params::EchoFx::wobble:      wobble(l, r); return;
            case Params::EchoFx::shimmerUp:
            case Params::EchoFx::shimmerFifth:
            case Params::EchoFx::subOctave:
            {
                const float wetL = shifters[0].process(l);
                const float wetR = shifters[1].process(r);
                l += (wetL - l) * amount;
                r += (wetR - r) * amount;
                return;
            }
            case Params::EchoFx::freqShift:   frequencyShift(l, r); return;
            case Params::EchoFx::texture:
            {
                const float drive = 1.0f + amount * 6.0f;
                const float lpCoeff = 0.6f - amount * 0.45f;
                const float dl = std::tanh(l * drive) / std::sqrt(drive);
                const float dr = std::tanh(r * drive) / std::sqrt(drive);
                texLp[0] += (dl - texLp[0]) * lpCoeff;
                texLp[1] += (dr - texLp[1]) * lpCoeff;
                l = texLp[0];
                r = texLp[1];
                return;
            }
        }
    }

private:
    void setShift(float semitones) noexcept
    {
        for (auto& shifter : shifters)
        {
            shifter.setSemitones(semitones);
            shifter.setWindowMs(70.0f);
        }
    }

    void diffuse(float& l, float& r) noexcept
    {
        // Four all-passes per channel, prime-ish lengths, one shared buffer each.
        struct lengthsMs_table { static constexpr size_t size() { return 4; } constexpr float operator[](size_t i) const { return i == 0 ? float(4.77f) : i == 1 ? float(7.13f) : i == 2 ? float(11.3f) : float(16.9f); } }; static constexpr lengthsMs_table lengthsMs {};
        const int size = static_cast<int>(diffuseLines[0].size());
        const float g = 0.35f + amount * 0.35f;
        float x[2] = { l, r };
        for (size_t c = 0; c < 2; ++c)
        {
            auto& line = diffuseLines[c];
            float y = x[c];
            // Each all-pass reads its own quarter of the buffer.
            for (size_t k = 0; k < 4; ++k)
            {
                const int base = static_cast<int>(k) * (size / 4);
                const int len = std::max(1, std::min(size / 4 - 1,
                    static_cast<int>(lengthsMs[k] * (c == 0 ? 1.0f : 1.07f) * 0.001f * static_cast<float>(sampleRate))));
                const int readIdx = base + ((diffusePos - len) % (size / 4) + size / 4) % (size / 4);
                const int writeIdx = base + diffusePos % (size / 4);
                const float delayed = line[static_cast<size_t>(readIdx)];
                const float v = y + g * delayed;
                line[static_cast<size_t>(writeIdx)] = v;
                y = delayed - g * v;
            }
            x[c] += (y - x[c]) * amount;
        }
        if (++diffusePos >= size / 4)
            diffusePos = 0;
        l = x[0];
        r = x[1];
    }

    void wobble(float& l, float& r) noexcept
    {
        const int size = static_cast<int>(wobbleLines[0].size());
        wobbleLines[0][static_cast<size_t>(wobblePos)] = l;
        wobbleLines[1][static_cast<size_t>(wobblePos)] = r;

        constexpr double twoPi = 6.283185307179586f;
        wobblePhaseSlow += 0.6f / sampleRate;
        wobblePhaseFast += 6.3f / sampleRate;
        wobblePhaseSlow -= std::floor(wobblePhaseSlow);
        wobblePhaseFast -= std::floor(wobblePhaseFast);
        const double mod = std::sin(twoPi * wobblePhaseSlow) * 0.8f + std::sin(twoPi * wobblePhaseFast) * 0.2f;
        const double delay = (0.006f + 0.005f * static_cast<double>(amount) * (1.0f + mod)) * sampleRate;

        float out[2];
        for (size_t c = 0; c < 2; ++c)
        {
            double pos = static_cast<double>(wobblePos) - delay;
            while (pos < 0.0f)
                pos += static_cast<double>(size);
            const int i0 = static_cast<int>(pos) % size;
            const int i1 = (i0 + 1) % size;
            const auto frac = static_cast<float>(pos - std::floor(pos));
            const auto& line = wobbleLines[c];
            out[c] = line[static_cast<size_t>(i0)] + (line[static_cast<size_t>(i1)] - line[static_cast<size_t>(i0)]) * frac;
        }
        if (++wobblePos >= size)
            wobblePos = 0;
        l = out[0];
        r = out[1];
    }

    struct HilbertState
    {
        std::array<float, 4> x1 {}, x2 {}, y1 {}, y2 {};   // path A
        std::array<float, 4> u1 {}, u2 {}, v1 {}, v2 {};   // path B
        float delayedB = 0.0f;
    };

    // 90-degree phase-difference all-pass pair (Olli Niemitalo's coefficients).
    static void hilbertPair(HilbertState& s, float x, float& i, float& q) noexcept
    {
        struct a_table { static constexpr size_t size() { return 4; } constexpr float operator[](size_t i) const { return i == 0 ? float(0.6923878f) : i == 1 ? float(0.9360654322959f) : i == 2 ? float(0.9882295226860f) : float(0.9987488452737f); } }; static constexpr a_table a {};
        struct b_table { static constexpr size_t size() { return 4; } constexpr float operator[](size_t i) const { return i == 0 ? float(0.4021921162426f) : i == 1 ? float(0.8561710882420f) : i == 2 ? float(0.9722909545651f) : float(0.9952884791278f); } }; static constexpr b_table b {};
        float ya = x;
        for (size_t k = 0; k < 4; ++k)
        {
            const float y = a[k] * a[k] * (ya + s.y2[k]) - s.x2[k];
            s.x2[k] = s.x1[k]; s.x1[k] = ya;
            s.y2[k] = s.y1[k]; s.y1[k] = y;
            ya = y;
        }
        float yb = x;
        for (size_t k = 0; k < 4; ++k)
        {
            const float y = b[k] * b[k] * (yb + s.v2[k]) - s.u2[k];
            s.u2[k] = s.u1[k]; s.u1[k] = yb;
            s.v2[k] = s.v1[k]; s.v1[k] = y;
            yb = y;
        }
        i = ya;
        q = s.delayedB;
        s.delayedB = yb;
    }

    void frequencyShift(float& l, float& r) noexcept
    {
        const double shiftHz = 2.0f + 48.0f * static_cast<double>(amount);
        shiftPhase += shiftHz / sampleRate;
        shiftPhase -= std::floor(shiftPhase);
        constexpr double twoPi = 6.283185307179586f;
        const auto c = static_cast<float>(std::cos(twoPi * shiftPhase));
        const auto s = static_cast<float>(std::sin(twoPi * shiftPhase));

        float i, q;
        hilbertPair(hilbert[0], l, i, q);
        l = i * c - q * s;
        hilbertPair(hilbert[1], r, i, q);
        r = i * c - q * s;
    }

    double sampleRate = 44100.0f;
    Params::EchoFx type = Params::EchoFx::none;
    float amount = 0.5f;
    std::array<Tweakbench::TBPitchShifter, 2> shifters;
    std::array<std::vector<float>, 2> diffuseLines;
    int diffusePos = 0;
    std::array<std::vector<float>, 2> wobbleLines;
    int wobblePos = 0;
    double wobblePhaseSlow = 0.0f, wobblePhaseFast = 0.0f;
    std::array<HilbertState, 2> hilbert {};
    double shiftPhase = 0.0f;
    std::array<float, 2> texLp { 0.0f, 0.0f };
};

} // namespace Pollen
