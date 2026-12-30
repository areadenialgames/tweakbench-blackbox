// Cairo - tempo gate into filter and drive. (C) 2026 Tweakbench LLC, GPL-3.0-only
#include "common.h"
#include "params/Cairo.h"
#include "Plugins/Cairo/Source/DSP/CairoEngine.h"
#include "DSP/Modulators/TBADSR.cpp"
struct Fx { CairoEngine e; CairoEngine::Params p;
    void set(const uint8_t* v) { p.speed = (float) P(SPEED); p.attack = tb::expo(P(ATTACK), .001f, .5f); p.decay = tb::expo(P(DECAY), .001f, 1.f); p.sustain = PC(SUSTAIN); p.release = tb::expo(P(RELEASE), .001f, 1.f);
        p.filterCutoff = tb::expo(P(CUTOFF), 40.f, 18000.f); p.filterRes = PC(RESO); p.filterLevel = PC(FILTER); p.distLevel = PC(DRIVE); p.distShape = PC(SHAPE); p.distLimit = .1f + .9f * PC(LIMIT); p.mix = PC(MIX); }
    void start(const uint8_t* v) { set(v); e.prepare(48000.f, false, p); }
    void run(const uint8_t* v, const uint8_t* port, float* l, float* r, int n, float ppq) { set(v);
        CairoEngine::Position q; q.hasPosition = q.hasBpm = q.isPlaying = true; q.bpm = (float) llfx_master_bpm(port); q.ppq = ppq;
        // Line up with the clock only away from the gate's own edges, so no trigger falls between two blocks.
        const float d = CairoEngine::getDivisionInBeats((int) p.speed), x = ppq / d, f = x - (float) (int) x; q.hasPpq = f > .2f && f < .8f; e.process(l, r, n, p, q); } };
#include "module.h"
