// Copyright (C) 2002-2026 Tweakbench LLC - https://www.tweakbench.com - SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cmath>
#include <juce_audio_basics/juce_audio_basics.h>
#include "DSP/Effects/TBBitcrusher.h"

class YoinkEngine
{
public:
    static constexpr float MAX_BUFFER_SECONDS = 2.0f;

    struct Params
    {
        float pitch = 0.5f, bitrate = 0.0f, delayTime = 0.0f, feedback = 0.0f;
        float start = 0.0f, end = 1.0f, point = 0.0f, mix = 0.5f;
        float monitor = 0.0f, loop = 1.0f, reverse = 0.0f, record = 0.0f;
    };

    /** recordHeld: the Record switch's state now (so a held switch is not a press). */
    void prepare(double sampleRate, bool recordHeld)
    {

        bool hadContent = bufferHasContent;
        int prevRecordLength = recordLength;

        currentSampleRate = sampleRate;

        // Allocate sample buffer (4 seconds stereo)
        int newBufferSize = static_cast<int>(sampleRate * MAX_BUFFER_SECONDS);
        if (newBufferSize != sampleBufferSize) {
            // Only resize if needed - this preserves content if size unchanged
            sampleBufferSize = newBufferSize;
            sampleBuffer.setSize(2, sampleBufferSize, true, true, true);  // keepExisting, clearExtra, avoidReallocating
        }

        // Allocate delay buffer (1 second stereo)
        int newDelaySize = static_cast<int>(sampleRate * 0.4f);
        if (newDelaySize != delayBufferSize) {
            delayBufferSize = newDelaySize;
            delayBuffer.setSize(2, delayBufferSize);
            delayBuffer.clear();
        }
        delayWritePos = 0;

        // Preserve sample buffer state if we had content (don't reset on parameter changes)
        if (hadContent && prevRecordLength > 0) {
            bufferHasContent = true;
            recordLength = prevRecordLength;
            playing = true;
            playbackPosition = 0.0f;
        } else {
            bufferHasContent = false;
            recordLength = 0;
            playing = false;
            playbackPosition = 0.0f;
        }

        recording = false;
        recordPosition = 0;
        lastRecordState = recordHeld;
        recordHeldCount = 0;
    }

    void releaseResources()
    {

        // DON'T clear the sample buffer - it contains user-recorded audio that should persist
        // Only clear the delay buffer (processing state, not user data)
        delayBuffer.setSize(0, 0);
        delayBufferSize = 0;  // Reset so prepareToPlay will reallocate
    }

    bool isRecording() const { return recording; }

    void triggerRecord()
    {
        recording = true;
        recordPosition = 0;
        recordLength = 0;
        bufferHasContent = false;
        playing = false;
    }
    bool hasRecordedContent() const { return bufferHasContent; }

