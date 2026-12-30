// Cloud - Pollen's shimmer reverb. (C) 2026 Tweakbench LLC, GPL-3.0-only
#include "common.h"
#include "params/Cloud.h"
#include "Plugins/Pollen/Source/DSP/PollenCloud.h"
static float interval(unsigned i) { return i == 0 ? -12.f : i == 1 ? -5.f : i == 2 ? 5.f : i == 3 ? 7.f : i == 4 ? 12.f : i == 5 ? 19.f : 24.f; }
struct Fx { Pollen::Cloud e; float mix; int count; void start(const uint8_t* v) { e.prepare(24000.f); mix = PC(MIX); count = 0; } float keep(const uint8_t* v) { return 1.f - PC(MIX); }
    void run(const uint8_t* v, const uint8_t*, float* l, float* r, int n, float) {
        if (count-- <= 0) { count = 3; Pollen::Cloud::Settings s; s.attack = PC(BUILD); s.size = PC(SIZE); s.infinite = P(FREEZE) != 0; s.decaySeconds = tb::expo(P(DECAY), .3f, 40.f); s.dampHz = tb::expo(P(TONE), 900.f, 11000.f); s.lowMult = .4f + PC(LOWS) * 1.6f; s.highMult = .1f + PC(HIGHS) * .9f; s.balance = PC(BALANCE); s.diffusion = PC(DIFFUSE);
            s.preDelayMs = PC(PREDELAY) * 55.f; s.modDepth = PC(MOD); s.modRateHz = tb::expo(P(MOD_RATE), .05f, 5.f); s.shimmer = PC(SHIMMER); s.shimmerA = interval(P(PITCH_A)); s.shimmerB = interval(P(PITCH_B)); s.shimmerBlend = PC(A_B); s.width = PC(WIDTH); e.update(s, n * 4); }
        const float step = (PC(MIX) - mix) / (float) n; for (int i = 0; i < n; ++i) { mix += step; float a, b; e.process(l[i], r[i], a, b); l[i] += (a - l[i]) * mix; r[i] += (b - r[i]) * mix; } } };
#include "module.h"
