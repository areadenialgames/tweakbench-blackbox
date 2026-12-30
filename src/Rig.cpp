// Rig - grinder, filter, echo, Revenant and Bloom in any order, with one modulation bus that reaches all of them.
// (C) 2026 Tweakbench LLC, GPL-3.0-only
#include "common.h"
#include "params/Rig.h"
#include "DSP/Effects/TBBitcrusher.h"
#include "DSP/Utilities/TBTransferCurves.h"
#define TB_PREDELAY_S 0.12f
#include "Dattorro.h"
#include "Plugins/Pollen/Source/DSP/PollenBloom.h"
#define GET(x) P(x)
#define PCT(x) PC(x)

enum Block { bOff, bGrind, bFilter, bEcho, bRev, bBloom };
enum Source { sOff, sPick, sHit, sRandom, sLfo, sEcho, sTail, sStep, kSources };
enum Dest { dOff, dGrit, dCutoff, dReso, dTime, dRepeats, dETone, dEMix, dRMix, dDecay, dSize, dRTone, dRMod, dLfoRate, dWidth, dLevel, dBDepth, dBRate, dBMix, kDests };
static constexpr int kEchoFrames = 26400;          // 1.1 s of stereo at 24 kHz, 16-bit
static constexpr float kEchoRate = 24000.f;

struct Echo {
    std::S16* line; int pos; unsigned odd; float delay, lp[2], heldL, heldR, prevL, prevR, wetL, wetR;
    BBI float read(int ch, float d) const {
        float p = (float) pos - d; if (p < 0.f) p += (float) kEchoFrames;
        int a = (int) p; float f = p - (float) a; if (a >= kEchoFrames) a -= kEchoFrames; int b = a + 1; if (b >= kEchoFrames) b = 0;
        const float x = line[2 * a + ch], y = line[2 * b + ch]; return x + (y - x) * f;
    }
    static BBI float soft(float x) { x = std::clamp(x, -1.5f, 1.5f); return x - x * x * x * .14814815f; }   // reaches 1.0 at 1.5
    BBI void run(float* l, float* r, unsigned n, float target, float fb, float damp, float mix, float width, bool pingPong) {
        for (unsigned i = 0; i < n; ++i) {
            if ((odd ^= 1) != 0) { heldL = l[i]; heldR = r[i]; }
            else {
                delay += (target - delay) * .0004f;                       // tape-style glide, about 0.1 s
                prevL = wetL; prevR = wetR;
                lp[0] += damp * (read(0, delay) - lp[0]); lp[1] += damp * (read(1, pingPong ? delay : delay + width * 360.f) - lp[1]);   // right side up to 15 ms late
                const float a = (heldL + l[i]) * .5f, b = (heldR + r[i]) * .5f; wetL = lp[0]; wetR = lp[1];
                if (pingPong) {                                           // in on the left, then side to side; WIDTH sets how far
                    line[2 * pos] = soft((a + b) * .5f + wetR * fb); line[2 * pos + 1] = soft(wetL * fb);
                    const float mid = (wetL + wetR) * .5f; wetL = mid + (wetL - mid) * width; wetR = mid + (wetR - mid) * width;
                } else { line[2 * pos] = soft(a + wetL * fb); line[2 * pos + 1] = soft(b + wetR * fb); }
                if (++pos >= kEchoFrames) pos = 0;
            }
            const float h = odd ? 1.f : .5f;                              // 24 -> 48 kHz, linear
            l[i] += (prevL + (wetL - prevL) * h) * mix; r[i] += (prevR + (wetR - prevR) * h) * mix;
        }
    }
};
struct Svf { float a[2], b[2], g;
    BBI void run(float* l, float* r, unsigned n, float target, float k, int type) {
        const float step = (target - g) / (float) n;
        for (unsigned i = 0; i < n; ++i) {
            g += step; const float d = 1.f / (1.f + g * (g + k));
            for (int c = 0; c < 2; ++c) { float& x = c ? r[i] : l[i];
                const float hp = (x - (g + k) * a[c] - b[c]) * d, bp = g * hp + a[c], lp = g * bp + b[c];
                a[c] = g * hp + bp; b[c] = g * bp + lp; x = type == 0 ? lp : type == 1 ? bp * k * 1.4f : hp; }
        }
    } };
