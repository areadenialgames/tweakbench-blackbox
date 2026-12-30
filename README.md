# Tweakbench for Black Box

34 stereo effects and 40 ready-made presets for the M-VAVE Black Box pedal, free from [Tweakbench](https://www.tweakbench.com).

They are the sound engines of our [desktop plugins](https://www.tweakbench.com), rebuilt to run on the pedal: Revenant's reverb, the five stages of Pollen, Throb, Cairo, the step sequencers, the Kitchen effects, and a new one made for this pedal, **Rig**, where the effects play each other.

You don't need to open a menu. Plug in, step through the presets, and use the four scenes in each.

![Rig in the COMPUTE editor: five blocks, a step lane and six modulation routes](docs/images/rig.png)

## Install

You need a Black Box running **COMPUTE**, the free open-source firmware by alexknip-volgastimme. The effects are made for version 0.9.7.

1. **Install COMPUTE** with its [browser installer](https://alexknip-volgastimme.github.io/compute-blackbox/?version=0.9.7), in desktop Chrome or Edge with the pedal on USB. Under **Firmware**, choose **0.9.7 Latest**. It replaces the factory firmware, and it offers to save a backup of your pedal first. Say yes and keep that file.
2. **Download** `Tweakbench.compute-pack` from the [latest release](../../releases/latest).
3. Open the [COMPUTE editor](https://alexknip-volgastimme.github.io/compute-blackbox/editor.html), connect, choose **Memory**, then **Import**, and pick the file.
4. Choose the **TWEAKBENCH** bank.

Your own presets stay where they are: ours arrive in a bank of their own. To add single effects instead, import any of the `.llfx` files from `Tweakbench-effects.zip`.

## Play

| Do this | To get |
|--|--|
| Press a footswitch | The previous or next preset |
| Tap HOME, then press a footswitch | The previous or next scene, A to D |
| Hold the right footswitch (after tapping HOME) | Sample or freeze, in HOLD THE DOOR, YOINK, OCTAVE DOWN HERE and FROZEN PEAS |
| Hold the left footswitch, then tap the right one in time | Set the tempo. Tap left to go back |

Scene A is the preset's main sound. B, C and D take it somewhere else: add an echo, crush it, gate it, pump it.

**Some to start with:** FIRST LIGHT on anything slow. CHOP SHOP on a held chord. STAIRCASE on single notes. PUMP ROOM on a whole mix. HIT PARADE on drums. MAKE IT NICE when you just want it to sound better.

[All 40 presets](docs/PRESETS.md) · [All 34 effects and their controls](docs/EFFECTS.md)

### With a groovebox

The input is **mono**; the headphone output is **stereo**, and nearly every preset is wide. From a stereo source such as an OP-1, use an adapter made to sum left and right to mono, or send one side. Start with the source at about half volume.

The presets follow MIDI clock when the pedal receives one, and otherwise run at their own tempo.

![CHOP SHOP in the COMPUTE editor](docs/images/chop-shop.png)

## Rig

Five blocks (Grinder, filter, echo, Revenant, Bloom) in any order, and six routes that let anything move anything: the LFO, how hard you play, each new note, a random value, the echo's level, the reverb's tail and a 16-step lane can each drive cutoff, echo time, width, decay and fourteen more targets. SLOW TIDE, HIT PARADE, STEPPING STONES and LOST SIGNAL are built on it.

It needs most of a preset's memory, so pair it with small effects such as Throb, Grinder or Strainer.

## Good to know

- This is version 0.1.0, tested on one pedal with COMPUTE 0.9.7. Please [report](../../issues) what breaks.
- The presets use 64-frame buffers (1.3 ms each) so that full chains have room. For your own small chains you can choose less in the editor.
- A preset has 248 KB of memory and one processor to share. Long delays and reverbs use most of either; the editor tells you when a chain doesn't fit.
- Spinner, Pickler, Icebox and Cloud have randomness in them, so they never play exactly the same twice.

## Copyright and licence

**The effects, their DSP and the presets are Copyright © 2002–2026 Tweakbench LLC.** We are releasing them so that you can experiment: open them up, change them, learn from them, put them in your own chains and share what you make.

The formal terms are the [GNU General Public License, version 3](LICENSE). In short: use, study, change and share the code freely; if you distribute something built from it, publish that source under the same licence and keep our copyright notice. There is no warranty. Music you make with the effects is entirely yours.

The names Tweakbench, Revenant, Pollen, Throb and the other effect names are ours and are not part of that licence. If you publish a changed version, please give it a name of its own.

Want to use the DSP in something closed? Ask us through [tweakbench.com](https://www.tweakbench.com).

This is an independent project. It is not made or endorsed by M-VAVE or by the makers of COMPUTE. Thanks to them for a pedal worth hacking and a firmware that makes it possible. See [NOTICE](NOTICE.md) for credits.

## Build it yourself

<details>
<summary>Compile, test and tune</summary>

You need x86-64 Linux with Docker and Node 20 or later, a checkout of [COMPUTE](https://github.com/alexknip-volgastimme/compute-blackbox) next to this one (we built 0.1.0 against `b0ff0fff`), and its compiler (`tools/setup-toolchain.sh` in that checkout).

```sh
./build.sh                    # all effects into out/, and the pack into dist/
./build.sh Grinder Rig        # only these
./emulate.sh presets          # every preset on the real firmware, in COMPUTE's emulator
```

The effects also compile for an ordinary computer (Python with NumPy, and clang), which is the quick way to hear a change:

```sh
python tests/build.py                       # everything the tests need
python tests/multi.py                       # each control does something, nothing blows up
LOOPS=/my/loops python presets/render.py --wav out/listen 3
```

`render.py` plays the presets on your own loops, named `mix-120.wav`, `drums-120.wav`, `piano-120.wav` and `bass-120.wav` (also at 90, 110 and 128; 16-bit stereo, 48 kHz), and sets each effect's level.

| Folder | What's in it |
|--|--|
| `dsp/` | The Tweakbench engines |
| `src/` | The pedal side of each effect |
| `shim/` | A small standard library that works without globals or a heap |
| `defs/table.py` | Every effect's controls, memory and layout |
| `presets/bank.py` | The presets, as text |
| `tests/`, `tools/` | Checks, compiler, packer, emulator, installer |

</details>

---

More instruments and effects at **[tweakbench.com](https://www.tweakbench.com)**.
