// Bloom - Pollen's ensemble stage, 2 to 16 voices. (C) 2026 Tweakbench LLC, GPL-3.0-only
#include "common.h"
#include "params/Bloom.h"
#include "Plugins/Pollen/Source/DSP/PollenBloom.h"
struct Fx { Pollen::Bloom e; float mix; void start(const uint8_t* v) { e.prepare(48000.f); mix = PC(MIX); }
    void run(const uint8_t* v, const uint8_t*, float* l, float* r, int n, float) { const unsigned c = P(VOICES); e.setVoices(c < 4 ? 2 + 2 * (int) c : c == 4 ? 12 : 16); e.setGlass(P(MODE) != 0); e.setTimeMs(tb::expo(P(TIME), 1.f, 40.f)); e.setDepth(PC(DEPTH)); e.setRateHz(tb::expo(P(RATE), .02f, 10.f));
        e.setFeedback(PC(FEEDBACK) * .95f); e.setDrift(PC(DRIFT)); e.setWidth(PC(WIDTH)); e.update(n); const float step = (PC(MIX) - mix) / (float) n;
        for (int i = 0; i < n; ++i) { mix += step; float a, b; e.process(l[i], r[i], a, b); l[i] += (a - l[i]) * mix; r[i] += (b - r[i]) * mix; } } };
#include "module.h"
