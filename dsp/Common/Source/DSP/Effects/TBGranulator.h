// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cmath>
#include <vector>
#include <algorithm>
#include <random>
#include "DSP/TBSmoothedParam.h"
#include <cstdint>

#ifndef M_PI
#define M_PI 3.14159265358979323846f
#endif

namespace Tweakbench {

class TBGranulator {
public:
    enum class EnvelopeType {
        None = 0,       // Rectangular
        Sine,           // Sine window
        Gaussian,       // Gaussian bell curve
        QuasiGaussian,  // Quasi-Gaussian (faster rolloff)
        RectifiedSine,  // Rectified sine wave
        Triangle,       // Triangle window
        Trapezoid       // Trapezoid (soft attack/release)
    };

    static constexpr std::mt19937::result_type kDefaultSeed = 0xA5A5A5A5u;

    TBGranulator() {
        rng.seed(kDefaultSeed);
    }

    // Reseed the RNG explicitly (e.g. to vary per-instance/per-host).
    void setSeed(std::uint32_t seed) {
        rngSeed = seed;
        rng.seed(rngSeed);
    }

    void setSampleRate(double sr) {
        mix.reset(sr);
        sampleRate = sr;
        // Max buffer of 2 seconds for pitch-shifted grains
        auto maxSamples = static_cast<size_t>(sr * TB_GRAIN_SECONDS);
        inputBuffer.resize(maxSamples, 0.0f);
        writePos = 0;
        grainSampleCount = 0;
        currentGrainLength = 0;
        reset();
    }

    void reset() {
        std::fill(inputBuffer.begin(), inputBuffer.end(), 0.0f);
        writePos = 0;
        grainSampleCount = 0;
        currentGrainLength = 0;
        grainReadPos = 0.0f;
        timeSinceLastGrain = 0;
        inGrain = false;
        rng.seed(rngSeed);
    }

    // Grain size in milliseconds
    void setGrainSize(float ms) {
        grainSizeMs = std::max(1.0f, std::min(500.0f, ms));
    }

    // Grain rate in milliseconds (interval between grain starts)
    void setGrainRate(float ms) {
        grainRateMs = std::max(1.0f, std::min(1000.0f, ms));
    }

    // Pitch shift: 0 = no change, positive = up, negative = down (semitones)
    void setPitch(float semitones) {
        pitchShift = std::max(-24.0f, std::min(24.0f, semitones));
    }

    // Random variation amounts (0-1)
    void setPitchVariation(float v) {
        pitchVariation = std::max(0.0f, std::min(1.0f, v));
    }

    void setGrainSizeVariation(float v) {
        grainSizeVariation = std::max(0.0f, std::min(1.0f, v));
    }

    void setGrainRateVariation(float v) {
        grainRateVariation = std::max(0.0f, std::min(1.0f, v));
    }

    void setEnvelopeType(EnvelopeType type) {
        envelopeType = type;
    }

    void setEnvelopeType(int typeIndex) {
        envelopeType = static_cast<EnvelopeType>(
            std::max(0, std::min(6, typeIndex)));
    }

    // Wet/dry mix (0 = dry, 1 = wet)
    void setMix(float m) {
        mix.set(std::max(0.0f, std::min(1.0f, m)));
    }

    // Phase shift (0-1 maps to 0-180 degrees)
    void setPhaseShift(float phase) {
        phaseShift = std::max(0.0f, std::min(1.0f, phase));
    }

    // Enable/disable processing
    void setEnabled(bool e) {
        enabled = e;
    }

    /** Mono entry point: advances the mix ramp by one sample. */
    float process(float input) { return processSample(input, mix.next()); }

    float processSample(float input, float mixNow) {
        if (inputBuffer.empty()) return input;

        // Write input to circular buffer
        inputBuffer[static_cast<size_t>(writePos)] = input;
        writePos = static_cast<int>((static_cast<size_t>(writePos) + 1) % inputBuffer.size());

        if (!enabled) return input;

        float output = 0.0f;

        // Check if it's time to start a new grain
        timeSinceLastGrain++;
        int grainRateSamples = msToSamples(getRandomizedGrainRate());

        if (timeSinceLastGrain >= grainRateSamples) {
            startNewGrain();
            timeSinceLastGrain = 0;
        }

        // Process current grain
        if (inGrain && currentGrainLength > 0) {
            // Use cached pitch ratio (calculated in startNewGrain)

            // Read from buffer with interpolation
            int bufSize = static_cast<int>(inputBuffer.size());
            int readPosInt = static_cast<int>(grainReadPos) % bufSize;
            int readPosNext = (readPosInt + 1) % bufSize;
            float frac = static_cast<float>(grainReadPos - std::floor(grainReadPos));

            float sample = inputBuffer[static_cast<size_t>(readPosInt)] * (1.0f - frac) +
                          inputBuffer[static_cast<size_t>(readPosNext)] * frac;

            // Apply envelope
            float envelope = calculateEnvelope(
                static_cast<float>(grainSampleCount) / static_cast<float>(currentGrainLength));

            output = sample * envelope;

            // Advance read position with pitch shift
            grainReadPos += static_cast<double>(currentGrainPitchRatio);
            if (grainReadPos >= static_cast<double>(bufSize)) {
                grainReadPos -= static_cast<double>(bufSize);
            }

            grainSampleCount++;
            if (grainSampleCount >= currentGrainLength) {
                inGrain = false;
            }
        }

        // Mix dry and wet. mixNow is passed in so the stereo path can drive
        // the grain engine once and reuse the same ramp step for both
        // channels - advancing it per channel would halve the ramp time.
        return input * (1.0f - mixNow) + output * mixNow;
    }

