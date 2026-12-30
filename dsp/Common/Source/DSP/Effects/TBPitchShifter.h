// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace Tweakbench
{

/**
 * TBPitchShifter - a dual-head delay-line pitch shifter, safe inside a
 * feedback loop.
 *
 * Two read heads sweep a short window behind the write head at a speed set by
 * the pitch ratio and cross-fade with complementary sin^2 / cos^2 windows, so
 * their gains always sum to exactly 1. There is no look-ahead and no FFT: the
 * shifter adds only the window's average delay (about half of it), which is
 * what lets a shimmer reverb or a pitched echo put it inside the loop without
 * the loop's timing drifting.
 *
 * At a ratio of 1 the heads stand still and the output is the input delayed
 * by a constant amount - the shifter is transparent apart from that delay.
 *
 * Mono. Use one per channel.
 */
class TBPitchShifter
{
public:
    void prepare(double newSampleRate, double maxWindowSeconds = 0.2f)
    {
        sampleRate = newSampleRate > 0.0f ? newSampleRate : 44100.0f;
        const auto size = static_cast<size_t>(std::ceil(maxWindowSeconds * sampleRate)) + 8U;
        buffer.assign(size, 0.0f);
        setWindowMs(windowMs);
        reset();
    }

    void reset()
    {
        std::fill(buffer.begin(), buffer.end(), 0.0f);
        writePos = 0;
        phase = 0.0f;
    }

    /** Shift in semitones; clamped to +-36. */
    void setSemitones(float semitones)
    {
        const float clamped = std::max(-36.0f, std::min(36.0f, semitones));
        ratio = std::pow(2.0f, static_cast<double>(clamped) / 12.0f);
    }

    void setRatio(double newRatio) { ratio = std::max(0.125f, std::min(8.0f, newRatio)); }
    double getRatio() const noexcept { return ratio; }

    /** Window length. Longer is smoother on pads, shorter is tighter on transients. */
    void setWindowMs(float ms)
    {
        windowMs = std::max(10.0f, std::min(180.0f, ms));
        const double maxWindow = static_cast<double>(buffer.size()) - 4.0f;
        windowSamples = std::max(16.0f, std::min(maxWindow, static_cast<double>(windowMs) * 0.001f * sampleRate));
    }

    float process(float input) noexcept
    {
        if (buffer.empty())
            return input;

        const int size = static_cast<int>(buffer.size());
        buffer[static_cast<size_t>(writePos)] = input;

        // The delay changes by (1 - ratio) samples per sample: a ratio above 1
        // makes the heads catch up with the write head, i.e. read faster.
        phase += (1.0f - ratio) / windowSamples;
        phase -= std::floor(phase);

        const double phaseB = phase + 0.5f - std::floor(phase + 0.5f);
        const float a = readHead(phase, size);
        const float b = readHead(phaseB, size);

        constexpr double pi = 3.14159265358979323846f;
        const auto gainA = static_cast<float>(std::sin(pi * phase));
        const auto gainB = static_cast<float>(std::sin(pi * phaseB));

        if (++writePos >= size)
            writePos = 0;

        return a * gainA * gainA + b * gainB * gainB;
    }

private:
    float readHead(double headPhase, int size) const noexcept
    {
        const double delay = 2.0f + headPhase * windowSamples;
        double readPos = static_cast<double>(writePos) - delay;
        while (readPos < 0.0f)
            readPos += static_cast<double>(size);

        const int i0 = static_cast<int>(readPos) % size;
        const int i1 = (i0 + 1) % size;
        const auto frac = static_cast<float>(readPos - std::floor(readPos));
        return buffer[static_cast<size_t>(i0)]
             + (buffer[static_cast<size_t>(i1)] - buffer[static_cast<size_t>(i0)]) * frac;
    }

    double sampleRate = 44100.0f;
    std::vector<float> buffer;
    int writePos = 0;
    double phase = 0.0f;
    double ratio = 1.0f;
    float windowMs = 80.0f;
    double windowSamples = 3528.0f;
};

} // namespace Tweakbench
