// Revenant - the full reverb. (C) 2026 Tweakbench LLC, GPL-3.0-only
#include "common.h"
#include "params/Revenant.h"
#define TB_PREDELAY_S 0.5f
#include "Dattorro.h"
struct Fx { Tweakbench::TBDattorroReverb e; uint32_t a, b;
    void set(const uint8_t* v) { const uint32_t p = llfx_bits(v, 0, 14) | llfx_bits(v, 14, 15) << 14, q = llfx_bits(v, 29, 17); if (p == a && q == b) return; a = p; b = q;
        e.setMix(PC(MIX)); e.setDecay(.3f * std::exp((float) P(DECAY) * .0460517f)); e.setSize(PC(SIZE)); e.setPreDelay((float) P(PREDELAY) * 2.f);
        const float t = std::exp((float) P(TONE) * .0277259f); e.setHiDamp(1000.f * t); e.setHiCut(2000.f * t); e.setHiShelf(.8f - .4f * PC(TONE)); e.setModDepth(PC(MOD)); e.setMode((int) P(MODE)); }
    void start(const uint8_t* v) { e.prepare(48000.f, 16); e.setColor(2); a = b = ~0u; set(v); }
    void run(const uint8_t* v, const uint8_t*, float* l, float* r, int n, float) { set(v); for (int i = 0; i < n; ++i) e.process(l[i], r[i], l[i], r[i]); } };
#include "module.h"