struct State {
    uint32_t ready; tb::Entry entry; tb::Range range; std::Arena arena; tb::Clock clock; float gain; uint32_t slots, want; float fade;
    float src[kSources], base[kDests], fast, slow, hit, rnd, rndTarget, drift, phase, echoLevel, tailLevel; int holdoff; uint32_t rng;
    float dc[2]; unsigned clearEcho, clearRev, clearBloom; uint8_t *revPool, *bloomPool; unsigned revBytes, bloomBytes; float bloomMix;
    float l[16], r[16], dl[16], dr[16];
    Tweakbench::TBBitcrusher crush; Svf svf; Echo echo; Tweakbench::TBDattorroReverb rev; Pollen::Bloom bloom; uint8_t pool[1];
};
static BBI float smooth(float& s, float t, float c) { s += (t - s) * c; return s; }
static BBI float rnd01(uint32_t& r) { r ^= r << 13; r ^= r >> 17; r ^= r << 5; return (float) (r >> 8) * (1.f / 16777216.f); }
static __attribute__((noinline)) void start(State& s, uint8_t* end) {
    s.arena.at = (uint8_t*) (((uintptr_t) s.pool + 15) & ~(uintptr_t) 15); s.arena.end = end;
    s.echo.line = (std::S16*) s.arena.at; s.arena.at += kEchoFrames * 4; s.echo.delay = 12000.f;
    volatile uintptr_t* w = (volatile uintptr_t*) &s.rev; for (size_t i = 0; i < sizeof(s.rev) / sizeof(*w); ++i) w[i] = (uintptr_t) &s.arena;
    s.revPool = s.arena.at; new (&s.rev) Tweakbench::TBDattorroReverb; s.rev.prepare(48000.f, 16); s.rev.setColor(2);
    s.revBytes = (unsigned) (s.arena.at - s.revPool); s.clearEcho = kEchoFrames * 4; s.clearRev = s.revBytes;
    s.bloomPool = s.arena.at; tb::prefill(s.bloom, s.arena); new (&s.bloom) Pollen::Bloom; s.bloom.prepare(48000.f); s.bloom.setVoices(4); s.bloomBytes = s.clearBloom = (unsigned) (s.arena.at - s.bloomPool);
    new (&s.crush) Tweakbench::TBBitcrusher; s.svf.g = .1f; s.rng = 0x54574247u; s.want = 0xffffffffu; s.gain = 1.f; s.base[dLevel] = 1.f; s.ready = 1;
}
// A block that leaves the chain has its delay memory wiped 1 KB per block, so it never returns with an old tail.
static BBI void wipe(uint8_t* p, unsigned size, unsigned& at) { unsigned e = std::min(at + 1024u, size); for (; at + 4 <= e; at += 4) *(volatile uint32_t*) (p + at) = 0; if (e == size) at = size; }
static BBI float peak(const float* a, const float* b, unsigned n) { float m = 0.f; for (unsigned i = 0; i < n; ++i) m = std::max(m, std::max(std::abs(a[i]), std::abs(b[i]))); return m; }

