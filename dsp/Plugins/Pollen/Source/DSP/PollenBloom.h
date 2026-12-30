// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace Pollen
{

/**
 * BLOOM - a 2..16-voice chorus.
 *
 *   Smooth - voices spread around TIME, each on its own slow sine with a
 *            phase offset, plus a per-voice random drift. Depth is scaled to
 *            the base delay so the voices stay in the "doubling" range rather
 *            than comb-filtering.
 *   Glass  - short, geometrically spaced taps with the feedback taken from
 *            the voice sum: bright and resonant, bordering on a small room.
 *
 * Depth 0 stops every voice where it stands: a static, hand-set voicing.
 * Width spreads the voices across the stereo field (0 = mono).
 */
class Bloom
{
public:
    static constexpr int maxVoices = 16;

    void prepare(double newSampleRate)
    {
        sampleRate = newSampleRate > 0.0f ? newSampleRate : 44100.0f;
        const auto size = static_cast<size_t>(0.12f * sampleRate) + 8U;
        lineL.assign(size, 0.0f);
        lineR.assign(size, 0.0f);
        reset();
    }

    void reset()
    {
        std::fill(lineL.begin(), lineL.end(), 0.0f);
        std::fill(lineR.begin(), lineR.end(), 0.0f);
        writePos = 0;
        fbL = fbR = 0.0f;
        rng = 0x424c4f4fu;   // "BLOO"
        for (int v = 0; v < maxVoices; ++v)
        {
            auto& voice = voices[static_cast<size_t>(v)];
            voice.phase = static_cast<double>(v) / static_cast<double>(maxVoices);
            voice.drift = 0.0f;
            voice.driftTarget = 0.0f;
        }
        smoothedTime = -1.0f;
    }

    void setVoices(int count) noexcept { numVoices = std::max(2, std::min(maxVoices, count)); }
    void setGlass(bool glass) noexcept { glassMode = glass; }
    void setTimeMs(float ms) noexcept { timeMs = std::max(1.0f, std::min(40.0f, ms)); }
    void setDepth(float d) noexcept { depth = std::max(0.0f, std::min(1.0f, d)); }
    void setRateHz(float hz) noexcept { rateHz = std::max(0.005f, std::min(20.0f, hz)); }
    void setFeedback(float f) noexcept { feedback = std::max(0.0f, std::min(0.95f, f)); }
    void setDrift(float d) noexcept { drift = std::max(0.0f, std::min(1.0f, d)); }
    void setWidth(float w) noexcept { width = std::max(0.0f, std::min(1.0f, w)); }

    /** Call once per control block: advances the voice LFOs and drift. */
    void update(int blockLength) noexcept
    {
        const float targetSamples = timeMs * 0.001f * static_cast<float>(sampleRate);
        if (smoothedTime < 0.0f)
            smoothedTime = targetSamples;
        smoothedTime += (targetSamples - smoothedTime) * 0.08f;

        const double advance = static_cast<double>(rateHz) * static_cast<double>(blockLength) / sampleRate;
        const float driftGlide = static_cast<float>(1.0f - std::exp(-static_cast<double>(blockLength) / (0.4f * sampleRate)));
        constexpr double twoPi = 6.283185307179586f;

        for (int v = 0; v < numVoices; ++v)
        {
            auto& voice = voices[static_cast<size_t>(v)];
            // Small per-voice rate offsets keep the voices from moving in lockstep.
            voice.phase += advance * (1.0f + 0.07f * static_cast<double>((v % 5) - 2));
            voice.phase -= std::floor(voice.phase);

            if (nextRandom() < static_cast<float>(blockLength) / static_cast<float>(sampleRate) * 3.0f)
                voice.driftTarget = nextRandom() * 2.0f - 1.0f;
            voice.drift += (voice.driftTarget - voice.drift) * driftGlide;

            const float spreadPos = numVoices > 1 ? static_cast<float>(v) / static_cast<float>(numVoices - 1) : 0.5f;
            float base;
            float swing;
            if (glassMode)
            {
                // Geometric spacing from 30% to 100% of TIME: metallic, resonant.
                base = smoothedTime * (0.3f * std::pow(1.0f / 0.3f, spreadPos));
                swing = base * 0.08f;
            }
            else
            {
                base = smoothedTime * (0.55f + 0.9f * spreadPos);
                swing = smoothedTime * 0.45f;
            }
            const auto lfo = static_cast<float>(std::sin(twoPi * voice.phase));
            const float offset = (lfo * depth + voice.drift * drift * 0.6f) * swing;
            voice.targetDelay = std::max(8.0f, base + offset);

            // Pan alternates sides, widening outward.
            const float side = (v % 2 == 0 ? -1.0f : 1.0f) * (0.35f + 0.65f * spreadPos);
            const float pan = side * width;
            const float angle = (pan + 1.0f) * 0.25f * 3.14159265f;
            voice.gainL = std::cos(angle);
            voice.gainR = std::sin(angle);
        }
    }

    void process(float inL, float inR, float& outL, float& outR) noexcept
    {
        const int size = static_cast<int>(lineL.size());
        if (size < 16)
        {
            outL = inL;
            outR = inR;
            return;
        }

        lineL[static_cast<size_t>(writePos)] = inL + fbL;
        lineR[static_cast<size_t>(writePos)] = inR + fbR;

        float sumL = 0.0f, sumR = 0.0f;
        for (int v = 0; v < numVoices; ++v)
        {
            auto& voice = voices[static_cast<size_t>(v)];
            // Per-sample glide toward the block target removes zipper noise.
            voice.delay += (voice.targetDelay - voice.delay) * 0.002f;
            const double d = std::min(static_cast<double>(size) - 4.0f, static_cast<double>(voice.delay));
            const float mono = (read(lineL, d, size) + read(lineR, d, size)) * 0.5f;
            sumL += mono * voice.gainL;
            sumR += mono * voice.gainR;
        }

        if (++writePos >= size)
            writePos = 0;

        const float norm = 1.41421356f / std::sqrt(static_cast<float>(numVoices));
        outL = sumL * norm;
        outR = sumR * norm;

        // Feedback comes from the voices' MEAN, not their (sqrt-normalised)
        // sum: the voices are strongly correlated, so a sum would put the loop
        // gain above 1 with many voices and the chorus would scream.
        // Glass rings harder at the same knob position.
        const float fbAmount = feedback * (glassMode ? 1.0f : 0.8f);
        const float mean = 1.41421356f / static_cast<float>(numVoices);
        fbL = std::tanh(sumL * mean * fbAmount);
        fbR = std::tanh(sumR * mean * fbAmount);
    }

private:
    struct Voice
    {
        double phase = 0.0f;
        float drift = 0.0f, driftTarget = 0.0f;
        float delay = 400.0f, targetDelay = 400.0f;
        float gainL = 0.7f, gainR = 0.7f;
    };

    float read(const std::vector<float>& line, double delay, int size) const noexcept
    {
        double pos = static_cast<double>(writePos) - delay;
        while (pos < 0.0f)
            pos += static_cast<double>(size);
        const int i0 = static_cast<int>(pos) % size;
        const int i1 = (i0 + 1) % size;
        const auto frac = static_cast<float>(pos - std::floor(pos));
        return line[static_cast<size_t>(i0)] + (line[static_cast<size_t>(i1)] - line[static_cast<size_t>(i0)]) * frac;
    }

    float nextRandom() noexcept
    {
        rng ^= rng << 13;
        rng ^= rng >> 17;
        rng ^= rng << 5;
        return static_cast<float>(rng & 0xffffffU) / 16777216.0f;
    }

    double sampleRate = 44100.0f;
    std::vector<float> lineL, lineR;
    int writePos = 0;
    std::array<Voice, maxVoices> voices {};
    int numVoices = 6;
    bool glassMode = false;
    float timeMs = 12.0f;
    float depth = 0.4f;
    float rateHz = 0.4f;
    float feedback = 0.0f;
    float drift = 0.3f;
    float width = 0.8f;
    float smoothedTime = -1.0f;
    float fbL = 0.0f, fbR = 0.0f;
    std::uint32_t rng = 0x424c4f4fu;
};

} // namespace Pollen
