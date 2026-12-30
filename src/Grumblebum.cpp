// Grumblebum - a synth that follows the pitch and level of what you play. (C) 2026 Tweakbench LLC, GPL-3.0-only
#include "common.h"
#include "params/Grumblebum.h"
#include "Plugins/Grumblebum/Source/DSP/GrumblebumEngine.h"
#include "DSP/Modulators/TBADSR.cpp"
struct Fx { GrumblebumEngine e; tb::Range range; void start(const uint8_t*) { range.peak = range.gain = 0.f; e.prepare(48000.f, false); }
    void run(const uint8_t* v, const uint8_t*, float* l, float* r, int n, float) { GrumblebumEngine::Params p; p.process = (float) P(TRACK); p.snapping = (float) P(SNAP); p.wave = (float) P(WAVE); p.pitch = (float) P(OCTAVE) - 2.f;
        p.preType = (float) P(PRE_TYPE); p.preCut = tb::expo(P(PRE_CUT), 40.f, 8000.f); p.preRez = PC(PRE_RES); p.postType = (float) P(POST_TYPE); p.postCut = tb::expo(P(POST_CUT), 40.f, 8000.f); p.postRez = PC(POST_RES);
        p.mix = PC(MIX); p.attack = tb::expo(P(ATTACK), .001f, 1.f); p.decay = tb::expo(P(DECAY), .001f, 1.f); p.sustain = PC(SUSTAIN); p.release = tb::expo(P(RELEASE), .001f, 2.f); const float s = std::exp(PC(SENS) * 3.f), follow = std::min(1.7f, range.follow(l, r, (unsigned) n) * 3.f);   // the voice is as loud as the player
        for (int i = 0; i < n; ++i) { l[i] *= s; r[i] *= s; } e.process(l, r, n, p); const float g = 1.f / s; const float m = p.mix; const float k = g * (1.f - m) + m * .3f * follow; for (int i = 0; i < n; ++i) { l[i] *= k; r[i] *= k; } } };
#include "module.h"