    void process(const float* inputL, const float* inputR, float* outputL, float* outputR,
                 int numSamples, const Params& p)
    {

        // Check for record state (hold to record, release to stop)
        // Debounce: require record button held for 3+ consecutive blocks to start recording
        bool recordHeld = p.record > 0.5f;
        if (recordHeld) {
            recordHeldCount++;
            // Only start recording after debounce period, and only once
            if (recordHeldCount == 3 && !recording) {
                recording = true;
                recordPosition = 0;
                recordLength = 0;
                bufferHasContent = false;
                playing = false;
            }
        } else {
            recordHeldCount = 0;
        }

        if (!recordHeld && lastRecordState && recording) {
            // Released - stop recording and start playback
            recording = false;
            if (recordPosition > 0) {
                recordLength = recordPosition;
                bufferHasContent = true;
                playing = true;
                playbackPosition = 0.0f;
            }
        }
        lastRecordState = recordHeld;

        // Get parameters
        float pitch = (p.pitch - 0.5f) * 48.0f;  // -24 to +24 semitones (±2 octaves)
        float bitrate = p.bitrate;
        float delayTime = p.delayTime;
        float feedback = p.feedback * 0.95f;  // Cap at 95%
        float startPoint = p.start;
        float endPoint = p.end;
        float point = p.point;  // Playhead start position
        float mix = p.mix;
        bool monitor = p.monitor > 0.5f;
        bool loop = p.loop > 0.5f;
        bool reverse = p.reverse > 0.5f;

        // Ensure start < end
        if (startPoint >= endPoint) {
            endPoint = startPoint + 0.01f;
            if (endPoint > 1.0f) {
                startPoint = 0.99f;
                endPoint = 1.0f;
            }
        }

        // Calculate pitch ratio
        float pitchRatio = std::pow(2.0f, pitch / 12.0f);
        if (reverse) pitchRatio = -pitchRatio;

        // Configure bitcrusher
        // bitrate 0 (left) = 16-bit clean, bitrate 1 (right) = 1-bit crushed
        float bits = 16.0f - bitrate * 15.0f;  // 16 bits at 0, 1 bit at 1
        float crushAmount = (16.0f - bits) / 15.0f;  // 0 = clean, 1 = max crush
        crusherL.setCrush(crushAmount);
        crusherR.setCrush(crushAmount);

        // Calculate delay in samples
        int delaySamples = static_cast<int>(delayTime * static_cast<float>(delayBufferSize));
        delaySamples = std::max(1, std::min(delaySamples, delayBufferSize - 1));

        for (int i = 0; i < numSamples; ++i) {
            float inL = inputL[i];
            float inR = inputR[i];
            float wetL = 0.0f;
            float wetR = 0.0f;

            // Recording (while held)
            if (recording) {
                if (recordPosition < sampleBufferSize) {
                    sampleBuffer.setSample(0, recordPosition, inL);
                    sampleBuffer.setSample(1, recordPosition, inR);
                    recordPosition++;
                } else {
                    // Buffer full, auto-stop recording
                    recording = false;
                    recordLength = recordPosition;
                    bufferHasContent = true;
                    playing = true;
                    playbackPosition = 0.0f;
                }
            }

            // Playback from buffer
            if (bufferHasContent && playing && recordLength > 0) {
                // Calculate start/end in samples
                int startSample = static_cast<int>(startPoint * static_cast<float>(recordLength - 1));
                int endSample = static_cast<int>(endPoint * static_cast<float>(recordLength - 1));
                int loopLength = endSample - startSample;

                if (loopLength > 0) {
                    // Apply point offset (playhead start position within the loop)
                    double pointOffset = static_cast<double>(point) * static_cast<double>(loopLength);

                    // Calculate effective position within the loop region
                    double effectivePos;
                    double adjustedPlaybackPos = std::fmod(playbackPosition + pointOffset, static_cast<double>(loopLength));

                    if (reverse) {
                        effectivePos = endSample - adjustedPlaybackPos;
                    } else {
                        effectivePos = startSample + adjustedPlaybackPos;
                    }

                    // Interpolated read
                    int pos0 = static_cast<int>(effectivePos);
                    int pos1 = pos0 + 1;
                    float frac = static_cast<float>(effectivePos - pos0);

                    // Clamp positions
                    pos0 = std::max(0, std::min(pos0, recordLength - 1));
                    pos1 = std::max(0, std::min(pos1, recordLength - 1));

                    // Linear interpolation
                    wetL = sampleBuffer.getSample(0, pos0) * (1.0f - frac) +
                           sampleBuffer.getSample(0, pos1) * frac;
                    wetR = sampleBuffer.getSample(1, pos0) * (1.0f - frac) +
                           sampleBuffer.getSample(1, pos1) * frac;

                    // Advance playback position
                    playbackPosition += std::abs(pitchRatio);

                    // Loop or stop
                    if (playbackPosition >= loopLength) {
                        if (loop) {
                            playbackPosition = std::fmod(playbackPosition, static_cast<double>(loopLength));
                        } else {
                            playing = false;
                            playbackPosition = 0.0f;
                        }
                    }
                }
            }

            // Apply bitcrusher
            wetL = crusherL.processSample(wetL);
            wetR = crusherR.processSample(wetR);

            // Delay processing
            if (delayTime > 0.001f && delayBufferSize > 0) {
                // Read from delay buffer
                int readPos = (delayWritePos - delaySamples + delayBufferSize) % delayBufferSize;
                float delayL = delayBuffer.getSample(0, readPos);
                float delayR = delayBuffer.getSample(1, readPos);

                // Write to delay buffer (wet signal + feedback)
                delayBuffer.setSample(0, delayWritePos, wetL + delayL * feedback);
                delayBuffer.setSample(1, delayWritePos, wetR + delayR * feedback);

                // Add delay to wet signal
                wetL += delayL;
                wetR += delayR;

                // Advance write position
                delayWritePos = (delayWritePos + 1) % delayBufferSize;
            }

            // Mix dry/wet
            float dryL = monitor ? inL : 0.0f;
            float dryR = monitor ? inR : 0.0f;

            outputL[i] = dryL * (1.0f - mix) + wetL * mix;
            outputR[i] = dryR * (1.0f - mix) + wetR * mix;
        }
    }

private:
    double currentSampleRate = 44100.0f;

    // Sample buffer (stereo)
    juce::AudioBuffer<float> sampleBuffer;
    int sampleBufferSize = 0;
    bool bufferHasContent = false;

    // Recording state
    bool recording = false;
    int recordPosition = 0;
    int recordLength = 0;  // How many samples recorded

    // Playback state
    double playbackPosition = 0.0f;
    bool playing = false;

    // Record edge detection (must be member, not static)
    bool lastRecordState = false;
    int recordHeldCount = 0;  // Debounce counter to filter glitches

    // Delay line (stereo)
    juce::AudioBuffer<float> delayBuffer;
    int delayBufferSize = 0;
    int delayWritePos = 0;

    // Bitcrusher
    Tweakbench::TBBitcrusher crusherL, crusherR;

};
