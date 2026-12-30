// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace Throb
{

inline constexpr int kNumPoints = 128;
using CurveTable = std::array<float, kNumPoints>;

enum class Shape : int
{
    pump = 0,     // classic sidechain duck: hard drop, exponential recovery
    pumpSoft,     // slower recovery
    pumpHold,     // held at the floor, then a fast recovery
    rampUp,
    rampDown,
    gate,         // open for the first half of the cell
    gateShort,    // open for the first quarter
    pluck,        // open, exponential decay to the floor
    triangle,     // 1 -> floor -> 1
    sine,         // 1 -> floor -> 1, cosine
    swell,        // slow cubic rise
    open,         // flat at 1 (erases a cell)
    closed,       // flat at the floor
    count
};

inline constexpr int kNumShapes = static_cast<int>(Shape::count);

inline const char* shapeName(Shape shape) noexcept
{
    switch (shape)
    {
        case Shape::pump:      return "Pump";
        case Shape::pumpSoft:  return "Soft Pump";
        case Shape::pumpHold:  return "Hold Pump";
        case Shape::rampUp:    return "Ramp Up";
        case Shape::rampDown:  return "Ramp Down";
        case Shape::gate:      return "Gate";
        case Shape::gateShort: return "Short Gate";
        case Shape::pluck:     return "Pluck";
        case Shape::triangle:  return "Triangle";
        case Shape::sine:      return "Sine";
        case Shape::swell:     return "Swell";
        case Shape::open:      return "Open";
        case Shape::closed:    return "Closed";
        case Shape::count:     break;
    }
    return "";
}

/** Gate-type shapes measure their duty against the cell length, so they use a
    half-open cell position; every other shape hits both endpoints exactly. */
inline bool shapeUsesHalfOpenCell(Shape shape) noexcept
{
    return shape == Shape::gate || shape == Shape::gateShort;
}

inline float normalisedRecovery(float t, float rate) noexcept
{
    return (1.0f - std::exp(-rate * t)) / (1.0f - std::exp(-rate));
}

/** Shape value for a position t in [0, 1] inside one cell. Returns [0, 1]. */
inline float shapeValue(Shape shape, float t) noexcept
{
    constexpr float twoPi = 6.283185307179586f;
    t = std::clamp(t, 0.0f, 1.0f);

    switch (shape)
    {
        case Shape::pump:      return normalisedRecovery(t, 5.0f);
        case Shape::pumpSoft:  return normalisedRecovery(t, 2.2f);
        case Shape::pumpHold:  return t < 0.14f ? 0.0f
                                                : normalisedRecovery((t - 0.14f) / 0.86f, 6.0f);
        case Shape::rampUp:    return t;
        case Shape::rampDown:  return 1.0f - t;
        case Shape::gate:      return t < 0.5f ? 1.0f : 0.0f;
        case Shape::gateShort: return t < 0.25f ? 1.0f : 0.0f;
        case Shape::pluck:     return 1.0f - normalisedRecovery(t, 4.5f);
        case Shape::triangle:  return std::abs(2.0f * t - 1.0f);
        case Shape::sine:      return 0.5f + 0.5f * std::cos(twoPi * t);
        case Shape::swell:     return t * t * t;
        case Shape::open:      return 1.0f;
        case Shape::closed:    return 0.0f;
        case Shape::count:     break;
    }
    return 1.0f;
}

/** First table point of a cell; cell == cellsPerCycle gives kNumPoints. */
inline int cellStartPoint(int cell, int cellsPerCycle) noexcept
{
    const float exact = static_cast<float>(cell) * static_cast<float>(kNumPoints)
                        / static_cast<float>(std::max(1, cellsPerCycle));
    return std::clamp(static_cast<int>(std::lround(exact)), 0, kNumPoints);
}

/**
 * Write one shape into one grid cell. The shape spans [floorLevel, 1], so a
 * floor of 0 is the full-depth shape and a floor of 0.5 dips half as far.
 */
inline void stampCell(CurveTable& table, int cell, int cellsPerCycle, Shape shape,
                      float floorLevel) noexcept
{
    cellsPerCycle = std::clamp(cellsPerCycle, 1, kNumPoints);
    cell = std::clamp(cell, 0, cellsPerCycle - 1);
    floorLevel = std::clamp(floorLevel, 0.0f, 1.0f);

    const int first = cellStartPoint(cell, cellsPerCycle);
    const int last = cellStartPoint(cell + 1, cellsPerCycle);   // exclusive
    const int length = last - first;
    if (length <= 0)
        return;

    const bool halfOpen = shapeUsesHalfOpenCell(shape) || length < 2;
    const float divisor = halfOpen ? static_cast<float>(length)
                                   : static_cast<float>(length - 1);

    for (int i = 0; i < length; ++i)
    {
        const float t = static_cast<float>(i) / divisor;
        table[static_cast<size_t>(first + i)] =
            floorLevel + (1.0f - floorLevel) * shapeValue(shape, t);
    }
}

/** Repeat one shape across the whole cycle. */
inline void fillCurve(CurveTable& table, Shape shape, int cellsPerCycle,
                      float floorLevel) noexcept
{
    cellsPerCycle = std::clamp(cellsPerCycle, 1, kNumPoints);
    for (int cell = 0; cell < cellsPerCycle; ++cell)
        stampCell(table, cell, cellsPerCycle, shape, floorLevel);
}

/** The shape a fresh instance opens with: one full-depth pump per cycle. */
inline CurveTable defaultCurve() noexcept
{
    CurveTable table {};
    fillCurve(table, Shape::pump, 1, 0.0f);
    return table;
}

inline float curveMean(const CurveTable& table) noexcept
{
    float sum = 0.0f;
    for (const float value : table)
        sum += value;
    return sum / static_cast<float>(kNumPoints);
}

} // namespace Throb
