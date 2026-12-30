// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstdint>

namespace Tweakbench {

class TBDeterministicRandom {
public:
    explicit TBDeterministicRandom(std::uint64_t seed) noexcept
        : state(seed)
    {
    }

    std::uint64_t nextUInt64() noexcept
    {
        // SplitMix64. Unsigned wraparound is intentional and defined.
        std::uint64_t value = (state += 0x9e3779b97f4a7c15ULL);
        value = (value ^ (value >> 30U)) * 0xbf58476d1ce4e5b9ULL;
        value = (value ^ (value >> 27U)) * 0x94d049bb133111ebULL;
        return value ^ (value >> 31U);
    }

    float nextUnitFloat() noexcept
    {
        // Use exactly 24 random bits so the float conversion is exact.
        constexpr float scale = 1.0f / 16777216.0f;
        return static_cast<float>(nextUInt64() >> 40U) * scale;
    }

    double nextUnitDouble() noexcept
    {
        // Use 53 random bits, matching the precision of a double mantissa.
        constexpr double scale = 1.0f / 9007199254740992.0f;
        return static_cast<double>(nextUInt64() >> 11U) * scale;
    }

    /** Uniform integer in [0, count). Returns 0 for count <= 1. */
    int nextInt(int count) noexcept
    {
        if (count <= 1)
            return 0;
        return static_cast<int>(nextUInt64() % static_cast<std::uint64_t>(count));
    }

    /** Uniform integer in [low, high] inclusive. */
    int nextIntInRange(int low, int high) noexcept
    {
        if (high <= low)
            return low;
        return low + nextInt(high - low + 1);
    }

    /** True with the given probability. */
    bool chance(float probability) noexcept
    {
        return nextUnitFloat() < probability;
    }

    /**
     * Weighted pick: returns an index in [0, count) proportional to weights[i].
     * Weights of zero are never chosen. Returns -1 if every weight is zero.
     */
    template <typename WeightFn>
    int pickWeighted(int count, WeightFn weightOf) noexcept
    {
        std::uint64_t total = 0;
        for (int i = 0; i < count; ++i)
            total += static_cast<std::uint64_t>(weightOf(i));
        if (total == 0)
            return -1;
        std::uint64_t roll = nextUInt64() % total;
        for (int i = 0; i < count; ++i)
        {
            const auto w = static_cast<std::uint64_t>(weightOf(i));
            if (roll < w)
                return i;
            roll -= w;
        }
        return count - 1;
    }

    /** Derive an independent child stream from a seed and a salt (FNV-style mix). */
    static std::uint64_t deriveSeed(std::uint64_t seed, std::uint64_t salt) noexcept
    {
        std::uint64_t value = seed ^ (salt + 0x9e3779b97f4a7c15ULL + (seed << 6U) + (seed >> 2U));
        value = (value ^ (value >> 30U)) * 0xbf58476d1ce4e5b9ULL;
        value = (value ^ (value >> 27U)) * 0x94d049bb133111ebULL;
        return value ^ (value >> 31U);
    }

private:
    std::uint64_t state;
};

} // namespace Tweakbench
