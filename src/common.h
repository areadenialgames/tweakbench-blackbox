// Tweakbench for COMPUTE - shared plumbing for every module.
// Copyright (C) 2026 Tweakbench LLC. SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <stdint.h>
#ifdef HOST
#include "host_llfx.h"
#else
extern "C" {
#include "llfx.h"
}
#endif
#include "bbstd.h"
#ifndef HOST
extern "C" void* memset(void* d, int v, size_t n) { for (size_t i = 0; i < n; ++i) ((uint8_t*) d)[i] = (uint8_t) v; return d; }
extern "C" void* memcpy(void* d, const void* s, size_t n) { for (size_t i = 0; i < n; ++i) ((uint8_t*) d)[i] = ((const uint8_t*) s)[i]; return d; }
#endif
#ifdef HOST
#define TB_SEQ(p) 0
#else
#define TB_SEQ(p) (p)[LLFX_RETRIG_SEQ]
#endif
#ifndef HOST
// The pedal's compiler calls these for 64-bit integers; the firmware does not export them.
extern "C" __attribute__((used, noinline)) float __floatundisf(uint64_t v) { return (float) (uint32_t) (v >> 32) * 4294967296.f + (float) (uint32_t) v; }
extern "C" __attribute__((used, noinline)) float __floatdisf(int64_t v) { return v < 0 ? -__floatundisf((uint64_t) -v) : __floatundisf((uint64_t) v); }
extern "C" __attribute__((used, noinline)) uint64_t __fixunssfdi(float f) { if (f <= 0.f) return 0; const uint32_t hi = (uint32_t) (f * (1.f/4294967296.f)); return ((uint64_t) hi << 32) + (uint32_t) (f - (float) hi * 4294967296.f); }
extern "C" __attribute__((used, noinline)) int64_t __fixsfdi(float f) { return f < 0.f ? -(int64_t) __fixunssfdi(-f) : (int64_t) __fixunssfdi(f); }
#endif
#ifdef HOST   // tests: run a whole buffer with a moving clock
extern "C" void llfx_process(void*, const uint8_t*, int32_t*, unsigned);
extern "C" void tb_render(void* st, const uint8_t* v, int32_t* io, unsigned frames, unsigned bpm, uint32_t start, unsigned block) { tb_bpm = bpm; for (unsigned i = 0; i + block <= frames; i += block) { tb_phase = (uint32_t) (((uint64_t) (start + i) * bpm) % 2880000u); llfx_process(st, v, io + 2 * i, block); } }
#endif
namespace tb {
// Transparent up to 0.9, then bends towards full scale.
BBI float ceiling(float x) { const float m = std::abs(x); if (m <= .9f) return x; const float y = 1.f - .01f / (.1f + (m - .9f)); return x < 0.f ? -y : y; }
BBI void in(const int32_t* io, float* l, float* r, unsigned n) { for (unsigned i = 0; i < n; ++i) { l[i] = (float) io[2*i] * (1.f/8388608.f); r[i] = (float) io[2*i+1] * (1.f/8388608.f); } }
BBI void out(int32_t* io, const float* l, const float* r, unsigned n, float g) { for (unsigned i = 0; i < n; ++i) { io[2*i] = llfx_audio_sample(ceiling(l[i] * g) * 8388608.f); io[2*i+1] = llfx_audio_sample(ceiling(r[i] * g) * 8388608.f); } }
// 0..100 with 50 = unity, 0 = silent, 100 = +12 dB
BBI float level(unsigned v) { const float x = (float) v * .02f; return x * x; }

// Host tempo as a position in quarter notes. The pedal has no double, so the count wraps
// at 64 beats (16 bars) and stays exact to a fraction of a sample for as long as it runs.
struct Clock { uint32_t last; uint32_t beats; uint8_t seq, primed;
    BBI float ppq(const uint8_t* port) {
#if defined(LLFX_NATIVE_CLOCK) || defined(HOST)
        const uint32_t ph = llfx_clock_word(port, LLFX_BEAT_PHASE); const uint8_t q = TB_SEQ(port);
        if (!primed) { primed = 1; seq = q; beats = 0; }
        else if (q != seq) { seq = q; beats = ph > 1440000u ? 63 : 0; }        // a tap restarts the bar
        else if (ph + 1440000u < last) beats = (beats + 1) & 63;
        last = ph; return (float) beats + (float) ph * (1.f/2880000.f);
#else
        return 0.f;
#endif
    } };

// 2x half-band pair (polyphase all-pass, about 70 dB). No latency beyond its own phase.
struct Half { float da[2], db[2], dx[4], ua[2], ub[2], ux[4], odd;
    static BBI float ap(float x, float c, float& xs, float& ys) { const float y = c * (x - ys) + xs; xs = x; ys = y; return y; }
    BBI float down(float a, float b) {   // a, b: two consecutive samples
        const float p = ap(ap(b, .07986642623635751f, dx[0], da[0]), .5453536510711322f, dx[1], da[1]);
        const float q = ap(ap(a, .28382934487410993f, dx[2], db[0]), .8344118914807379f, dx[3], db[1]); return .5f * (p + q); }
    BBI void up(float x, float& a, float& b) {
        a = ap(ap(x, .07986642623635751f, ux[0], ua[0]), .5453536510711322f, ux[1], ua[1]);
        b = ap(ap(x, .28382934487410993f, ux[2], ub[0]), .8344118914807379f, ux[3], ub[1]); }
};
struct Wipe { unsigned at, wait; BBI void run(uint8_t* from, uint8_t* to, bool idle) {   // old tails go 512 bytes per block while the effect is off
    if (!idle) { at = wait = 0; return; } if (wait < 400) { ++wait; return; } const unsigned size = (unsigned) (to - from), e = std::min(at + 512u, size); for (; at + 4 <= e; at += 4) *(volatile uint32_t*) (from + at) = 0; } };
template<class T> BBI void prefill(T& t, std::Arena& a) { volatile uintptr_t* w = (volatile uintptr_t*) &t; for (size_t i = 0; i < sizeof(T) / sizeof(*w); ++i) w[i] = (uintptr_t) &a; }
}
#define TB_PARAM(k) llfx_bits(v, o_##k, w_##k)
#define P(k) llfx_bits(v, o_##k, w_##k)
#define PC(k) ((float) P(k) * .01f)
namespace tb {
BBI float expo(unsigned v, float lo, float hi) { return lo * std::exp((float) v * .01f * std::log(hi / lo)); }   // 0..100 -> lo..hi, even in ratio
// Step number for a pattern: division in quarter notes, swing pushes every second step late.
struct Steps { int index; float phase; };
BBI Steps steps(float ppq, float beats, int count, int order, float swing) {
    float x = ppq / beats; int n = (int) x; float f = x - (float) n; const float s = swing * .5f;
    const float pair = (float) (n & 1) + f, split = 1.f + s; if (pair < split) { if (n & 1) --n; f = pair / split; } else { n |= 1; f = (pair - split) / (2.f - split); }
    int i; if (order == 1) i = count - 1 - n % count; else if (order == 2) { const int m = std::max(1, 2 * count - 2); i = n % m; if (i >= count) i = m - i; }
    else if (order == 3) { uint32_t h = (uint32_t) n * 2654435761u; h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; i = (int) (h % (uint32_t) count); } else i = n % count;
    return { i, f }; }
BBI float stepBeats(unsigned r) { return r == 0 ? 1.f : r == 1 ? .5f : r == 2 ? 1.f/3.f : r == 3 ? .25f : r == 4 ? 1.f/6.f : .125f; }
}

