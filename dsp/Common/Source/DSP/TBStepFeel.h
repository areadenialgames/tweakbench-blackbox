// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Tweakbench
{
namespace StepFeel
{

inline constexpr float kStraightSwing = 50.0f;
inline constexpr float kMinSwing = 50.0f;
inline constexpr float kMaxSwing = 75.0f;

inline bool isStraight(float swingPercent) noexcept
{
    return !(swingPercent > kStraightSwing);   // also true for NaN
}

/** The on-beat step's share of a pair, 0.5..0.75. */
inline double firstShare(float swingPercent) noexcept
{
    return static_cast<double>(std::clamp(swingPercent, kMinSwing, kMaxSwing)) / 100.0f;
}

/** How long `stepIndex` lasts, in the caller's unit (samples, beats...).
    Exactly `straightLength` at 50 %. */
inline double stepLength(int stepIndex, double straightLength, float swingPercent) noexcept
{
    if (isStraight(swingPercent))
        return straightLength;
    const double first = firstShare(swingPercent);
    const bool onBeat = (stepIndex % 2 + 2) % 2 == 0;
    return straightLength * 2.0f * (onBeat ? first : 1.0f - first);
}

/** Straight step position -> swung step position. A playhead at straight
    position p (in steps, any origin with step 0 on-beat) is at the returned
    position on the swung grid: the integer part is the step that is playing,
    the fraction how far through it. Exactly `straightSteps` at 50 %. */
inline double swungPosition(double straightSteps, float swingPercent) noexcept
{
    if (isStraight(swingPercent))
        return straightSteps;
    const double first = firstShare(swingPercent);
    const double pair = std::floor(straightSteps / 2.0f);
    const double within = straightSteps - pair * 2.0f;          // 0..2 straight steps
    const double firstLen = 2.0f * first;                        // straight steps the on-beat step takes
    const double swung = within < firstLen ? within / firstLen
                                           : 1.0f + (within - firstLen) / (2.0f - firstLen);
    return pair * 2.0f + swung;
}

/** Swung step position -> straight position (the inverse of swungPosition):
    where on the straight grid a swung step boundary falls. */
inline double straightPosition(double swungSteps, float swingPercent) noexcept
{
    if (isStraight(swingPercent))
        return swungSteps;
    const double first = firstShare(swingPercent);
    const double pair = std::floor(swungSteps / 2.0f);
    const double within = swungSteps - pair * 2.0f;
    const double firstLen = 2.0f * first;
    const double straight = within < 1.0f ? within * firstLen
                                         : firstLen + (within - 1.0f) * (2.0f - firstLen);
    return pair * 2.0f + straight;
}

/** Display text for a swing parameter ("50%", "66%", "75%"). */
inline int displayPercent(float swingPercent) noexcept
{
    return static_cast<int>(std::lround(std::clamp(swingPercent, kMinSwing, kMaxSwing)));
}

//==============================================================================
// Chance

inline constexpr float kAlwaysChance = 100.0f;

inline std::uint64_t mix64(std::uint64_t x) noexcept
{
    // splitmix64 finaliser
    x += 0x9e3779b97f4a7c15ull;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    return x ^ (x >> 31);
}

/** A uniform number in [0, 100) for this lane and absolute step. */
inline float rollPercent(std::uint64_t seed, int lane, std::int64_t absoluteStep) noexcept
{
    const auto key = seed
                   ^ (static_cast<std::uint64_t>(static_cast<std::uint32_t>(lane)) << 48)
                   ^ static_cast<std::uint64_t>(absoluteStep);
    const auto bits = mix64(key) >> 40;                                // 24 bits
    return static_cast<float>(static_cast<double>(bits) * (100.0f / 16777216.0f));
}

/** Whether a step with `chancePercent` fires on this pass. 100 % (or more)
    always fires without rolling (as does a NaN: the neutral value); 0 % never
    fires. */
inline bool fires(float chancePercent, std::uint64_t seed, int lane, std::int64_t absoluteStep) noexcept
{
    if (!(chancePercent < kAlwaysChance))
        return true;
    if (!(chancePercent > 0.0f))
        return false;
    return rollPercent(seed, lane, absoluteStep) < chancePercent;
}

} // namespace StepFeel
} // namespace Tweakbench
