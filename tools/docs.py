"""Write docs/PRESETS.md and docs/EFFECTS.md from the definitions:  python tools/docs.py"""
import sys; sys.path[:0]=['defs','presets']; from table import *; from bank import BANK
ABOUT=dict(Grinder='Bit crusher. Works relative to how loud you play, so quiet sources crush the same way.',Toaster='Warm saturation.',Tenderizer='One-knob compressor with punch.',Strainer='Ladder low-pass filter that closes as you turn it up.',Whisk='Chorus and flange.',Spinner='Rotary speaker.',
Pickler='Lo-fi: wear, hiss, drop-outs and drift.',Skimmer='Spectral thinning: keeps only the strongest parts of the sound.',Mincer='Tempo-synced chopper.',Kneader='Tempo-synced pump and squeeze.',Emulsifier='Echo that blends into the dry sound.',Corkscrew='Delay whose repeats shift in pitch.',Percolator='Rhythmic multi-tap delay.',Spatula='Reverse delay.',
Kettle='Small bright reverb.',Baster='Spring reverb.',Proofer='Swelling pad reverb.',Icebox='Freezing grain reverb.',Cairo='Tempo-synced filter gate with its own envelope and drive.',Pudding='Granular pitch and time clouds.',Maelcum='Tape and dub delay with twelve modes.',Grumblebum='A synth that follows the pitch and level of what you play.',
Yoink='Sampler: hold the right footswitch to record, let go to loop.',Throb='Volume, filter and pan shaped by drawn curves in time with the tempo.',Breakdown='Sixteen-step filter sequencer.',Mashup='Sixteen-step delay sequencer.',Sideslip='Sixteen-step pitch sequencer.',Bloom='Ensemble chorus with up to seven voices.',Shape='Filter with eleven types, including vowels and combs, that follows your playing.',
Taps='Multi-tap delay with pitch, scatter and effects inside the feedback loop.',Cloud='Large shimmer reverb.',Hold='Freeze: hold the right footswitch to sustain the moment.',Revenant='Studio plate, hall and room reverb.',Rig='Five blocks in any order (Grinder, filter, echo, Revenant, Bloom) with an LFO, two followers, a 16-step lane and six modulation routes between them.')
KIND=dict(DRV='Drive',CMP='Dynamics',EQ='Filter',MOD='Modulation',SFX='Special',DLY='Delay',REV='Reverb',PIT='Pitch')
o=['# The 40 presets\n','Every preset has four scenes on the footswitches. Scene A is what you hear first.\n','| | Preset | BPM | What it does | Effects |','|--|--|--|--|--|']
for i,(n,b,t,s) in enumerate(BANK): o.append(f'| {i:02d} | **{n}** | {b} | {t} | {", ".join(dict.fromkeys(x[0] for x in s))} |')
open('docs/PRESETS.md','w').write('\n'.join(o)+'\n')
o=['# The effects and their controls\n','Memory is what an effect holds while it is in a preset, playing or bypassed. A preset has 248 KB in all.\n']
for n in ALL:
    s=module(n)[0]; o+=[f'## {n}\n',f'{ABOUT[n]}\n',f"*{KIND[s['category']]} · TB {n.upper()} · {s['state_bytes']/1024:.0f} KB*\n"]; seen=[]
    for p in s['parameters']:
        q=p['name'].rsplit(' ',1); k=q[0]+' 1–16' if len(q)==2 and q[1].isdigit() and n!='Rig' and int(q[1])<=16 else p['name']
        if k in seen: continue
        seen.append(k); c=p.get('choices')
        o.append(f"- **{k}**: "+(', '.join(c) if c and len(c)<=16 else f'{c[0]} to {c[-1]}' if c else 'on or off' if p['max']==1 else f"{p['min']} to {p['max']}"))
    o.append('')
open('docs/EFFECTS.md','w').write('\n'.join(o))
