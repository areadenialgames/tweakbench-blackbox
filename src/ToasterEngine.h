// Toaster for the pedal: TBTapeSaturation's curve and filters at 2x instead of 4x.
#pragma once
#include "common.h"
struct ToasterEngine {
    struct Bq { float b0, b1, b2, a1, a2; } bump, lowp, dcb; struct Z { float a, b; } z[2][3]; tb::Half h[2]; float w; int tick;
    static BBI Bq rbj(int type, float hz, float q, float g) { const float o = 6.2831853f * hz / 96000.f, c = std::cos(o), al = std::sin(o) / (2.f * q); Bq r; float a0;
        if (type == 0) { const float A = std::sqrt(g); a0 = 1.f + al / A; r.b0 = 1.f + al * A; r.b1 = -2.f * c; r.b2 = 1.f - al * A; r.a1 = -2.f * c; r.a2 = 1.f - al / A; }
        else { const float k = type == 1 ? 1.f - c : -(1.f + c); a0 = 1.f + al; r.b1 = k; r.b0 = r.b2 = std::abs(k) * .5f; r.a1 = -2.f * c; r.a2 = 1.f - al; }
        a0 = 1.f / a0; r.b0 *= a0; r.b1 *= a0; r.b2 *= a0; r.a1 *= a0; r.a2 *= a0; return r; }
    static BBI float run(const Bq& f, Z& s, float x) { const float y = f.b0 * x + s.a; s.a = f.b1 * x - f.a1 * y + s.b; s.b = f.b2 * x - f.a2 * y; return y; }
    ToasterEngine() {}
    void prepare(float, float k) { w = k; tick = 0; for (auto& c : z) for (auto& f : c) f.a = f.b = 0.f; for (auto& x : h) { volatile float* p = (volatile float*) &x; for (size_t i = 0; i < sizeof(x) / 4; ++i) p[i] = 0.f; } }
    void process(float* l, float* r, int n, float target) {
        if (target < .0001f && w < .0005f) { w = 0.f; return; }
        w += (target - w) * .05f;
        if (tick-- <= 0) { tick = 15; bump = rbj(0, 80.f, .7f, 1.f + w * w); lowp = rbj(1, std::max(4000.f, 20000.f - w * w * 16000.f), .707f, 1.f); dcb = rbj(2, 10.f, .707f, 1.f); }
        const float drive = 1.f + w * w * 14.f, g = 1.f / std::sqrt(drive);
        for (int c = 0; c < 2; ++c) { float* x = c ? r : l;
            for (int i = 0; i < n; ++i) { float y[2]; h[c].up(x[i], y[0], y[1]);
                for (float& q : y) { const float d = q * drive; float t = std::tanh(d); t += w * .1f * t * t * (d > 0.f ? 1.f : -1.f);
                    t = run(dcb, z[c][2], run(lowp, z[c][1], run(bump, z[c][0], t))) * g; q = q * (1.f - w) + t * w; }
                x[i] = h[c].down(y[0], y[1]); } }
    }
};
