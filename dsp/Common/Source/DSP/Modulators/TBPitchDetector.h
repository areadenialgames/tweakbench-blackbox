// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "DSP/Utilities/TBOnePole.h"
#define _USE_MATH_DEFINES
#include <cmath>
#include <cstdint>
#include <algorithm>

#ifndef M_PI
#define M_PI 3.14159265358979323846f
#endif

namespace Tweakbench {

/**
 * TBPitchDetector - Audio pitch detection with configurable snapping
 *
 * Uses zero-crossing rate estimation with filtering and smoothing.
 * Supports two snapping modes:
 * - By Octave: Snaps to nearest semitone (chromatic), sticky within octave
 * - By kHz: Continuous frequency tracking, snaps to frequency bands
 */
class TBPitchDetector {
public:
    enum class SnapMode {
        ByOctave = 0,  // Snap to chromatic notes
        ByKHz = 1      // Continuous frequency tracking with band snapping
    };

    TBPitchDetector() {
        // Pre-compute MIDI note frequencies to avoid pow() in hot path
        initMidiFrequencyTable();
    }

    void setSampleRate(double sr) {
        sampleRate = sr;
        updateSampleRateCoefficients();
        reset();
    }

    void setSnapMode(SnapMode m) {
        snapMode = m;
    }

    void setSnapMode(int m) {
        snapMode = (m == 0) ? SnapMode::ByOctave : SnapMode::ByKHz;
    }

    // Snapping strength: 0 = free pitch, 1 = full snap
    void setSnapping(float snap) {
        snapping = std::max(0.0f, std::min(1.0f, snap));
    }

    // Smoothing coefficient for pitch tracking (lower = more warbly)
    void setSmoothingCoef(float coef) {
        const float newReferenceCoefficient = std::max(0.001f, std::min(0.5f, coef));
        if (!(newReferenceCoefficient < referenceSmoothingCoef)
            && !(newReferenceCoefficient > referenceSmoothingCoef))
            return;

        referenceSmoothingCoef = newReferenceCoefficient;
        updateSmoothingCoefficient();
    }

    // Pitch offset in semitones
    void setPitchOffset(float semitones) {
        pitchOffset = semitones;
        // Cache the multiplier to avoid pow() per sample
        pitchOffsetMultiplier = std::pow(2.0f, pitchOffset / 12.0f);
    }

    void reset() {
        lastSample = 0.0f;
        zeroCrossingCount = 0;
        sampleCount = 0;
        detectedFrequency = 440.0f;
        smoothedFrequency = 440.0f;
        lastZeroCrossingPos = 0;
        lockedFrequency = 440.0f;
        lockCounter = 0;
    }

    // Process a single sample, returns detected frequency in Hz
    float process(float input) {
        // Pre-filter: simple lowpass to remove high-frequency noise
        float filtered = input * preFilterInputCoefficient + lastSample * preFilterStateCoefficient;

        // Detect zero crossings (positive going)
        if (lastSample <= 0.0f && filtered > 0.0f) {
            // Calculate period from last zero crossing
            int period = sampleCount - lastZeroCrossingPos;

            if (period > 0 && period < static_cast<int>(sampleRate / 20.0f)) {  // Max 20Hz minimum
                // Calculate frequency from period
                float freq = static_cast<float>(sampleRate / static_cast<double>(period));

                // Sanity check: 20Hz to 5000Hz range
                if (freq >= 20.0f && freq <= 5000.0f) {
                    detectedFrequency = freq;
                }
            }

            lastZeroCrossingPos = sampleCount;
            zeroCrossingCount++;
        }

        lastSample = filtered;
        sampleCount++;

        // Smooth the frequency (lowpass filter on frequency values)
        // Slower smoothing = more warbly, faster = more precise
        smoothedFrequency += smoothingCoef * (detectedFrequency - smoothedFrequency);

        // Apply pitch offset (using cached multiplier)
        float outputFreq = smoothedFrequency * pitchOffsetMultiplier;

        // Apply snapping based on mode
        if (snapping > 0.001f) {
            float snappedFreq;

            if (snapMode == SnapMode::ByOctave) {
                // Chromatic snapping - snap to nearest semitone
                snappedFreq = snapToNote(outputFreq);

                // Add "stickiness" - once locked to a note, stay there until significant change
                float semitoneDistance = std::abs(12.0f * fastLog2(outputFreq / lockedFrequency));
                if (semitoneDistance > 0.7f) {  // About 70 cents threshold
                    lockCounter++;
                    if (lockCounter > 100) {  // Require sustained change
                        lockedFrequency = snappedFreq;
                        lockCounter = 0;
                    }
                } else {
                    lockCounter = 0;
                    snappedFreq = lockedFrequency;
                }
            } else {
                // kHz mode - snap to frequency bands (100Hz increments below 1kHz, 500Hz above)
                snappedFreq = snapToFrequencyBand(outputFreq);
            }

            outputFreq = outputFreq * (1.0f - snapping) + snappedFreq * snapping;
        }

        return outputFreq;
    }

