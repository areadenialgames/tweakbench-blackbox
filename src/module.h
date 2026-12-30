// Frame for the multi-control effects. The including file defines struct Fx with
//   void start(const uint8_t* v)            parameters are read with P(NAME) (raw) and PC(NAME) (0..1)
//   void run(const uint8_t* v, const uint8_t* port, float* l, float* r, int n, float ppq)
//   float keep(const uint8_t* v)            HALF only: the engine's dry gain
#ifdef HALF
static constexpr int kDiv = 2;
#else
static constexpr int kDiv = 1;
#endif
#ifndef OUT_GAIN
#define OUT_GAIN tb::level(P(LEVEL))
#endif
struct State { uint32_t ready; tb::Entry entry; std::Arena arena; tb::Clock clock; float gain, keep; float l[16], r[16];
#ifdef HALF
    tb::Half h[2]; float hl[8], hr[8], xl[8], xr[8];
#endif
    Fx fx; uint8_t pool[1]; };
static __attribute__((noinline)) void boot(State& s, uint8_t* end, const uint8_t* v) {
    s.arena.at = (uint8_t*) (((uintptr_t) s.pool + 15) & ~(uintptr_t) 15); s.arena.end = end;
    tb::prefill(s.fx, s.arena); new (&s.fx) Fx; s.fx.start(v); s.gain = OUT_GAIN; s.keep = 1.f; s.ready = 1; }
#ifdef HOST
extern "C" int tb_used(void* mem) { State& s = *(State*) mem; return (int) (s.arena.at - (uint8_t*) mem); }
#endif
extern "C" void llfx_process(void* mem, const uint8_t* port, int32_t* io, unsigned frames)
{
    State& s = *static_cast<State*>(mem); const uint8_t* v = llfx_parameter_data(port);
    if (!s.ready) { if (s.entry.wait()) return; boot(s, (uint8_t*) mem + STATE_BYTES, v); }
    s.entry.before(io, frames);
    s.gain += (OUT_GAIN - s.gain) * .1f; tb::in(io, s.l, s.r, frames); const float ppq = s.clock.ppq(port);
#ifdef HALF
    const unsigned n = frames / 2; const float step = (s.fx.keep(v) - s.keep) / (float) n;
    for (unsigned i = 0; i < n; ++i) { s.hl[i] = s.xl[i] = s.h[0].down(s.l[2*i], s.l[2*i+1]); s.hr[i] = s.xr[i] = s.h[1].down(s.r[2*i], s.r[2*i+1]); }
    s.fx.run(v, port, s.hl, s.hr, (int) n, ppq);
    for (unsigned i = 0; i < n; ++i) { s.keep += step; const float k = s.keep; float a, b;
        s.h[0].up(s.hl[i] - s.xl[i] * k, a, b); s.l[2*i] = s.l[2*i] * k + a; s.l[2*i+1] = s.l[2*i+1] * k + b;
        s.h[1].up(s.hr[i] - s.xr[i] * k, a, b); s.r[2*i] = s.r[2*i] * k + a; s.r[2*i+1] = s.r[2*i+1] * k + b; }
#else
    s.fx.run(v, port, s.l, s.r, (int) frames, ppq);
#endif
    tb::out(io, s.l, s.r, frames, s.gain);
    s.entry.after(io, frames);
}
