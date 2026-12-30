// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace Tweakbench
{

class TBFormantComb
{
public:
    static constexpr int maxCombs = 4;

    void prepare(double newSampleRate)
    {
        sampleRate = newSampleRate > 0.0f ? newSampleRate : 44100.0f;
        // Lowest comb pitch ~20 Hz.
        const auto size = static_cast<size_t>(sampleRate / 20.0f) + 8U;
        for (auto& comb : combs)
            for (auto& line : comb.lines)
                line.assign(size, 0.0f);
        reset();
        setVowel(0.0f, 1.0f, 0.3f);
    }

    void reset()
    {
        for (auto& band : bands)
            band.s1 = band.s2 = { 0.0f, 0.0f };
        for (auto& comb : combs)
        {
            for (auto& line : comb.lines)
                std::fill(line.begin(), line.end(), 0.0f);
            comb.damp = { 0.0f, 0.0f };
        }
        writePos = 0;
    }

    // ---- Vowel -------------------------------------------------------------

    /** morph 0..1 across A E I O U; scale multiplies every formant; resonance 0..1. */
    void setVowel(float morph, float scale, float resonance) noexcept
    {
        const auto vowel = [](int v, int f, int k) -> float {   // A E I O U: frequency and gain of three formants
            if (k == 0) return f == 0 ? (v == 0 ? 800.0f : v == 1 ? 400.0f : v == 2 ? 300.0f : v == 3 ? 450.0f : 325.0f) : f == 1 ? (v == 0 ? 1150.0f : v == 1 ? 1600.0f : v == 2 ? 2250.0f : v == 3 ? 800.0f : 700.0f) : (v == 0 ? 2900.0f : v == 1 ? 2700.0f : v == 2 ? 3000.0f : v == 3 ? 2830.0f : 2530.0f);
            return f == 0 ? 1.0f : f == 1 ? (v == 0 ? 0.5f : v == 1 ? 0.35f : v == 2 ? 0.2f : v == 3 ? 0.4f : 0.3f) : (v == 0 ? 0.1f : v == 1 ? 0.12f : v == 2 ? 0.1f : v == 3 ? 0.05f : 0.04f); };
        const float position = std::max(0.0f, std::min(1.0f, morph)) * 4.0f;
        const int lower = std::min(3, static_cast<int>(position));
        const float frac = position - static_cast<float>(lower);
        const float q = 2.0f + std::max(0.0f, std::min(1.0f, resonance)) * 18.0f;

        for (int f = 0; f < 3; ++f)
        {
            const auto fi = static_cast<size_t>(f);
            const float hz = vowel(lower, f, 0) + (vowel(lower + 1, f, 0) - vowel(lower, f, 0)) * frac;
            const float gain = vowel(lower, f, 1) + (vowel(lower + 1, f, 1) - vowel(lower, f, 1)) * frac;
            setBand(bands[fi], hz * scale, q);
            bands[fi].gain = gain;
        }
    }

    float processVowel(float input, int channel) noexcept
    {
        const auto ch = static_cast<size_t>(channel & 1);
        float sum = 0.0f;
        for (auto& band : bands)
        {
            // TPT state-variable band-pass (Zavalishin), normalised to unity peak.
            const float hp = (input - (2.0f * band.r + band.g) * band.s1[ch] - band.s2[ch]) * band.h;
            const float bp = band.g * hp + band.s1[ch];
            band.s1[ch] = band.g * hp + bp;
            const float lp = band.g * bp + band.s2[ch];
            band.s2[ch] = band.g * bp + lp;
            sum += bp * 2.0f * band.r * band.gain;
        }
        return sum * 2.2f;
    }

    // ---- Comb --------------------------------------------------------------

    void setCombs(const float* frequencies, int count, float feedback, bool negative) noexcept
    {
        numCombs = std::max(0, std::min(maxCombs, count));
        combFeedback = std::max(0.0f, std::min(0.985f, feedback)) * (negative ? -1.0f : 1.0f);
        for (int c = 0; c < numCombs; ++c)
        {
            const float hz = std::max(20.0f, std::min(static_cast<float>(sampleRate) * 0.25f, frequencies[c]));
            combs[static_cast<size_t>(c)].delaySamples = static_cast<float>(sampleRate) / hz;
        }
    }

    /** Damping inside the comb loop, 0 bright .. 1 dark. */
    void setCombDamping(float amount) noexcept { combDamp = std::max(0.0f, std::min(0.95f, amount)); }

    float processComb(float input, int channel) noexcept
    {
        if (numCombs == 0)
            return input;

        const auto ch = static_cast<size_t>(channel & 1);
        const int size = static_cast<int>(combs[0].lines[0].size());
        float sum = 0.0f;
        for (int c = 0; c < numCombs; ++c)
        {
            auto& comb = combs[static_cast<size_t>(c)];
            auto& line = comb.lines[ch];
            double pos = static_cast<double>(writePos) - static_cast<double>(comb.delaySamples);
            while (pos < 0.0f)
                pos += static_cast<double>(size);
            const int i0 = static_cast<int>(pos) % size;
            const int i1 = (i0 + 1) % size;
            const auto frac = static_cast<float>(pos - std::floor(pos));
            const float delayed = line[static_cast<size_t>(i0)] + (line[static_cast<size_t>(i1)] - line[static_cast<size_t>(i0)]) * frac;

            comb.damp[ch] += (delayed - comb.damp[ch]) * (1.0f - combDamp);
            const float looped = std::tanh(input + comb.damp[ch] * combFeedback);
            line[static_cast<size_t>(writePos)] = looped;
            sum += delayed;
        }

        if (channel == 1 || !stereoAdvance)
        {
            if (++writePos >= size)
                writePos = 0;
        }

        // Ringing combs get loud; scale by how hard they ring.
        const float norm = (1.0f - std::abs(combFeedback) * 0.85f) / std::sqrt(static_cast<float>(numCombs));
        return input * 0.35f + sum * norm;
    }

    /** True (the default) when processComb is called for channel 0 then channel 1 every sample. */
    void setStereoAdvance(bool stereo) noexcept { stereoAdvance = stereo; }

private:
    struct Band
    {
        float g = 0.1f, r = 0.5f, h = 1.0f, gain = 1.0f;
        std::array<float, 2> s1 { 0.0f, 0.0f }, s2 { 0.0f, 0.0f };
    };

    struct Comb
    {
        std::array<std::vector<float>, 2> lines;
        float delaySamples = 100.0f;
        std::array<float, 2> damp { 0.0f, 0.0f };
    };

    void setBand(Band& band, float hz, float q) const noexcept
    {
        const double clamped = std::max(30.0f, std::min(sampleRate * 0.45f, static_cast<double>(hz)));
        band.g = static_cast<float>(std::tan(3.14159265358979323846f * clamped / sampleRate));
        band.r = 1.0f / (2.0f * q);
        band.h = 1.0f / (1.0f + 2.0f * band.r * band.g + band.g * band.g);
    }

    double sampleRate = 44100.0f;
    std::array<Band, 3> bands {};
    std::array<Comb, maxCombs> combs;   // {} would clear the pointers the module plants here
    int numCombs = 0;
    float combFeedback = 0.0f;
    float combDamp = 0.2f;
    int writePos = 0;
    bool stereoAdvance = true;
};

} // namespace Tweakbench
