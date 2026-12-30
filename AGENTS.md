# AGENTS.md

Tweakbench effects for the M-VAVE Black Box running COMPUTE (LLFX modules, ABI 1.6).

- `defs/table.py` defines every effect: controls, bit layout, memory, editor layout. After changing it run `python3 defs/table.py` (writes `src/params/`) and `python3 tools/docs.py` (writes `docs/`).
- `dsp/` is exported from the desktop plugins. Fix a sound engine there first; keep pedal-only behaviour in `src/`.
- `presets/bank.py` is the source of the presets; `presets/render.py` sets levels and writes `presets/bank.json`, which `tools/pack.mjs` packs.
- Check before a release: `tests/build.py`, `tests/room.py`, `tests/multi.py`, `tests/rigtest.py`, `tests/check.py`, `./emulate.sh effects`, `./emulate.sh presets`, then the real pedal. The pedal runs about 1.4 times as long as the emulator says.

## Rules of the pedal

- A module is one block of position-independent code: no globals, no constant tables, no vtables, no double precision. `tools/link.py` refuses anything else.
- Memory arrives zeroed and is fixed at build time. Delay lines are carved from it by `tb::prefill`, which plants pointers in the engine **before** its constructor runs: never give a member that holds a vector a `{}` initialiser, and initialise every plain member yourself.
- Nothing may be slow once. Work such as drawing a curve or clearing a buffer is spread over blocks, and effects start one after another (`TB_WAIT`) because a preset's effects all wake in the same block.
- Changing a control's order, width or range breaks saved presets: raise the module's version and add a migration.
- Levels vary by 30 dB between sources. Anything that depends on absolute level uses `tb::Range`.

Project instructions live in this file only.
