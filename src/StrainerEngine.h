// Strainer for the pedal: the desktop ladder filter and knob mapping, retuned once per block.
#pragma once
#include "DSP/Effects/TBClassicLadder.h"
#include "Plugins/Strainer/Source/DSP/StrainerMapping.h"
struct StrainerEngine { Tweakbench::TBClassicLadder f[2]; float s, last, gain;
    void prepare(float sr, float k) { for (auto& x : f) { x.setTuning(Tweakbench::TBClassicLadder::Tuning::Accurate); x.setSampleRate(sr); x.setBassCompensation(0.f); x.reset(); } s = k; last = -1.f; gain = 1.f; }
    void process(float* l, float* r, int n, float target) {
        s += (target - s) * .06f; if (std::abs(target - s) < .0005f) s = target;
        if (s < .001f) return;
        if (s != last) { last = s; const auto m = Tweakbench::StrainerMapping::mapSift(s, 48000.f, false); gain = m.outputGain; for (auto& x : f) { x.setCutoff(m.cutoffHz); x.setResonance(m.resonance); } }
        for (int i = 0; i < n; ++i) { l[i] = f[0].process(l[i]) * gain; r[i] = f[1].process(r[i]) * gain; }
    } };