    // Get current detected frequency
    float getFrequency() const { return smoothedFrequency; }

    // Get MIDI note number (0-127) for current frequency
    int getMidiNote() const {
        return frequencyToMidi(smoothedFrequency);
    }

    // Snap frequency to nearest semitone
    float snapToNote(float freq) const {
        int midiNote = frequencyToMidi(freq);
        return midiToFrequency(midiNote);
    }

    // Snap frequency to frequency band (kHz mode)
    float snapToFrequencyBand(float freq) const {
        if (freq < 100.0f) {
            // Below 100Hz: snap to 20Hz increments
            return std::round(freq / 20.0f) * 20.0f;
        } else if (freq < 1000.0f) {
            // 100Hz - 1kHz: snap to 50Hz increments
            return std::round(freq / 50.0f) * 50.0f;
        } else {
            // Above 1kHz: snap to 200Hz increments
            return std::round(freq / 200.0f) * 200.0f;
        }
    }

private:
    void updateSmoothingCoefficient() {
        smoothingCoef = rateMatchOnePoleCoefficient(referenceSmoothingCoef, sampleRate);
    }

    void updateSampleRateCoefficients() {
        preFilterInputCoefficient = rateMatchOnePoleCoefficient(0.3f, sampleRate);
        preFilterStateCoefficient = isOnePoleReferenceSampleRate(sampleRate)
            ? 0.7f
            : 1.0f - preFilterInputCoefficient;
        updateSmoothingCoefficient();
    }

    // Initialize lookup table for MIDI note frequencies
    void initMidiFrequencyTable() {
        for (int i = 0; i < 128; ++i) {
            midiFrequencyTable[static_cast<size_t>(i)] = 440.0f * std::pow(2.0f, static_cast<float>(i - 69) / 12.0f);
        }
    }

    // Fast log2 approximation using bit manipulation (IEEE 754 float trick)
    // Accurate to within ~0.1 semitones, good enough for snapping detection
    static float fastLog2(float x) {
        union { float f; uint32_t i; } vx = { x };
        float y = static_cast<float>(vx.i);
        y *= 1.1920928955078125e-7f;  // 1 / (1 << 23)
        return y - 126.94269504f;
    }

    // Convert frequency to MIDI note number (using fast log2)
    int frequencyToMidi(float freq) const {
        if (freq <= 0.0f) return 60;  // Default to middle C
        float midiFloat = 69.0f + 12.0f * fastLog2(freq / 440.0f);
        return static_cast<int>(std::round(midiFloat));
    }

    // Convert MIDI note number to frequency (using lookup table)
    float midiToFrequency(int note) const {
        note = std::max(0, std::min(127, note));
        return midiFrequencyTable[static_cast<size_t>(note)];
    }

    SnapMode snapMode = SnapMode::ByOctave;
    double sampleRate = 44100.0f;
    float snapping = 1.0f;  // Full snapping by default
    float pitchOffset = 0.0f;
    float pitchOffsetMultiplier = 1.0f;  // Cached pow(2, pitchOffset/12)
    float referenceSmoothingCoef = 0.05f;
    float smoothingCoef = 0.05f;  // Runtime pitch smoothing (lower = more warbly)
    float preFilterInputCoefficient = 0.3f;
    float preFilterStateCoefficient = 0.7f;

    float lastSample = 0.0f;
    int zeroCrossingCount = 0;
    int sampleCount = 0;
    int lastZeroCrossingPos = 0;

    float detectedFrequency = 440.0f;
    float smoothedFrequency = 440.0f;

    // For octave mode stickiness
    float lockedFrequency = 440.0f;
    int lockCounter = 0;

    // Lookup table for MIDI note frequencies (avoids pow() in hot path)
    float midiFrequencyTable[128] = {};
};

} // namespace Tweakbench
