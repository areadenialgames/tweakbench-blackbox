// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace Tweakbench
{

class TBFreezeBuffer
{
public:
    static constexpr int maxGrains = 48;

    struct GrainView
    {
        float position = 0.0f;   // 0..1 across the region, oldest to newest
        float level = 0.0f;      // window value now
        float pan = 0.0f;        // -1..1
        bool reversed = false;
    };

    void prepare(double newSampleRate, double maxSeconds = 10.0f)
    {
        sampleRate = newSampleRate > 0.0f ? newSampleRate : 44100.0f;
        const auto size = static_cast<size_t>(std::ceil(maxSeconds * sampleRate)) + 16U;
        bufferL.assign(size, 0.0f);
        bufferR.assign(size, 0.0f);
        reset();
    }

    void reset()
    {
        std::fill(bufferL.begin(), bufferL.end(), 0.0f);
        std::fill(bufferR.begin(), bufferR.end(), 0.0f);
        writePos = 0;
        recorded = 0;
        frozen = false;
        frozenEnd = 0;
        samplesToNextGrain = 0.0f;
        rngState = seed;
        for (auto& grain : grains)
            grain.active = false;
    }

    void setSeed(std::uint32_t newSeed) { seed = newSeed == 0U ? 0x9E3779B9u : newSeed; rngState = seed; }

    /** Freeze or release. Freezing pins the region to the last regionSeconds recorded. */
    void setFrozen(bool shouldFreeze) noexcept
    {
        if (shouldFreeze == frozen)
            return;
        frozen = shouldFreeze;
        if (frozen)
            frozenEnd = writePos;
    }
    bool isFrozen() const noexcept { return frozen; }

    void setRegionSeconds(float seconds) noexcept
    {
        const double maxRegion = static_cast<double>(bufferL.size()) / sampleRate - 1.0f;
        regionSeconds = std::max(0.05f, std::min(std::max(0.1f, maxRegion), static_cast<double>(seconds)));
    }
    void setDensity(float grainsPerSecond) noexcept { density = std::max(0.5f, std::min(80.0f, grainsPerSecond)); }
    void setGrainMs(float ms) noexcept { grainMs = std::max(10.0f, std::min(1000.0f, ms)); }
    void setSpray(float amount) noexcept { spray = clamp01(amount); }
    void setReverseChance(float chance) noexcept { reverseChance = clamp01(chance); }
    void setPitchSemitones(float semitones) noexcept
    {
        pitchRatio = std::pow(2.0f, static_cast<double>(std::max(-36.0f, std::min(36.0f, semitones))) / 12.0f);
    }
    void setStereoSpread(float amount) noexcept { stereoSpread = clamp01(amount); }

    /** Keep recording without rendering grains (the cloud is switched off,
        but a freeze pressed later should still have audio to hold). */
    void recordOnly(float inL, float inR) noexcept
    {
        const int size = static_cast<int>(bufferL.size());
        if (frozen || size < 16)
            return;
        bufferL[static_cast<size_t>(writePos)] = inL;
        bufferR[static_cast<size_t>(writePos)] = inR;
        if (++writePos >= size)
            writePos = 0;
        if (recorded < size)
            ++recorded;
    }

    void process(float inL, float inR, float& outL, float& outR) noexcept
    {
        outL = 0.0f;
        outR = 0.0f;
        const int size = static_cast<int>(bufferL.size());
        if (size < 16)
            return;

        recordOnly(inL, inR);

        samplesToNextGrain -= 1.0f;
        if (samplesToNextGrain <= 0.0f)
        {
            startGrain();
            const double interval = sampleRate / static_cast<double>(density);
            // +-40% jitter keeps a dense cloud from buzzing at the grain rate.
            samplesToNextGrain += interval * (0.6f + 0.8f * static_cast<double>(nextRandom()));
        }

        float sumL = 0.0f;
        float sumR = 0.0f;
        for (auto& grain : grains)
        {
            if (!grain.active)
                continue;

            const float window = grainWindow(grain);
            const float l = read(bufferL, grain.position, size);
            const float r = read(bufferR, grain.position, size);
            sumL += (l * grain.gainLL + r * grain.gainRL) * window;
            sumR += (r * grain.gainRR + l * grain.gainLR) * window;

            grain.position += grain.increment;
            if (grain.position < 0.0f)
                grain.position += static_cast<double>(size);
            else if (grain.position >= static_cast<double>(size))
                grain.position -= static_cast<double>(size);

            if (++grain.age >= grain.length)
                grain.active = false;
        }

        // Hann grains overlap-add to about density * length; normalise toward
        // a constant level whatever the density.
        const double overlap = static_cast<double>(density) * static_cast<double>(grainMs) * 0.001f;
        const auto norm = static_cast<float>(1.0f / std::sqrt(std::max(1.0f, overlap * 0.5f)));
        outL = sumL * norm;
        outR = sumR * norm;
    }

    /** Snapshot of active grains for a display. Returns how many were written. */
    int getGrainViews(GrainView* views, int maxViews) const noexcept
    {
        const int size = static_cast<int>(bufferL.size());
        const double regionSamples = regionSeconds * sampleRate;
        const int end = frozen ? frozenEnd : writePos;
        int count = 0;
        for (const auto& grain : grains)
        {
            if (!grain.active || count >= maxViews)
                continue;
            double back = static_cast<double>(end) - grain.position;
            while (back < 0.0f)
                back += static_cast<double>(size);
            auto& view = views[count++];
            view.position = static_cast<float>(std::max(0.0f, std::min(1.0f, 1.0f - back / regionSamples)));
            view.level = grainWindow(grain);
            view.pan = grain.pan;
            view.reversed = grain.increment < 0.0f;
        }
        return count;
    }

private:
    struct Grain
    {
        bool active = false;
        double position = 0.0f;
        double increment = 1.0f;
        int age = 0;
        int length = 1;
        float pan = 0.0f;
        float gainLL = 1.0f, gainRL = 0.0f, gainRR = 1.0f, gainLR = 0.0f;
    };

    static float clamp01(float v) noexcept { return std::max(0.0f, std::min(1.0f, v)); }

    static float grainWindow(const Grain& grain) noexcept
    {
        constexpr double pi = 3.14159265358979323846f;
        const double x = static_cast<double>(grain.age) / static_cast<double>(grain.length);
        const auto s = static_cast<float>(std::sin(pi * x));
        return s * s;
    }

    static float read(const std::vector<float>& buffer, double position, int size) noexcept
    {
        const int i0 = static_cast<int>(position) % size;
        const int i1 = (i0 + 1) % size;
        const auto frac = static_cast<float>(position - std::floor(position));
        return buffer[static_cast<size_t>(i0)]
             + (buffer[static_cast<size_t>(i1)] - buffer[static_cast<size_t>(i0)]) * frac;
    }

    float nextRandom() noexcept
    {
        // xorshift32: cheap, seeded, identical on every platform.
        rngState ^= rngState << 13;
        rngState ^= rngState >> 17;
        rngState ^= rngState << 5;
        return static_cast<float>(rngState & 0xffffffU) / 16777216.0f;
    }

    void startGrain() noexcept
    {
        const int size = static_cast<int>(bufferL.size());
        Grain* slot = nullptr;
        for (auto& grain : grains)
            if (!grain.active) { slot = &grain; break; }
        if (slot == nullptr)
            return;

        const int length = std::max(16, static_cast<int>(static_cast<double>(grainMs) * 0.001f * sampleRate));
        const double travel = static_cast<double>(length) * pitchRatio;
        const double available = static_cast<double>(std::min(recorded, size - 4));
        const double region = std::min(regionSeconds * sampleRate, available);
        if (region < travel + 8.0f)
            return;   // not enough audio recorded yet

        const int end = frozen ? frozenEnd : writePos;
        const double guard = frozen ? 2.0f : travel + 64.0f;

        // Spray 0 = always the newest audio; 1 = anywhere in the region.
        const double span = std::max(0.0f, region - travel - guard);
        const double back = guard + static_cast<double>(spray) * span * static_cast<double>(nextRandom())
                          + (1.0f - static_cast<double>(spray)) * std::min(span, 0.02f * sampleRate);

        const bool reversed = nextRandom() < reverseChance;
        double start = static_cast<double>(end) - back - (reversed ? 0.0f : travel);
        while (start < 0.0f)
            start += static_cast<double>(size);

        slot->active = true;
        slot->position = start;
        slot->increment = reversed ? -pitchRatio : pitchRatio;
        slot->age = 0;
        slot->length = length;

        const float pan = (nextRandom() * 2.0f - 1.0f) * stereoSpread;
        slot->pan = pan;
        // Equal-power pan of each channel; mono content stays centred at 0.
        const float angle = (pan + 1.0f) * 0.25f * 3.14159265f;
        const float left = std::cos(angle) * 1.41421356f;
        const float right = std::sin(angle) * 1.41421356f;
        slot->gainLL = std::min(1.0f, left);
        slot->gainRR = std::min(1.0f, right);
        slot->gainRL = pan < 0.0f ? -pan * 0.5f : 0.0f;
        slot->gainLR = pan > 0.0f ? pan * 0.5f : 0.0f;
    }

    double sampleRate = 44100.0f;
    std::vector<float> bufferL, bufferR;
    int writePos = 0;
    int recorded = 0;
    bool frozen = false;
    int frozenEnd = 0;

    double regionSeconds = 2.0f;
    float density = 12.0f;
    float grainMs = 180.0f;
    float spray = 0.5f;
    float reverseChance = 0.0f;
    double pitchRatio = 1.0f;
    float stereoSpread = 0.6f;

    double samplesToNextGrain = 0.0f;
    std::uint32_t seed = 0x504f4c4eu;   // "POLN"
    std::uint32_t rngState = 0x504f4c4eu;
    std::array<Grain, maxGrains> grains {};
};

} // namespace Tweakbench
