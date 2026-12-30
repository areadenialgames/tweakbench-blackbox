// Throb - tempo-synced volume, filter and pan shaper. (C) 2026 Tweakbench LLC, GPL-3.0-only
#include "common.h"
#include "params/Throb.h"
#include "Plugins/Throb/Source/DSP/ThrobEngine.h"
struct Fx { ThrobEngine e; Throb::CurveTable t[3]; uint32_t made; int step; unsigned tick;
    // Curves are redrawn one cell per 64 frames, so a new shape never costs a late buffer.
    void curve(const uint8_t* v) { const uint32_t k = 1u + P(SHAPE) + 16u * P(CELLS) + 256u * P(F_SHAPE) + 4096u * P(P_SHAPE) + 65536u * P(SKIP); if (k != made) { made = k; step = 0; } const int cells = 1 + (int) P(CELLS); if (step >= 3 * cells || (tick++ & 3)) return;
        const int j = step / cells, c = step % cells; ++step; const unsigned skip = P(SKIP), s = j == 0 ? P(SHAPE) : j == 1 ? P(F_SHAPE) : P(P_SHAPE); const bool open = skip == 1 ? c % 4 == 3 : skip == 2 ? c % 2 == 1 : skip == 3 ? (c % 8 == 2 || c % 8 == 5) : false; Throb::stampCell(t[j], c, cells, open ? Throb::Shape::open : (Throb::Shape) s, 0.f); }
    void start(const uint8_t* v) { made = 0; step = 0; tick = 0; for (auto& c : t) for (int i = 0; i < Throb::kNumPoints; ++i) c[(size_t) i] = 1.f; e.prepare(48000.f, 16, (PC(FILTER) - .5f) * 2.f); }
    void run(const uint8_t* v, const uint8_t* port, float* l, float* r, int n, float ppq) { curve(v); ThrobEngine::Params p; p.rateIndex = (int) P(RATE); p.phase = PC(PHASE); p.swing = PC(SWING); p.smoothMs = tb::expo(P(SMOOTH), .5f, 60.f);
        p.triggerMode = P(TRIGGER) ? 2 : 0; p.triggerSensitivity = PC(SENS); p.volDepth = (PC(VOLUME) - .5f) * 2.f; p.volXoverHz = P(XOVER) >= 100 ? 20000.f : tb::expo(P(XOVER), 60.f, 8000.f); p.filterLinked = p.panLinked = false; p.filtDepth = (PC(FILTER) - .5f) * 2.f;
        p.filtCutoffHz = tb::expo(P(CUTOFF), 80.f, 18000.f); p.filtResonance = PC(RESO); p.filtType = (int) P(F_TYPE); p.panDepth = (PC(PAN) - .5f) * 2.f; p.mix = PC(MIX); for (int j = 0; j < 3; ++j) p.curves[(size_t) j] = &t[j];
        ThrobEngine::Transport q; q.isPlaying = q.hasBpm = q.hasPpq = true; q.bpm = (float) llfx_master_bpm(port); q.ppq = ppq; float* c[2] = { l, r }; e.process(c, 2, n, nullptr, 0, p, q); } };
#include "module.h"
