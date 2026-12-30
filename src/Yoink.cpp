// Yoink - grab two seconds, then bend them. Hold the right footswitch (or RECORD) to grab. (C) 2026 Tweakbench LLC, GPL-3.0-only
#include "common.h"
#include "params/Yoink.h"
#include "Plugins/Yoink/Source/DSP/YoinkEngine.h"
struct Fx { YoinkEngine e; void start(const uint8_t*) { e.prepare(24000.f, false); } float keep(const uint8_t* v) { return P(MONITOR) ? 1.f - PC(MIX) : 0.f; }
    void run(const uint8_t* v, const uint8_t* port, float* l, float* r, int n, float) { YoinkEngine::Params p; p.pitch = ((float) P(PITCH)) * (1.f/48.f); p.bitrate = PC(CRUSH); p.delayTime = PC(DELAY); p.feedback = PC(FEEDBACK); p.start = PC(START); p.end = PC(END); p.point = PC(POINT); p.mix = PC(MIX);
        p.monitor = (float) P(MONITOR); p.loop = (float) P(LOOP); p.reverse = (float) P(REVERSE); p.record = P(RECORD) || (P(FOOT) && llfx_foot_held(port, LLFX_FOOT_DOWN)) ? 1.f : 0.f; e.process(l, r, l, r, n, p); } };
#include "module.h"
