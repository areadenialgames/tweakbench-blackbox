// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cmath>
#include <cstddef>
#include "DSP/Effects/TBTapeDelay.h"
#include "DSP/Effects/TBSpringReverb.h"
#include "DSP/Utilities/TBTransferCurves.h"
#include "Samples/TapeHissSamples.h"

class MaelcumEngine
{
public:
    /** The APVTS values, plain units. */
    struct Params
    {
        bool syncMode = false;
        int beatSyncIndex = 3;
        float timeSeconds = 0.3f;
        int mode = 0;
        float feedback = 0.4f;
        float mix = 0.5f;
        float grain = 0.0f;
        float wowFlutter = 0.3f;
        int tapeAgeIndex = 1;
        float reverbMix = 0.3f;
    };

    static float beatSyncMultiplier(int index)
    {
        struct multipliers_table { static constexpr size_t size() { return 15; } constexpr float operator[](size_t i) const { return i == 0 ? float(4.0f) : i == 1 ? float(3.0f) : i == 2 ? float(2.0f) : i == 3 ? float(1.0f) : i == 4 ? float(0.5f) : i == 5 ? float(1.0f/3.0f) : i == 6 ? float(0.25f) : i == 7 ? float(1.0f/6.0f) : i == 8 ? float(0.125f) : i == 9 ? float(1.0f/12.0f) : i == 10 ? float(0.0625f) : i == 11 ? float(1.0f/24.0f) : i == 12 ? float(0.03125f) : i == 13 ? float(0.015625f) : float(0.0078125f); } }; static constexpr multipliers_table multipliers {};
        if (index >= 0 && index < 15) return multipliers[index];
        return 0.25f;
    }

    void prepare(double sampleRate, int samplesPerBlock)
    {
        tapeDelay.prepare(sampleRate, samplesPerBlock);
        springReverb.prepare(sampleRate, samplesPerBlock);

        // Calculate resample ratio for tape hiss (sample is 44100Hz)
        hissResampleRatio = static_cast<float>(TapeHiss::SAMPLE_RATE) / static_cast<float>(sampleRate);
        hissPlaybackPos = 0;
    }

    void reset()
    {
        tapeDelay.reset();
        springReverb.reset();
    }

    /** Delay time and the tape settings. In sync mode the time only moves
        when the host reports a tempo (it holds its last value otherwise). */
    void setParams(const Params& p, bool hasBpm, double bpm)
    {
        // Set delay time based on sync mode
        if (p.syncMode)
        {
            if (hasBpm)
                tapeDelay.setDelayTimeSync(bpm, beatSyncMultiplier(p.beatSyncIndex));
        }
        else
        {
            // Manual mode - seconds knob controls delay time directly
            tapeDelay.setDelayTimeMs(p.timeSeconds * 1000.0f);
        }

        tapeDelay.setMode(p.mode);
        tapeDelay.setFeedback(p.feedback);
        tapeDelay.setMix(p.mix);
        tapeDelay.setTapeNoise(p.grain);
        tapeDelay.setWowFlutter(p.wowFlutter);

        switch (p.tapeAgeIndex)
        {
            case 0: tapeDelay.setTapeAge(TBTapeDelay::TapeAge::New); break;
            case 1: tapeDelay.setTapeAge(TBTapeDelay::TapeAge::Used); break;
            case 2: tapeDelay.setTapeAge(TBTapeDelay::TapeAge::Old); break;
        }
    }

    void process(float* left, float* right, int numSamples, const Params& p, bool isPlaying, bool monoHiss)
    {
        tapeDelay.process(left, right, numSamples);

        // Process spring reverb if mode has reverb active
        if (tapeDelay.isReverbActive() && p.reverbMix > 0.0f)
        {
            springReverb.setMix(p.reverbMix);
            springReverb.process(left, right, numSamples);
        }

        // Add tape hiss scaled by grain parameter (only when transport is playing)
        if (p.grain > 0.0f && isPlaying)
        {
            const float hissLevel = p.grain * 0.15f; // Scale hiss volume
            for (int i = 0; i < numSamples; ++i)
            {
                // Linear interpolation for resampling
                float floatPos = static_cast<float>(hissPlaybackPos) * hissResampleRatio;
                size_t pos0 = static_cast<size_t>(floatPos) % TapeHiss::NUM_SAMPLES;
                size_t pos1 = (pos0 + 1) % TapeHiss::NUM_SAMPLES;
                float frac = floatPos - std::floor(floatPos);

                float hissL = TapeHiss::LEFT_CHANNEL[pos0] * (1.0f - frac) + TapeHiss::LEFT_CHANNEL[pos1] * frac;
                float hissR = TapeHiss::RIGHT_CHANNEL[pos0] * (1.0f - frac) + TapeHiss::RIGHT_CHANNEL[pos1] * frac;

                if (monoHiss)
                {
                    left[i] += (hissL + hissR) * 0.5f * hissLevel;
                    right[i] += (hissL + hissR) * 0.5f * hissLevel;
                }
                else
                {
                    left[i] += hissL * hissLevel;
                    right[i] += hissR * hissLevel;
                }

                hissPlaybackPos++;
                if (hissPlaybackPos >= static_cast<size_t>(TapeHiss::NUM_SAMPLES / hissResampleRatio))
                    hissPlaybackPos = 0;
            }
        }
        else if (!isPlaying)
        {
            // Reset hiss position when stopped
            hissPlaybackPos = 0;
        }
    }

    // Final output safety limiter. The wet/reverb bounds cannot catch a hot DRY
    // signal passing through a non-reverb mode (the dry path is deliberately not
    // limited inside the tape delay), and hosts routinely feed levels above full
    // scale. This transparent-below-the-knee limiter guarantees the output never
    // overloads regardless of input level, mode, sample rate, or randomized
    // patch — normal-level signal (|x| <= knee) passes untouched.
    static float limit(float sample) noexcept
    {
        return std::isfinite(sample)
            ? Tweakbench::TransferCurves::identityKneeLimit(sample, 0.90f, 0.99f)
            : 0.0f;
    }

    bool isReverbActive() const { return tapeDelay.isReverbActive(); }

private:
    TBTapeDelay tapeDelay;
    TBSpringReverb springReverb;

    // Tape hiss sample playback
    size_t hissPlaybackPos = 0;
    float hissResampleRatio = 1.0f;
};
