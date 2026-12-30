#pragma once
#include "juce_audio_basics/juce_audio_basics.h"
namespace juce { using uint32 = uint32_t; struct Decibels { static BBI float decibelsToGain(float d) { return std::exp(d * .11512925f); } };
namespace dsp { struct ProcessSpec { float sampleRate; uint32 maximumBlockSize, numChannels; }; enum class LinkwitzRileyFilterType { lowpass, highpass, allpass };
// Fourth-order crossover from two trapezoidal state-variable stages; low + high is an all-pass.
template<class F> class LinkwitzRileyFilter { float fs = 48000.f, g = .1f, h = .8f, s[2][4] = {}; static constexpr float R = 1.41421356f;
public: void prepare(const ProcessSpec& p) { fs = p.sampleRate; reset(); } void setType(LinkwitzRileyFilterType) {} void snapToZero() {}
  void reset() { for (auto& c : s) for (auto& x : c) x = 0.f; }
  void setCutoffFrequency(float hz) { g = std::tan(3.14159265f * hz / fs); h = 1.f / (1.f + g * (g + R)); }
  void processSample(int ch, float x, float& lo, float& hi) { float* z = s[ch]; const float a = (x - (R + g) * z[0] - z[1]) * h, b = g * a + z[0], c = g * b + z[1]; z[0] = g * a + b; z[1] = g * b + c;
    const float d = (c - (R + g) * z[2] - z[3]) * h, e = g * d + z[2]; lo = g * e + z[3]; z[2] = g * d + e; z[3] = g * e + lo; hi = c - R * b + a - lo; } }; } }
