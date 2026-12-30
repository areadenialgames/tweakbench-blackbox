// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace Throb
{

/** The three things a curve can drive. Also the curve editor's tab index. */
enum class Target : int { volume = 0, filter, pan };
inline constexpr int kNumTargets = 3;

inline const char* targetName(Target target) noexcept
{
    switch (target)
    {
        case Target::volume: return "VOL";
        case Target::filter: return "FILTER";
        case Target::pan:    return "PAN";
    }
    return "";
}

} // namespace Throb

namespace Throb::Params
{

// ---------------------------------------------------------------------------
// Ids, in declaration order (see ThrobParameters.h).

inline constexpr const char* rate       = "rate";
inline constexpr const char* phase      = "phase";
inline constexpr const char* swing      = "swing";
inline constexpr const char* smooth     = "smooth";
inline constexpr const char* trigMode   = "trig_mode";
inline constexpr const char* trigSource = "trig_source";
inline constexpr const char* trigSens   = "trig_sens";
inline constexpr const char* volDepth   = "vol_depth";
inline constexpr const char* volXover   = "vol_xover";
inline constexpr const char* filtLink   = "filt_link";
inline constexpr const char* filtDepth  = "filt_depth";
inline constexpr const char* filtCutoff = "filt_cutoff";
inline constexpr const char* filtReso   = "filt_reso";
inline constexpr const char* filtType   = "filt_type";
inline constexpr const char* panLink    = "pan_link";
inline constexpr const char* panDepth   = "pan_depth";
inline constexpr const char* mix        = "mix";
inline constexpr const char* output     = "output";

/** Main controls, in declaration order. */
inline constexpr int kNumMainParameters = 18;

inline const char* curvePrefix(Target target) noexcept
{
    switch (target)
    {
        case Target::volume: return "curve_";
        case Target::filter: return "fcurve_";
        case Target::pan:    return "pcurve_";
    }
    return "curve_";
}

/** The link switch for a target, or nullptr for VOLUME (it is the source). */
inline const char* linkId(Target target) noexcept
{
    switch (target)
    {
        case Target::volume: return nullptr;
        case Target::filter: return filtLink;
        case Target::pan:    return panLink;
    }
    return nullptr;
}

inline float normalisedChoice(int index, int numChoices)
{
    return numChoices > 1 ? static_cast<float>(index) / static_cast<float>(numChoices - 1) : 0.0f;
}

// ---------------------------------------------------------------------------
// Rate: the length of one pass through the curve.

inline constexpr int kNumRates = 16, kDefaultRateIndex = 8;
inline float rateQuarterNotes(int i) { return i == 0 ? .125f : i == 1 ? 1.f/6.f : i == 2 ? .25f : i == 3 ? .375f : i == 4 ? 1.f/3.f : i == 5 ? .5f : i == 6 ? .75f : i == 7 ? 2.f/3.f : i == 8 ? 1.f : i == 9 ? 1.5f : i == 10 ? 4.f/3.f : i == 11 ? 2.f : i == 12 ? 3.f : i == 13 ? 4.f : i == 14 ? 8.f : 16.f; }

/**
 * XOVER: the volume target only ducks below this frequency. At or above
 * kXoverFullHz the split is bypassed and the whole signal is ducked ("FULL").
 */
inline constexpr float kXoverFullHz = 18000.0f;

inline float xoverNormalised(float hz) noexcept
{
    constexpr float start = 60.0f, end = 20000.0f, centre = 500.0f;
    const float skew = std::log(0.5f) / std::log((centre - start) / (end - start));
    float proportion = (hz - start) / (end - start);
    proportion = proportion < 0.0f ? 0.0f : (1.0f < proportion ? 1.0f : proportion);
    return std::pow(proportion, skew);
}

/** FILTER depth of +/-1 sweeps this many octaves. */
inline constexpr float kFilterDepthOctaves = 6.0f;

} // namespace Throb::Params
