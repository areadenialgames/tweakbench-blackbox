// One-knob Tweakbench effects: runs the desktop engine header.
// Copyright (C) 2026 Tweakbench LLC. SPDX-License-Identifier: GPL-3.0-only
#include "common.h"
#include ENGINE_HEADER
#ifdef HALF
static constexpr float kRate = 24000.f;
static BBI float sm(float x) { x = std::clamp(x, 0.f, 1.f); return x * x * (3.f - 2.f * x); }
#else
static constexpr float kRate = 48000.f;
#endif
struct State { uint32_t ready; tb::Entry entry; tb::Range range; std::Arena arena; tb::Clock clock; tb::Wipe wipe; float gain, keep; tb::Half h[2]; float l[16], r[16], hl[8], hr[8], xl[8], xr[8]; ENGINE engine; uint8_t pool[1]; };
static __attribute__((noinline)) void start(State& s, uint8_t* end, float knob, float gain) {
    s.arena.at = (uint8_t*) (((uintptr_t) s.pool + 15) & ~(uintptr_t) 15); s.arena.end = end;
    tb::prefill(s.engine, s.arena); new (&s.engine) ENGINE; s.engine.prepare(kRate, knob); s.gain = gain; s.keep = 1.f; s.ready = 1;
}
#ifdef HOST
extern "C" int tb_used(void* mem) { State& s = *(State*) mem; return (int) (s.arena.at - (uint8_t*) mem); }
#endif
extern "C" void llfx_process(void* mem, const uint8_t* port, int32_t* io, unsigned frames)
{
    State& s = *static_cast<State*>(mem); const uint8_t* v = llfx_parameter_data(port);
    const float knob = (float) llfx_bits(v, 0, 7) * .01f, gain = tb::level(llfx_bits(v, 7, 7));
    if (!s.ready) { if (s.entry.wait()) return; start(s, (uint8_t*) mem + STATE_BYTES, knob, gain); }
    s.entry.before(io, frames);
    s.gain += (gain - s.gain) * .1f;
    tb::in(io, s.l, s.r, frames);
#ifdef TEMPO
    ENGINE::Position pos; float bpm = (float) llfx_master_bpm(port);
#ifdef MIN_BPM
    while (bpm < MIN_BPM) bpm *= 2.f;      // memory holds two beats at 60 BPM: slower tempos run in double time
#endif
    pos.bpm = bpm; pos.ppq = s.clock.ppq(port); pos.hasPpq = pos.isPlaying = true; TEMPO;
#define POS , pos
#else
#define POS
#endif
#ifdef HALF
    // The engine works on the lower half of the band; only what it changes is added back,
    // so the dry sound keeps its full bandwidth. KEEP is the engine's own dry gain.
    const unsigned n = frames / 2; const float keep = KEEP, step = (keep - s.keep) / (float) n;
    for (unsigned i = 0; i < n; ++i) { s.hl[i] = s.xl[i] = s.h[0].down(s.l[2*i], s.l[2*i+1]); s.hr[i] = s.xr[i] = s.h[1].down(s.r[2*i], s.r[2*i+1]); }
    s.engine.process(s.hl, s.hr, (int) n, knob POS);
    for (unsigned i = 0; i < n; ++i) { s.keep += step; const float k = s.keep; float a, b;
        s.h[0].up(s.hl[i] - s.xl[i] * k, a, b); s.l[2*i] = s.l[2*i] * k + a; s.l[2*i+1] = s.l[2*i+1] * k + b;
        s.h[1].up(s.hr[i] - s.xr[i] * k, a, b); s.r[2*i] = s.r[2*i] * k + a; s.r[2*i+1] = s.r[2*i+1] * k + b; }
#else
#ifdef AUTORANGE
    const float from = s.range.before(s.l, s.r, frames);
#endif
    s.engine.process(s.l, s.r, (int) frames, knob POS);
#ifdef AUTORANGE
    s.range.after(s.l, s.r, frames, from);
#endif
#endif
#ifdef WIPE
    s.wipe.run((uint8_t*) (((uintptr_t) s.pool + 15) & ~(uintptr_t) 15), s.arena.at, llfx_bits(v, 0, 7) == 0);
#endif
    tb::out(io, s.l, s.r, frames, s.gain);
    s.entry.after(io, frames);
}
