// Breakdown, Mashup and Sideslip - sixteen steps that drive a filter, a delay or a pitch shifter. (C) 2026 Tweakbench LLC, GPL-3.0-only
#include "common.h"
#include PARAMS
#include "juce_audio_basics/juce_audio_basics.h"
#include ENGINE_HEADER
struct Fx { ENGINE e; float mix; int type;
    void start(const uint8_t* v) { e.prepare(48000.f / (float) RATE_DIV); type = -1; mix = PC(MIX);
#ifdef BREAKDOWN
        e.setLegacyTuning(false);
#endif
    }
#ifdef HALF
    float keep(const uint8_t* v) { return 1.f - PC(MIX); }
#endif
    void run(const uint8_t* v, const uint8_t*, float* l, float* r, int n, float ppq) {
        const auto s = tb::steps(ppq, tb::stepBeats(P(RATE)), 1 + (int) P(STEPS), (int) P(ORDER), PC(SWING)); const unsigned i = (unsigned) s.index;
        const bool open = llfx_bits(v, o_GATE_1 + i, 1) != 0; const float a = (float) llfx_bits(v, o_A_1 + 6 * i, 6), b = (float) llfx_bits(v, o_B_1 + 4 * i, 4) * (1.f/15.f); float* c[2] = { l, r }; const float target = PC(MIX), step = (target - mix) / (float) n;
#ifdef BREAKDOWN
        if ((int) P(TYPE) != type) { type = (int) P(TYPE); e.fadeToFilterType(type, 480); } const float glide = .0004f * std::exp((1.f - PC(GLIDE)) * 3.f);
        for (int k = 0; k < n; ++k) { mix += step; e.processFrame(c, 2, k, open, a * (1.f/63.f), b, mix, 0.f, glide); }
#elif defined(SIDESLIP)
        if ((int) P(TYPE) != type) { type = (int) P(TYPE); e.setEnvelopeType(type); }
        for (int k = 0; k < n; ++k) { mix += step; e.processFrame(c, 2, k, open, std::min(a, 48.f) * (1.f/48.f), b, mix); }
#else
        const int t = (int) P(TYPE); for (int k = 0; k < n; ++k) { mix += step; e.processFrame(c, 2, k, t, open, a * (1.f/63.f), b * .95f, [&] { return mix; }); }
#endif
    } };
#include "module.h"