// Several effects in one preset start in the same audio block, and building an engine costs far more than running it.
// Each effect therefore waits its own number of calls (TB_WAIT, from its place in defs/table.py), passes the sound
// through untouched meanwhile, and then fades in over 5 ms.
#ifndef TB_WAIT
#define TB_WAIT 0
#endif
namespace tb {
// How loud the player is: quick up, about half a second down. Line and instrument sources differ by 30 dB, so the
// effects that depend on absolute level (bit crushing, the synth voices) work relative to this instead.
struct Range { float peak, gain;
    BBI float follow(const float* l, const float* r, unsigned n) { float m = 0.f; for (unsigned i = 0; i < n; ++i) m = std::max(m, std::max(std::abs(l[i]), std::abs(r[i]))); peak += (m - peak) * (m > peak ? .5f : (float) n * (1.f / 24000.f)); return peak; }
    // before(): bring the signal to a standard level; after(): put it back
    BBI float before(float* l, float* r, unsigned n) { const float want = .4f / std::max(follow(l, r, n), .004f); if (gain <= 0.f) gain = want; const float from = gain; gain += (want - gain) * (want < gain ? .6f : .1f); const float d = (gain - from) / (float) n; float g = from; for (unsigned i = 0; i < n; ++i) { g += d; l[i] *= g; r[i] *= g; } return from; }
    BBI void after(float* l, float* r, unsigned n, float from) { const float a = 1.f / from, d = (1.f / gain - a) / (float) n; float g = a; for (unsigned i = 0; i < n; ++i) { g += d; l[i] *= g; r[i] *= g; } } };
struct Entry { uint16_t waited, faded; int32_t dry[32];
    BBI bool wait() { if (waited >= TB_WAIT) return false; ++waited; return true; }
    BBI void before(const int32_t* io, unsigned n) { if (TB_WAIT && faded < 240) for (unsigned i = 0; i < 2 * n; ++i) dry[i] = io[i]; }
    BBI void after(int32_t* io, unsigned n) { if (!TB_WAIT || faded >= 240) return;
        for (unsigned i = 0; i < n; ++i, ++faded) { const float g = std::min(1.f, (float) faded * (1.f / 240.f)); for (unsigned c = 0; c < 2; ++c) { int32_t& x = io[2*i+c]; const int32_t d = dry[2*i+c]; x = d + (int32_t) ((float) (x - d) * g); } } } }; }