#ifdef HOST
extern "C" int tb_used(void* mem) { State& s = *(State*) mem; return (int) (s.arena.at - (uint8_t*) mem); }
#endif
extern "C" void llfx_process(void* mem, const uint8_t* port, int32_t* io, unsigned frames)
{
    State& s = *static_cast<State*>(mem);
    const uint8_t* v = llfx_parameter_data(port);
    if (!s.ready) { if (s.entry.wait()) return; start(s, (uint8_t*) mem + STATE_BYTES); }
    s.entry.before(io, frames);
    const float dt = (float) frames * (1.f / 48000.f);
    const float ppq = s.clock.ppq(port); s.gain += (tb::level(GET(INPUT)) - s.gain) * .1f;
    tb::in(io, s.l, s.r, frames); for (unsigned i = 0; i < frames; ++i) { s.l[i] *= s.gain; s.r[i] *= s.gain; }

    // --- sources
    const float in = peak(s.l, s.r, frames), sens = std::exp(PCT(PICK_SENS) * 3.5f);
    const float rel = .02f * std::exp(PCT(RELEASE) * 4.f), relC = std::min(1.f, dt / rel);
    smooth(s.fast, in, in > s.fast ? .7f : std::min(1.f, dt * 60.f)); smooth(s.slow, in, in > s.slow ? dt * 25.f : dt * 12.f);
    if (s.holdoff > 0) s.holdoff -= (int) frames;
    s.src[sHit] -= s.src[sHit] * relC;
    if (s.holdoff <= 0 && s.fast * sens > .06f && s.fast > s.slow * 1.8f) { s.holdoff = 3840; s.src[sHit] = 1.f; s.rndTarget = rnd01(s.rng) * 2.f - 1.f; }
    const float hot = in * sens, lvl = hot / (1.f + hot);   // never pins, so a route keeps its shape at any input level
    smooth(s.src[sPick], lvl, lvl > s.src[sPick] ? .3f : relC);
    smooth(s.src[sRandom], s.rndTarget, std::min(1.f, dt * 120.f));
    smooth(s.src[sEcho], s.echoLevel * sens / (1.f + s.echoLevel * sens), .1f); smooth(s.src[sTail], s.tailLevel * sens / (1.f + s.tailLevel * sens), .1f);

    // --- routes: base knob + every route that targets it (last block's LFO, so a route can also bend the LFO rate)
    float n[kDests]; n[dOff] = 0.f; n[dGrit] = PCT(GRIT); n[dCutoff] = PCT(CUTOFF); n[dReso] = PCT(RESO); n[dTime] = PCT(TIME); n[dRepeats] = PCT(REPEATS);
    n[dETone] = PCT(ECHO_TONE); n[dEMix] = PCT(ECHO_MIX); n[dRMix] = PCT(REV_MIX); n[dDecay] = PCT(DECAY); n[dSize] = PCT(SIZE); n[dRTone] = PCT(REV_TONE); n[dRMod] = PCT(REV_MOD); n[dLfoRate] = PCT(LFO_RATE); n[dWidth] = PCT(ECHO_WIDTH); n[dLevel] = 1.f; n[dBDepth] = PCT(BLOOM_DEPTH); n[dBRate] = PCT(BLOOM_RATE); n[dBMix] = PCT(BLOOM_MIX);
    { const unsigned y = GET(ECHO_SYNC); if (y) { float t = 60.f / (float) llfx_master_bpm(port) * (y == 1 ? .25f : y == 2 ? 1.f/3.f : y == 3 ? .5f : y == 4 ? .75f : y == 5 ? 1.f : 1.5f); while (t > 1.07f) t *= .5f; n[dTime] = std::sqrt(std::max(0.f, (t - .02f) * (1.f/1.06f))); } }   // a route still bends a synced echo
#define ROUTE(k) { const unsigned a = GET(SOURCE_##k), d = GET(TARGET_##k); if (a < kSources && d < kDests) n[d] += s.src[a] * ((float) GET(AMOUNT_##k) - 50.f) * .02f; }
    ROUTE(1) ROUTE(2) ROUTE(3) ROUTE(4) ROUTE(5) ROUTE(6)
    s.src[sOff] = 0.f;
    for (int i = 0; i < kDests; ++i) smooth(s.base[i], std::clamp(n[i], 0.f, 1.f), .25f);
    const float* m = s.base;
    const unsigned sync = GET(LFO_SYNC);
    if (sync) { const float x = ppq / (.125f * (float) (1u << sync)), p = x - (float) (int) x; if (p < s.phase - .5f) s.drift = rnd01(s.rng) * 2.f - 1.f; s.phase = p; }   // 1/16 .. 4 bars
    else { s.phase += .05f * std::exp(m[dLfoRate] * 5.5f) * dt; if (s.phase >= 1.f) { s.phase -= 1.f; s.drift = rnd01(s.rng) * 2.f - 1.f; } }
    { const unsigned r = GET(STEP_RATE); const float beats = r == 0 ? .125f : r == 1 ? 1.f/6.f : r == 2 ? .25f : r == 3 ? 1.f/3.f : r == 4 ? .5f : r == 5 ? 1.f : r == 6 ? 2.f : 4.f;
      const unsigned at = (unsigned) (ppq / beats) % (GET(STEP_COUNT) + 1); const float g = (float) GET(STEP_GLIDE);
      smooth(s.src[sStep], ((float) llfx_bits(v, o_STEP_1 + 5 * at, 5) - 15.f) * (1.f/15.f), g < .5f ? .8f : std::min(.8f, dt * 160.f * std::exp(g * -.28f))); }
    const unsigned shape = GET(LFO_SHAPE); const float ph = s.phase;
    const float wave = shape == 0 ? std::sin(ph * 6.2831853f) : shape == 1 ? (ph < .5f ? ph * 4.f - 1.f : 3.f - ph * 4.f) : shape == 2 ? (ph < .5f ? 1.f : -1.f) : s.drift;
    smooth(s.src[sLfo], wave, shape == 3 ? std::min(1.f, dt * 8.f) : .4f);

    // --- chain order changes at the bottom of a short fade
    const uint32_t want = GET(SLOT_1) | GET(SLOT_2) << 4 | GET(SLOT_3) << 8 | GET(SLOT_4) << 12 | GET(SLOT_5) << 16;
    if (s.want == 0xffffffffu) s.slots = want;
    s.want = want; const float from = s.fade; const bool change = want != s.slots;
    s.fade = change ? std::max(0.f, s.fade - dt * 200.f) : std::min(1.f, s.fade + dt * 200.f);
    unsigned used = 0;
    for (int k = 0; k < 5; ++k) {
        const unsigned b = (s.slots >> (4 * k)) & 15; if (b == bOff || b > bBloom || (used >> b & 1)) continue;   // a block runs once
        used |= 1u << b;
        if (b == bGrind) {
            const float g = m[dGrit]; s.crush.setCrush(g < .004f ? 0.f : std::pow(g, .4f));                        // Grinder's own curve
            const float from = s.range.before(s.l, s.r, frames);
            for (unsigned i = 0; i < frames; ++i) {
                const float a = s.crush.processSample(s.l[i]), c = s.crush.processSample(s.r[i]);                  // deep crush sits off centre: take the offset out before it feeds the echo
                s.dc[0] += (a - s.dc[0]) * .0008f; s.dc[1] += (c - s.dc[1]) * .0008f; s.l[i] = a - s.dc[0]; s.r[i] = c - s.dc[1]; }
            s.range.after(s.l, s.r, frames, from);
        } else if (b == bFilter) {
            const float hz = 70.f * std::exp(m[dCutoff] * 5.2f);                                                  // 70 Hz .. 12.7 kHz
            s.svf.run(s.l, s.r, frames, std::tan(hz * (3.1415927f / 48000.f)), 1.9f - 1.78f * m[dReso], (int) GET(FILTER_TYPE));
        } else if (b == bBloom) {
            s.bloom.setGlass(GET(BLOOM_MODE) != 0); s.bloom.setTimeMs(9.f); s.bloom.setDepth(m[dBDepth]); s.bloom.setRateHz(.05f * std::exp(m[dBRate] * 4.8f)); s.bloom.setFeedback(0.f); s.bloom.setDrift(.3f); s.bloom.setWidth(1.f); s.bloom.update((int) frames);
            const float st = (m[dBMix] - s.bloomMix) / (float) frames; s.clearBloom = 0;
            for (unsigned i = 0; i < frames; ++i) { s.bloomMix += st; float x = 0.f, y = 0.f; s.bloom.process(s.l[i], s.r[i], x, y); s.l[i] += (x - s.l[i]) * s.bloomMix; s.r[i] += (y - s.r[i]) * s.bloomMix; }
        } else {
            for (unsigned i = 0; i < frames; ++i) { s.dl[i] = s.l[i]; s.dr[i] = s.r[i]; }
            if (b == bEcho) {
                const float sec = .02f + 1.06f * m[dTime] * m[dTime];
                s.echo.run(s.l, s.r, frames, sec * kEchoRate, m[dRepeats] * 1.05f, 1.f - std::exp(-6.2831853f / kEchoRate * 500.f * std::exp(m[dETone] * 3.f)), m[dEMix], m[dWidth], GET(PING_PONG) != 0);
                s.clearEcho = 0; float w = 0.f; w = std::max(std::abs(s.echo.wetL), std::abs(s.echo.wetR)); s.echoLevel = std::max(w, s.echoLevel * .98f);
            } else {
                const float mix = std::max(.0005f, m[dRMix]);   // the engine stops at exactly 0, which would freeze a ducked tail
                s.rev.setMix(mix); s.rev.setDecay(.3f * std::exp(m[dDecay] * 4.6f)); s.rev.setSize(m[dSize]); s.rev.setPreDelay(PCT(PREDELAY) * 118.f);
                { const float t = std::exp(m[dRTone] * 2.77f); s.rev.setHiDamp(1000.f * t); s.rev.setHiCut(2000.f * t); s.rev.setHiShelf(.8f - .4f * m[dRTone]); } s.rev.setModDepth(m[dRMod]); s.rev.setMode((int) GET(MODE));
                for (unsigned i = 0; i < frames; ++i) s.rev.process(s.l[i], s.r[i], s.l[i], s.r[i]);
                s.clearRev = 0; float w = 0.f; for (unsigned i = 0; i < frames; ++i) w = std::max(w, std::abs(s.l[i] - s.dl[i] * (1.f - mix))); s.tailLevel = std::max(w, s.tailLevel * .98f);
            }
        }
    }
    if (!(used >> bEcho & 1)) { wipe((uint8_t*) s.echo.line, kEchoFrames * 4, s.clearEcho); s.echoLevel *= .98f; s.echo.lp[0] = s.echo.lp[1] = s.echo.wetL = s.echo.wetR = 0.f; }
    if (!(used >> bRev & 1)) { wipe(s.revPool, s.revBytes, s.clearRev); s.tailLevel *= .98f; }
    if (!(used >> bBloom & 1)) { wipe(s.bloomPool, s.bloomBytes, s.clearBloom); s.bloomMix = 0.f; }
    if (change && s.fade <= 0.f) s.slots = want;
    const float step = (s.fade - from) / (float) frames; float g = from; const float out = m[dLevel] * tb::level(GET(LEVEL));
    for (unsigned i = 0; i < frames; ++i) { g += step; io[2*i] = llfx_audio_sample(Tweakbench::TransferCurves::identityKneeLimit(s.l[i], .8f, 1.f) * g * out * 8388608.f); io[2*i+1] = llfx_audio_sample(Tweakbench::TransferCurves::identityKneeLimit(s.r[i], .8f, 1.f) * g * out * 8388608.f); }
    s.entry.after(io, frames);
}
