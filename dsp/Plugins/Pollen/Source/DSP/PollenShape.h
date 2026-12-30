// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "DSP/Effects/TBFormantComb.h"
#include "PollenParamCore.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace Pollen
{

class Shape
{
public:
    void prepare(double newSampleRate)
    {
        sampleRate = newSampleRate > 0.0f ? newSampleRate : 44100.0f;
        formant.prepare(sampleRate);
        reset();
    }

    void reset()
    {
        for (auto& stage : svf)
            stage = {};
        for (auto& ch : phaserState)
            ch.fill(0.0f);
        phaserFb = { 0.0f, 0.0f };
        formant.reset();
        envelope = 0.0f;
        smoothedCutoff = -1.0f;
    }

    struct Settings
    {
        Params::ShapeType type = Params::ShapeType::lp24;
        float cutoffHz = 2500.0f;
        float resonance = 0.2f;
        float morph = 0.5f;
        float spreadSemitones = 0.0f;
        float envAmount = 0.0f;   // -1..1 = -5..+5 octaves at full envelope
        float envAttack = 0.01f;
        float envRelease = 0.3f;
        const float* combPitches = nullptr;   // MIDI-follow comb chord (Hz)
        int numCombPitches = 0;
    };

    /** Call once per control block, before processing its samples. */
    void update(const Settings& s, int blockLength)
    {
        type = s.type;

        // Envelope follower time constants, per sample.
        attackCoeff = static_cast<float>(1.0f - std::exp(-1.0f / (std::max(0.0005f, static_cast<double>(s.envAttack)) * sampleRate)));
        releaseCoeff = static_cast<float>(1.0f - std::exp(-1.0f / (std::max(0.005f, static_cast<double>(s.envRelease)) * sampleRate)));

        // Glide the cutoff in octaves over ~15 ms so knob moves, envelope and
        // modulation never step.
        float target = std::log2(std::max(20.0f, std::min(20000.0f, s.cutoffHz)));
        target += s.envAmount * 5.0f * std::min(1.0f, envelope * 2.0f);
        if (smoothedCutoff < 0.0f)
            smoothedCutoff = target;
        const auto glide = static_cast<float>(1.0f - std::exp(-static_cast<double>(blockLength) / (0.015f * sampleRate)));
        smoothedCutoff += (target - smoothedCutoff) * glide;

        const float spread = s.spreadSemitones / 12.0f;
        const float nyquistLog = std::log2(static_cast<float>(sampleRate) * 0.45f);
        const float hzL = std::exp2(std::max(4.32f, std::min(nyquistLog, smoothedCutoff - spread * 0.5f)));
        const float hzR = std::exp2(std::max(4.32f, std::min(nyquistLog, smoothedCutoff + spread * 0.5f)));

        const float res = std::max(0.0f, std::min(1.0f, s.resonance));
        const float q = 0.5f + res * res * 18.0f;
        setSvf(0, hzL, q);
        setSvf(1, hzR, q);
        morph = std::max(0.0f, std::min(1.0f, s.morph));
        resonance = res;

        if (type == Params::ShapeType::vowel)
        {
            const float formantScale = std::max(0.5f, std::min(2.0f, std::exp2(smoothedCutoff) / 1000.0f));
            formant.setVowel(morph, formantScale, res);
        }
        else if (type == Params::ShapeType::combPos || type == Params::ShapeType::combNeg)
        {
            std::array<float, Tweakbench::TBFormantComb::maxCombs> pitches {};
            int count = 0;
            if (s.combPitches != nullptr && s.numCombPitches > 0)
            {
                count = std::min(s.numCombPitches, Tweakbench::TBFormantComb::maxCombs);
                for (int i = 0; i < count; ++i)
                    pitches[static_cast<size_t>(i)] = s.combPitches[i];
            }
            else
            {
                // One comb at the cutoff, a second at the spread offset.
                pitches[0] = hzL;
                pitches[1] = hzR;
                count = std::abs(spread) > 0.001f ? 2 : 1;
            }
            formant.setCombs(pitches.data(), count, 0.4f + res * 0.58f, type == Params::ShapeType::combNeg);
            formant.setCombDamping(0.15f + (1.0f - morph) * 0.6f);
        }
        else if (type == Params::ShapeType::phaser)
        {
            // Six stages spread around the cutoff; MORPH widens the spread.
            for (int c = 0; c < 2; ++c)
            {
                const float centre = c == 0 ? hzL : hzR;
                for (int k = 0; k < 6; ++k)
                {
                    const float offset = (static_cast<float>(k) - 2.5f) / 2.5f * (0.3f + morph * 1.7f);
                    const float hz = std::max(20.0f, std::min(static_cast<float>(sampleRate) * 0.45f, centre * std::exp2(offset)));
                    const auto t = static_cast<float>(std::tan(3.14159265358979323846f * static_cast<double>(hz) / sampleRate));
                    phaserCoeff[static_cast<size_t>(c)][static_cast<size_t>(k)] = (t - 1.0f) / (t + 1.0f);
                }
            }
        }
    }

    /** Envelope detection on the stage input; call per sample with the input pair. */
    void detect(float l, float r) noexcept
    {
        const float level = std::max(std::abs(l), std::abs(r));
        envelope += (level - envelope) * (level > envelope ? attackCoeff : releaseCoeff);
    }

    float getEnvelope() const noexcept { return envelope; }

    void process(float& l, float& r) noexcept
    {
        l = processChannel(l, 0);
        r = processChannel(r, 1);
    }

private:
    struct SvfStage
    {
        float g = 0.1f, k = 1.4f, a1 = 1.0f, a2 = 0.1f, a3 = 0.01f;
        std::array<float, 2> ic1 { 0.0f, 0.0f }, ic2 { 0.0f, 0.0f };
        std::array<float, 2> jc1 { 0.0f, 0.0f }, jc2 { 0.0f, 0.0f };   // second stage
    };

    void setSvf(int channel, float hz, float q) noexcept
    {
        auto& s = svf[static_cast<size_t>(channel)];
        s.g = static_cast<float>(std::tan(3.14159265358979323846f * static_cast<double>(hz) / sampleRate));
        s.k = 1.0f / q;
        s.a1 = 1.0f / (1.0f + s.g * (s.g + s.k));
        s.a2 = s.g * s.a1;
        s.a3 = s.g * s.a2;
    }

    // Andrew Simper's TPT SVF; returns lp, bp, hp.
    static void tick(const SvfStage& s, float x, float& ic1, float& ic2, float& lp, float& bp, float& hp) noexcept
    {
        const float v3 = x - ic2;
        const float v1 = s.a1 * ic1 + s.a2 * v3;
        const float v2 = ic2 + s.a2 * ic1 + s.a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        lp = v2;
        bp = v1;
        hp = x - s.k * v1 - v2;
    }

    float processChannel(float x, int channel) noexcept
    {
        const auto c = static_cast<size_t>(channel);
        auto& s = svf[c];
        float lp, bp, hp;

        switch (type)
        {
            case Params::ShapeType::lp12:
                tick(s, x, s.ic1[c], s.ic2[c], lp, bp, hp);
                return lp;
            case Params::ShapeType::lp24:
            {
                tick(s, x, s.ic1[c], s.ic2[c], lp, bp, hp);
                float lp2, bp2, hp2;
                tick(s, lp, s.jc1[c], s.jc2[c], lp2, bp2, hp2);
                return lp2;
            }
            case Params::ShapeType::hp12:
                tick(s, x, s.ic1[c], s.ic2[c], lp, bp, hp);
                return hp;
            case Params::ShapeType::hp24:
            {
                tick(s, x, s.ic1[c], s.ic2[c], lp, bp, hp);
                float lp2, bp2, hp2;
                tick(s, hp, s.jc1[c], s.jc2[c], lp2, bp2, hp2);
                return hp2;
            }
            case Params::ShapeType::bandPass:
                tick(s, x, s.ic1[c], s.ic2[c], lp, bp, hp);
                return bp * s.k;   // unity gain at the peak
            case Params::ShapeType::notch:
                tick(s, x, s.ic1[c], s.ic2[c], lp, bp, hp);
                return lp + hp;
            case Params::ShapeType::morph:
            {
                tick(s, x, s.ic1[c], s.ic2[c], lp, bp, hp);
                const float m = morph * 2.0f;
                if (m <= 1.0f)
                    return lp * (1.0f - m) + bp * s.k * m;
                return bp * s.k * (2.0f - m) + hp * (m - 1.0f);
            }
            case Params::ShapeType::vowel:
                return formant.processVowel(x, channel);
            case Params::ShapeType::combPos:
            case Params::ShapeType::combNeg:
                return formant.processComb(x, channel);
            case Params::ShapeType::phaser:
            {
                float y = x + phaserFb[c] * resonance * 0.85f;
                auto& state = phaserState[c];
                const auto& coeff = phaserCoeff[c];
                for (size_t k = 0; k < 6; ++k)
                {
                    const float out = coeff[k] * y + state[k];
                    state[k] = y - coeff[k] * out;
                    y = out;
                }
                phaserFb[c] = std::tanh(y);
                return (x + y) * 0.5f;
            }
        }
        return x;
    }

    double sampleRate = 44100.0f;
    Params::ShapeType type = Params::ShapeType::lp24;
    std::array<SvfStage, 2> svf {};
    Tweakbench::TBFormantComb formant;
    std::array<std::array<float, 6>, 2> phaserState {};
    std::array<std::array<float, 6>, 2> phaserCoeff {};
    std::array<float, 2> phaserFb { 0.0f, 0.0f };
    float morph = 0.5f;
    float resonance = 0.2f;
    float envelope = 0.0f;
    float attackCoeff = 0.01f;
    float releaseCoeff = 0.001f;
    float smoothedCutoff = -1.0f;
};

} // namespace Pollen
