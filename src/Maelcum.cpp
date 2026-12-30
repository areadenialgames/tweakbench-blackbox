// Maelcum - three-head tape echo with a spring. (C) 2026 Tweakbench LLC, GPL-3.0-only
#include "common.h"
#include "params/Maelcum.h"
#include "Plugins/Maelcum/Source/DSP/MaelcumEngine.h"
struct Fx { MaelcumEngine e; void start(const uint8_t*) { e.prepare(24000.f, 8); } float keep(const uint8_t* v) { const float d = 1.f - PC(MIX); return P(MODE) >= 4 ? d * (1.f - PC(SPRING)) : d; }
    void run(const uint8_t* v, const uint8_t* port, float* l, float* r, int n, float) { MaelcumEngine::Params p; const unsigned s = P(SYNC); p.syncMode = s > 0; p.beatSyncIndex = 7; p.timeSeconds = tb::expo(P(TIME), .05f, 1.45f);
        float bpm = (float) llfx_master_bpm(port);
        if (s) { p.syncMode = false; const float beats = s == 1 ? .25f : s == 2 ? 1.f/3.f : s == 3 ? .5f : s == 4 ? .75f : s == 5 ? 1.f : s == 6 ? 1.5f : 2.f; float t = beats * 60.f / bpm; while (t > 1.45f) t *= .5f; p.timeSeconds = t; }
        p.mode = (int) P(MODE); p.feedback = PC(FEEDBACK) * 1.1f; p.mix = PC(MIX); p.grain = PC(HISS); p.wowFlutter = PC(WOW); p.tapeAgeIndex = (int) P(AGE); p.reverbMix = PC(SPRING);
        e.setParams(p, true, bpm); e.process(l, r, n, p, true, false); for (int i = 0; i < n; ++i) { l[i] = MaelcumEngine::limit(l[i]); r[i] = MaelcumEngine::limit(r[i]); } } };
#include "module.h"