    void process(float inL, float inR, float& outL, float& outR) {
        // For stereo, process left channel through granulator
        // and apply same envelope/timing to right
        const float mixNow = mix.next();
        outL = processSample(inL, mixNow);

        // Simple stereo: process right channel similarly
        // For true stereo granulation, we'd need separate buffers
        if (!enabled) {
            outR = inR;
            return;
        }

        // Apply similar processing to right channel
        // Using the same grain timing but separate input
        float rightOutput = 0.0f;

        if (inGrain && currentGrainLength > 0) {
            float envelope = calculateEnvelope(
                static_cast<float>(grainSampleCount - 1) / static_cast<float>(currentGrainLength));
            rightOutput = inR * envelope;
        }

        outR = inR * (1.0f - mixNow) + rightOutput * mixNow;
    }

private:
    int msToSamples(float ms) const {
        return static_cast<int>(sampleRate * static_cast<double>(ms) / 1000.0f);
    }

    float getRandomizedGrainSize() {
        if (grainSizeVariation < 0.001f) return grainSizeMs;
        std::uniform_real_distribution<float> dist(-1.0f, 1.0f);
        return grainSizeMs * (1.0f + dist(rng) * grainSizeVariation);
    }

    float getRandomizedGrainRate() {
        if (grainRateVariation < 0.001f) return grainRateMs;
        std::uniform_real_distribution<float> dist(-1.0f, 1.0f);
        return grainRateMs * (1.0f + dist(rng) * grainRateVariation);
    }

    float getRandomPitchOffset() {
        if (pitchVariation < 0.001f) return 0.0f;
        std::uniform_real_distribution<float> dist(-1.0f, 1.0f);
        // Up to 12 semitones variation at max
        return dist(rng) * pitchVariation * 12.0f;
    }

    void startNewGrain() {
        inGrain = true;
        grainSampleCount = 0;
        currentGrainLength = msToSamples(getRandomizedGrainSize());

        // Start reading from behind the write position
        // Account for grain length and some latency
        int bufSize = static_cast<int>(inputBuffer.size());
        int grainOffset = currentGrainLength + msToSamples(10.0f); // 10ms safety buffer
        grainReadPos = static_cast<double>((writePos - grainOffset + bufSize) % bufSize);

        // Apply phase shift
        if (phaseShift > 0.001f) {
            int phaseOffset = static_cast<int>(phaseShift * static_cast<float>(currentGrainLength) * 0.5f);
            grainReadPos = std::fmod(grainReadPos + phaseOffset, static_cast<double>(bufSize));
        }

        // Store random pitch for this grain and cache the pitch ratio
        currentGrainPitchOffset = getRandomPitchOffset();
        float totalPitch = pitchShift + currentGrainPitchOffset;
        currentGrainPitchRatio = std::pow(2.0f, totalPitch / 12.0f);
    }

    float calculateEnvelope(float phase) const {
        // phase is 0 to 1 over the grain duration
        phase = std::max(0.0f, std::min(1.0f, phase));

        switch (envelopeType) {
            case EnvelopeType::None:
                return 1.0f;

            case EnvelopeType::Sine:
                // Half sine wave
                return std::sin(phase * static_cast<float>(M_PI));

            case EnvelopeType::Gaussian: {
                // Gaussian bell curve centered at 0.5
                float x = (phase - 0.5f) * 4.0f; // Scale to -2 to 2
                return std::exp(-x * x);
            }

            case EnvelopeType::QuasiGaussian: {
                // Faster rolloff than Gaussian
                float x = (phase - 0.5f) * 3.0f;
                return std::exp(-x * x * 2.0f);
            }

            case EnvelopeType::RectifiedSine:
                // Full rectified sine (two humps)
                return std::abs(std::sin(phase * static_cast<float>(M_PI) * 2.0f));

            case EnvelopeType::Triangle:
                // Triangle: ramp up to 0.5, then down
                return phase < 0.5f ? phase * 2.0f : (1.0f - phase) * 2.0f;

            case EnvelopeType::Trapezoid: {
                // Trapezoid: 10% attack, 80% sustain, 10% release
                if (phase < 0.1f) return phase * 10.0f;
                if (phase > 0.9f) return (1.0f - phase) * 10.0f;
                return 1.0f;
            }

            default:
                return 1.0f;
        }
    }

    double sampleRate = 44100.0f;

    // Circular input buffer
    std::vector<float> inputBuffer;
    int writePos = 0;

    // Grain parameters
    float grainSizeMs = 50.0f;      // Grain duration
    float grainRateMs = 50.0f;      // Interval between grains
    float pitchShift = 0.0f;        // Pitch shift in semitones
    float pitchVariation = 0.0f;    // Random pitch variation amount
    float grainSizeVariation = 0.0f;
    float grainRateVariation = 0.0f;
    float phaseShift = 0.0f;
    TBSmoothedParam mix { 1.0f };
    bool enabled = true;

    EnvelopeType envelopeType = EnvelopeType::Sine;

    // Grain state
    bool inGrain = false;
    double grainReadPos = 0.0f;
    int grainSampleCount = 0;
    int currentGrainLength = 0;
    int timeSinceLastGrain = 0;
    float currentGrainPitchOffset = 0.0f;
    float currentGrainPitchRatio = 1.0f;  // Cached pow(2, pitch/12)

    // Random number generator
    std::mt19937 rng;
    std::mt19937::result_type rngSeed = kDefaultSeed;
};

} // namespace Tweakbench
