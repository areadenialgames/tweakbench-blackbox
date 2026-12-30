// Pudding - tempo grains into a synced delay. (C) 2026 Tweakbench LLC, GPL-3.0-only
#include "common.h"
#include "params/Pudding.h"
#include "Plugins/Pudding/Source/DSP/PuddingEngine.h"
struct Fx { PuddingEngine e; void start(const uint8_t*) { e.prepare(24000.f); } float keep(const uint8_t* v) { return 1.f - PC(MIX); }
    void run(const uint8_t* v, const uint8_t* port, float* l, float* r, int n, float) { PuddingEngine::Params p; p.grainPitch = (float) P(PITCH) - 24.f; p.grainRand = PC(PITCH_RAND); p.windowType = (float) P(WINDOW); p.grainRate = (float) P(RATE); p.rateRand = PC(RATE_RAND);
        p.grainSize = (float) P(SIZE); p.sizeRand = PC(SIZE_RAND); p.delayFeedback = PC(FEEDBACK); p.delaySync = (float) P(TIME); p.lengthMulti = 1.f; p.mix = PC(MIX); e.process(l, r, n, p, true, (float) llfx_master_bpm(port)); } };
#include "module.h"
