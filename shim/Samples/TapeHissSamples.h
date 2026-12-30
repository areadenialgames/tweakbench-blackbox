#pragma once
#include "bbstd.h"
// The desktop plugin plays a recording of tape hiss; a module may not carry samples, so this is noise at the same level.
namespace TapeHiss { constexpr int SAMPLE_RATE = 24000; constexpr size_t NUM_SAMPLES = 262144;
struct Noise { uint32_t salt; BBI float operator[](size_t i) const { uint32_t x = ((uint32_t) i + salt) * 2654435761u; x ^= x >> 15; x *= 2246822519u; x ^= x >> 13; return ((float) (x >> 8) * (1.f / 8388608.f) - 1.f) * HISS_LEVEL; } };
constexpr Noise LEFT_CHANNEL { 1 }, RIGHT_CHANNEL { 77777 }; }
