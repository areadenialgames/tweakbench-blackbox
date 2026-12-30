// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cmath>

namespace Tweakbench::ADAA
{

/**
 * First-order antiderivative anti-aliasing (ADAA1) for memoryless waveshapers.
 *
 * Given a shaper f with antiderivative F, the anti-aliased output for the
 * input pair (x[n-1], x[n]) is the secant of F over that interval:
 *
 *     y[n] = (F(x[n]) - F(x[n-1])) / (x[n] - x[n-1])
 *
 * which equals the mean of f over the interval and so suppresses the
 * harmonics a bare f would fold back below Nyquist. When the interval is
 * narrower than kEpsilon the quotient is ill-conditioned and the exact
 * midpoint value f((x[n] + x[n-1]) / 2) is used instead. Every shaper in
 * this file has F(0) = 0, so a freshly reset history of x[n-1] = 0 needs no
 * priming. The arithmetic is double so the difference of two F values near
 * their |x| - ln 2 asymptote keeps enough digits to divide by a small step.
 *
 * ADAA1 averages over one sample and so carries half a sample of delay and,
 * in the linear region, the response of (1 + z^-1) / 2. Callers that mix the
 * shaped signal with an unshaped copy should expect that.
 */
inline constexpr double kEpsilon = 1.0e-5f;

/** Inputs beyond this are clamped: tanh is exactly +/-1 there in float. */
inline constexpr double kInputLimit = 32.0f;

/** Bounds the ADAA input: non-finite values become 0, large ones saturate. */
inline double sanitise(double x) noexcept
{
    if (std::isnan(x))
        return 0.0f;
    if (x > kInputLimit)
        return kInputLimit;
    if (x < -kInputLimit)
        return -kInputLimit;
    return x;
}

/**
 * log(cosh(x)), the antiderivative of tanh, in the overflow-safe form
 * |x| - ln 2 + log1p(exp(-2|x|)). Finite for every finite x.
 */
inline double logCosh(double x) noexcept
{
    const double magnitude = std::abs(x);
    return magnitude - 0.69314718055994530942f + std::log1p(std::exp(-2.0f * magnitude));
}

/**
 * Generic ADAA1 step. `antiderivative` and `shaper` are callables on double;
 * `previous` is the caller's per-channel x[n-1], already sanitised. The
 * caller stores `current` as the next `previous`.
 */
template <typename Antiderivative, typename Shaper>
inline double firstOrder(double previous, double current,
                         Antiderivative&& antiderivative, Shaper&& shaper) noexcept
{
    const double step = current - previous;
    if (std::abs(step) < kEpsilon)
        return shaper(0.5f * (current + previous));
    return (antiderivative(current) - antiderivative(previous)) / step;
}

/** ADAA1 tanh(k * x) for a fixed slope k > 0 (k = 1 is plain tanh). */
inline double scaledTanh(double previous, double current, double k) noexcept
{
    return firstOrder(previous, current,
                      [k](double x) { return logCosh(k * x) / k; },
                      [k](double x) { return std::tanh(k * x); });
}

/**
 * ADAA1 for an asymmetric shaper: gainPositive * tanh(kPositive * x) for
 * x >= 0 and gainNegative * tanh(kNegative * x) for x < 0. Both halves are 0
 * at the origin, so the piecewise antiderivative is continuous.
 */
inline double asymmetricTanh(double previous, double current,
                             double kPositive, double gainPositive,
                             double kNegative, double gainNegative) noexcept
{
    return firstOrder(previous, current,
                      [=](double x)
                      {
                          return x >= 0.0f ? gainPositive * logCosh(kPositive * x) / kPositive
                                          : gainNegative * logCosh(kNegative * x) / kNegative;
                      },
                      [=](double x)
                      {
                          return x >= 0.0f ? gainPositive * std::tanh(kPositive * x)
                                          : gainNegative * std::tanh(kNegative * x);
                      });
}

} // namespace Tweakbench::ADAA
