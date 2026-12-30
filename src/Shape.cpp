// Shape - Pollen's filter stage: ladders, vowels, combs and a phaser that follow your playing. (C) 2026 Tweakbench LLC, GPL-3.0-only
#include "common.h"
#include "params/Shape.h"
#include "Plugins/Pollen/Source/DSP/PollenShape.h"
struct Fx { Pollen::Shape e; float mix; void start(const uint8_t* v) { e.prepare(48000.f); mix = PC(MIX); }
    void run(const uint8_t* v, const uint8_t*, float* l, float* r, int n, float) { Pollen::Shape::Settings s; s.type = (Pollen::Params::ShapeType) P(TYPE); s.cutoffHz = tb::expo(P(CUTOFF), 30.f, 18000.f); s.resonance = PC(RESO); s.morph = PC(MORPH); s.spreadSemitones = PC(SPREAD) * 24.f;
        s.envAmount = PC(ENV) * 2.f - 1.f; s.envAttack = tb::expo(P(ATTACK), .001f, .5f); s.envRelease = tb::expo(P(RELEASE), .01f, 2.f); e.update(s, n); const float step = (PC(MIX) - mix) / (float) n;
        for (int i = 0; i < n; ++i) { mix += step; float a = l[i], b = r[i]; e.detect(a, b); e.process(a, b); l[i] += (a - l[i]) * mix; r[i] += (b - r[i]) * mix; } } };
#include "module.h"
