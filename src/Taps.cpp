// Taps - Pollen's tap-sequence echo with an effect in its loop. (C) 2026 Tweakbench LLC, GPL-3.0-only
#include "common.h"
#include "params/Taps.h"
#include "DSP/Effects/TBMultiTapDelay.h"
#include "Plugins/Pollen/Source/DSP/PollenEchoFx.h"
struct Fx { Tweakbench::TBMultiTapDelay e; Pollen::EchoFx fx; float mix; void start(const uint8_t* v) { e.prepare(24000.f, 1.9f); fx.prepare(24000.f); mix = PC(MIX); } float keep(const uint8_t*) { return 1.f; }
    void run(const uint8_t* v, const uint8_t* port, float* l, float* r, int n, float) { const int taps = 1 + (int) P(TAPS); const unsigned s = P(SYNC); const float beat = 60.f / (float) llfx_master_bpm(port); float t = s == 0 ? tb::expo(P(TIME), .02f, 1.8f) : beat * (s == 1 ? .125f : s == 2 ? 1.f/6.f : s == 3 ? .25f : s == 4 ? 1.f/3.f : s == 5 ? .5f : s == 6 ? .75f : 1.f);
        while (t * (float) taps > 1.85f) t *= .5f; e.setNumTaps(taps); e.setTapTimeSeconds(t); e.setSpacing(PC(SPACING) * 2.f - 1.f); e.setRamp(PC(RAMP) * 2.f - 1.f); e.setScatter(PC(SCATTER)); e.setFeedback(PC(FEEDBACK) * .95f); e.setCrossfeed(PC(CROSS)); e.setAnalog(PC(ANALOG));
        e.setReverseMode((Tweakbench::TBMultiTapDelay::ReverseMode) P(REVERSE)); e.setFeedbackFilters(tb::expo(P(LOW_CUT), 20.f, 1500.f), tb::expo(P(HIGH_CUT), 400.f, 11000.f)); fx.setType((Pollen::Params::EchoFx) P(LOOP_FX)); fx.setAmount(PC(FX_AMT)); const bool on = fx.isActive(); const float a = (PC(MIX) - mix) / (float) n;
        for (int i = 0; i < n; ++i) { mix += a; float x = 0.f, y = 0.f; e.process(l[i], r[i], x, y, [&](float& p, float& q) { if (on) fx.process(p, q); }); l[i] += x * mix; r[i] += y * mix; } } };
#include "module.h"
