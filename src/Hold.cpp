// Hold - Pollen's grain freeze. FREEZE, or the right footswitch, keeps the last moment sounding. (C) 2026 Tweakbench LLC, GPL-3.0-only
#include "common.h"
#include "params/Hold.h"
#include "DSP/Effects/TBFreezeBuffer.h"
struct Fx { Tweakbench::TBFreezeBuffer e; float mix, dry; void start(const uint8_t* v) { e.prepare(24000.f, 2.3f); mix = PC(MIX); dry = PC(DRY); } float keep(const uint8_t* v) { return PC(DRY); }
    void run(const uint8_t* v, const uint8_t* port, float* l, float* r, int n, float) { e.setFrozen(P(FREEZE) || (P(FOOT) && llfx_foot_held(port, LLFX_FOOT_DOWN))); e.setRegionSeconds(tb::expo(P(LENGTH), .05f, 1.6f)); e.setDensity(tb::expo(P(DENSITY), 2.f, 60.f)); e.setGrainMs(tb::expo(P(GRAIN), 15.f, 500.f));
        e.setSpray(PC(SPRAY)); e.setReverseChance(PC(REVERSE)); e.setPitchSemitones((float) P(PITCH) - 24.f); e.setStereoSpread(PC(SPREAD)); const float a = (PC(MIX) * 1.4f - mix) / (float) n, b = (PC(DRY) - dry) / (float) n;
        for (int i = 0; i < n; ++i) { mix += a; dry += b; float x = 0.f, y = 0.f; e.process(l[i], r[i], x, y); l[i] = l[i] * dry + x * mix; r[i] = r[i] * dry + y * mix; } } };
#include "module.h"
