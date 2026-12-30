"""The factory bank: 40 presets x 4 scenes. Each block is (effect, settings, scenes it is on in).
LEVEL is set by presets/render.py so every effect gives back what it was given; a preset may trim that with 'TRIM' (dB)."""
A,B,AB,ALL4='A','B','AB','ABCD'
def k(n,v,sc=ALL4,**o): return (n,{'KNOB':v,**o},sc)
def m(n,sc=ALL4,**o): return (n,{a.replace('__','/').replace('_',' '):b for a,b in o.items()},sc)
def steps(s): return [int(c=='x') for c in s.replace(' ','')]
SAW,SQ=1,3
BANK=[
# ---- 00-09: one of everything
('FIRST LIGHT',120,'Shimmer over everything. B adds a pump, C grit, D gates the glow.',[
  k('Grinder',82,'C'), m('Bloom','AC',DEPTH=55,RATE=30,MIX=45,VOICES=2,WIDTH=100), m('Cloud',SIZE=78,DECAY=66,SHIMMER=46,A__B=35,TONE=72,MIX=58,MOD=40,PREDELAY=45), m('Throb','B',RATE=8,SHAPE=1,VOLUME=88,SMOOTH=45,RETRIG=1), m('Throb','D',RATE=5,SHAPE=5,CELLS=7,SKIP=3,VOLUME=96,SMOOTH=30,PAN=78,RETRIG=1)]),
('TAPE HOLIDAY',90,'Dub echo on worn tape. B opens the spring, C sweeps, D throws it all in.',[
  k('Toaster',38), k('Strainer',62,'C'), m('Maelcum','AC',SYNC=4,MODE=2,FEEDBACK=58,MIX=46,WOW=42,AGE=1,HISS=4,SPRING=0), m('Throb','CD',RATE=12,SHAPE=9,VOLUME=50,PAN=84,FILTER=22,CUTOFF=88,F_SHAPE=9,RESO=30,RETRIG=1), k('Baster',46,'B'), k('Whisk',34,'ABD')]),
('SLOW TIDE',100,'The rig breathing over two bars. B grinds it, C sifts it, D lets the waves in.',[
  k('Grinder',82,'B'), m('Rig',SLOT_1=2,SLOT_2=3,SLOT_3=4,SLOT_4=0,SLOT_5=0,CUTOFF=52,RESO=38,ECHO_SYNC=4,REPEATS=52,ECHO_MIX=42,ECHO_WIDTH=90,PING_PONG=1,ECHO_TONE=58,REV_MIX=42,DECAY=66,SIZE=78,REV_TONE=52,REV_MOD=55,MODE=5,LFO_SYNC=6,LFO_SHAPE=0,SOURCE_1=4,TARGET_1=2,AMOUNT_1=66,SOURCE_2=1,TARGET_2=2,AMOUNT_2=64,SOURCE_3=1,TARGET_3=8,AMOUNT_3=36,SOURCE_4=3,TARGET_4=14,AMOUNT_4=70), m('Throb','CD',RATE=13,SHAPE=9,VOLUME=50,PAN=88,P_SHAPE=9,SMOOTH=60,RETRIG=1), k('Strainer',66,'C')]),
('CHOP SHOP',120,'A sixteen-step filter that turns anything into a riff. B echoes, C chops, D flies away.',[
  m('Breakdown','ABD',GATE='xxxx x.xx x.xx xx.x',CUT=[50,30,42,24,56,20,36,46,30,58,22,40,52,26,44,60],RES=[7,4,8,5,9,4,7,9,5,10,4,8,9,5,8,11],RATE=3,GLIDE=22,RETRIG=1), k('Mincer',66,'C'), k('Emulsifier',62,'B'), k('Kettle',36,'ABC'), k('Tenderizer',40), m('Bloom','D',DEPTH=60,RATE=50,MIX=60,WIDTH=100)]),
('GLASS ORCHARD',110,'Four taps climbing an octave each time round. B warps, C bites, D chimes.',[
  k('Grinder',82,'C'), m('Taps',SYNC=3,TAPS=3,SPACING=62,RAMP=34,SCATTER=80,FEEDBACK=62,CROSS=70,LOOP_FX=3,FX_AMT=72,LOW_CUT=42,HIGH_CUT=78,MIX=58), k('Whisk',66,'BD'), k('Tenderizer',52,'CD')]),
('PUMP ROOM',124,'Instant sidechain. B adds air, C adds echo and heat, D turns the pump into a gate.',[
  k('Toaster',48,'ACD'), k('Tenderizer',46), k('Whisk',30,'ABC'), m('Throb','ABC',RATE=8,SHAPE=0,VOLUME=94,SMOOTH=35,FILTER=36,F_SHAPE=0,CUTOFF=92,RESO=22,RETRIG=1), m('Throb','D',RATE=5,SHAPE=6,CELLS=7,SKIP=1,VOLUME=98,SMOOTH=18,RETRIG=1), k('Emulsifier',42,'CD'), k('Kettle',44,'BD')]),
('ICE PALACE',100,'Grains freeze behind every note. B melts, C cracks, D blinks.',[
  k('Icebox',60), k('Strainer',40,'B'), k('Grinder',82,'C'), k('Toaster',42,'BC'), m('Throb','D',RATE=2,SHAPE=5,CELLS=15,SKIP=3,VOLUME=90,SMOOTH=26,PAN=84,RETRIG=1), m('Throb','B',RATE=11,SHAPE=9,VOLUME=50,PAN=90,SMOOTH=60,RETRIG=1)]),
('GHOST CHOIR',90,'Your playing sings vowels into a cathedral. B changes the vowel, C whispers, D stutters.',[
  m('Shape','ACD',TYPE=7,CUTOFF=48,RESO=52,MORPH=28,ENV=78,ATTACK=26,RELEASE=62,MIX=82), m('Shape','BD',TYPE=7,CUTOFF=60,RESO=62,MORPH=72,ENV=26,ATTACK=30,RELEASE=58,MIX=86), k('Grinder',82,'C'), m('Throb','D',RATE=2,SHAPE=8,VOLUME=86,SMOOTH=30,RETRIG=1), m('Revenant',MIX=48,DECAY=76,SIZE=82,PREDELAY=24,TONE=62,MOD=52,MODE=4)]),
('ROBOT LUNCH',110,'A saw synth tracks you and the filter gate dances. B echoes, C goes low, D all of it.',[
  m('Grumblebum','ABD',WAVE=1,OCTAVE=2,SENS=52,POST_CUT=66,POST_RES=42,ATTACK=4,DECAY=52,SUSTAIN=62,RELEASE=40,MIX=66), m('Grumblebum','C',WAVE=3,OCTAVE=1,SENS=52,POST_CUT=54,POST_RES=48,ATTACK=3,DECAY=46,SUSTAIN=55,RELEASE=36,MIX=74), m('Cairo','ACD',SPEED=3,ATTACK=6,DECAY=42,SUSTAIN=26,RELEASE=32,CUTOFF=64,RESO=38,FILTER=78,DRIVE=26,MIX=86,RETRIG=1), k('Emulsifier',48,'BD'), k('Kettle',36)]),
('HOLD THE DOOR',100,'Hold the right footswitch to freeze the moment, then play over it. B swirls, C crushes, D pulses.',[
  k('Toaster',30), m('Hold',LENGTH=66,DENSITY=78,GRAIN=80,SPRAY=62,SPREAD=92,DRY=86,MIX=86), k('Whisk',68,'B'), k('Grinder',82,'C'), m('Throb','D',RATE=5,SHAPE=9,VOLUME=88,SMOOTH=40,PAN=74,RETRIG=1)]),
# ---- 10-19: rooms and weather
('COLD STORAGE',90,'A huge dark hall. B adds a slow chorus, C skims the top, D holds its breath.',[
  k('Skimmer',68,'C'), m('Bloom','B',DEPTH=60,RATE=24,MIX=55,DRIFT=55,WIDTH=100), m('Revenant',MIX=52,DECAY=82,SIZE=90,PREDELAY=30,TONE=42,MOD=60,MODE=5), m('Throb','D',RATE=11,SHAPE=10,VOLUME=96,SMOOTH=50,RETRIG=1)]),
('SPRING CLEAN',110,'A real splashy spring. B drives it, C twists the repeats, D bounces off the walls.',[
  k('Toaster',52,'BD'), k('Tenderizer',44), k('Corkscrew',44,'CD'), k('Baster',58,'ABC'), k('Emulsifier',50,'D')]),
('HALF ASLEEP',80,'Pads rise out of whatever you play. B rounds it off, C opens up, D drifts.',[
  m('Shape','B',TYPE=1,CUTOFF=52,RESO=26,ENV=62,ATTACK=30,RELEASE=66,MIX=100), k('Proofer',84), k('Grinder',82,'C'), m('Throb','D',RATE=14,SHAPE=9,VOLUME=50,PAN=92,FILTER=34,F_SHAPE=9,CUTOFF=86,RESO=24,SMOOTH=60,RETRIG=1)]),
('WOBBLE BOARD',140,'Filter wobble locked to tempo. B goes triplet, C bites harder, D breaks up the bar.',[
  k('Toaster',58), m('Throb','AC',RATE=5,SHAPE=9,VOLUME=50,FILTER=10,F_SHAPE=9,CUTOFF=78,RESO=62,SMOOTH=26,RETRIG=1), m('Throb','B',RATE=4,SHAPE=9,VOLUME=50,FILTER=8,F_SHAPE=0,CUTOFF=80,RESO=60,SMOOTH=20,RETRIG=1), m('Throb','D',RATE=2,SHAPE=5,CELLS=15,SKIP=3,VOLUME=92,FILTER=16,F_SHAPE=3,CUTOFF=84,RESO=56,SMOOTH=16,RETRIG=1), k('Grinder',42,'C'), k('Emulsifier',36,'BD'), k('Kettle',30)]),
('DOUBLE DUTCH',120,'Sixteen little delays take turns. B filters the pattern, C grinds it, D pumps.',[
  k('Grinder',82,'C'), m('Mashup',GATE='x..x ..x. .x.x ..xx',TIME=[8,16,12,24,8,32,16,20,40,12,24,16,8,28,20,48],FB=[9,6,8,10,7,11,8,9,12,7,9,8,10,11,9,12],RATE=3,TYPE=3,MIX=52,RETRIG=1), m('Breakdown','B',GATE='xxxx x.xx xxxx x.xx',CUT=[56,34,46,26,60,30,42,22,52,36,58,28,48,24,40,62],RES=[8,4,7,4,9,5,7,4,8,5,9,4,8,4,7,10],RATE=3,GLIDE=24,RETRIG=1), m('Bloom',DEPTH=46,RATE=34,MIX=44,WIDTH=100), m('Throb','D',RATE=8,SHAPE=0,VOLUME=88,SMOOTH=34,RETRIG=1)]),
('STAIRCASE',110,'One note becomes an arpeggio. B follows with a filter, C crunches, D pulses.',[
  k('Grinder',82,'C'), m('Sideslip',GATE='xxxx xxxx xxxx xxxx',PITCH=[24,31,36,43,36,31,24,19,24,31,36,40,36,31,28,19],SIZE=[7]*16,RATE=3,TYPE=1,MIX=66,RETRIG=1), m('Cairo','BD',SPEED=5,ATTACK=6,DECAY=48,SUSTAIN=30,RELEASE=36,CUTOFF=66,RESO=44,FILTER=80,DRIVE=18,MIX=84,RETRIG=1), m('Bloom',DEPTH=44,RATE=32,MIX=44,WIDTH=100), m('Throb','D',RATE=8,SHAPE=1,VOLUME=84,SMOOTH=40,RETRIG=1)]),
('TWISTER',120,'Repeats that spiral down the drain. B opens the room, C stirs, D doubles back.',[
  k('Corkscrew',74), k('Kettle',46,'BD'), k('Emulsifier',52,'D'), k('Whisk',50,'C'), k('Tenderizer',36)]),
('BIT PARTY',128,'Eight-bit bounce. B steps the filter, C falls apart, D rides the echo.',[
  k('Grinder',58,'ABD'), k('Pickler',62,'C'), m('Breakdown','B',GATE='x.x. x.xx x.x. xxx.',CUT=[60,30,48,20,56,28,40,52,62,24,46,18,58,34,50,60],RES=[8,3,7,3,9,4,6,8,9,3,7,3,8,5,7,10],RATE=3,GLIDE=10,RETRIG=1), m('Bloom','ABC',DEPTH=40,RATE=40,MIX=40,WIDTH=100), m('Throb','D',RATE=2,SHAPE=5,CELLS=7,SKIP=3,VOLUME=94,SMOOTH=16,PAN=84,RETRIG=1), k('Emulsifier',58,'D'), k('Kettle',34,'CD'), k('Tenderizer',56)]),
('WARM PUDDING',100,'Clouds of grains an octave up. B sifts, C crumbles, D does both.',[
  m('Pudding',PITCH=36,PITCH_RAND=6,WINDOW=2,RATE=3,RATE_RAND=30,SIZE=8,SIZE_RAND=40,FEEDBACK=58,TIME=9,MIX=50), k('Strainer',58,'BD'), k('Grinder',82,'CD'), k('Spinner',34)]),
('LAST TUESDAY',90,'Every echo plays backwards. B softens it, C crushes it, D squeezes.',[
  k('Grinder',82,'C'), m('Taps',SYNC=7,TAPS=1,SPACING=50,RAMP=50,SCATTER=88,FEEDBACK=56,CROSS=80,REVERSE=2,LOOP_FX=1,FX_AMT=60,LOW_CUT=30,HIGH_CUT=68,ANALOG=40,MIX=60), k('Whisk',64,'BD'), k('Kneader',56,'D')]),
# ---- 20-29: the rig, and rhythm
('HIT PARADE',120,'Every hit kicks the filter open and throws an echo. B grinds, C pumps, D widens.',[
  k('Grinder',82,'B'), m('Rig',SLOT_1=2,SLOT_2=3,SLOT_3=4,SLOT_4=0,SLOT_5=0,CUTOFF=34,RESO=56,ECHO_SYNC=3,REPEATS=56,ECHO_MIX=16,ECHO_WIDTH=100,PING_PONG=1,ECHO_TONE=66,REV_MIX=22,DECAY=48,MODE=1,PICK_SENS=70,RELEASE=36,SOURCE_1=2,TARGET_1=2,AMOUNT_1=84,SOURCE_2=2,TARGET_2=7,AMOUNT_2=80,SOURCE_3=3,TARGET_3=3,AMOUNT_3=62,SOURCE_4=6,TARGET_4=2,AMOUNT_4=60), m('Throb','C',RATE=8,SHAPE=0,VOLUME=90,SMOOTH=34,RETRIG=1), k('Spinner',46,'D')]),
('STEPPING STONES',110,'The step lane plays the filter and the echo answers. B crushes, C gates, D sways.',[
  k('Grinder',82,'B'), m('Rig',SLOT_1=2,SLOT_2=3,SLOT_3=4,SLOT_4=0,SLOT_5=0,CUTOFF=48,RESO=60,ECHO_SYNC=4,REPEATS=54,ECHO_MIX=36,ECHO_WIDTH=100,PING_PONG=1,REV_MIX=26,DECAY=52,MODE=3,STEP_RATE=2,STEP_COUNT=15,STEP_GLIDE=2,STEP=[28,12,20,6,24,15,30,10,26,8,18,22,30,4,16,12],SOURCE_1=7,TARGET_1=2,AMOUNT_1=78,SOURCE_2=7,TARGET_2=14,AMOUNT_2=70,SOURCE_3=1,TARGET_3=2,AMOUNT_3=60,RETRIG=1), m('Throb','C',RATE=5,SHAPE=5,CELLS=7,SKIP=3,VOLUME=94,SMOOTH=20,RETRIG=1), k('Spinner',44,'D')]),
('LOST SIGNAL',90,'A radio drifting between stations. B breaks up, C tunes in, D spins the dial.',[
  m('Rig',SLOT_1=1,SLOT_2=2,SLOT_3=3,SLOT_4=4,SLOT_5=0,GRIT=30,CUTOFF=46,RESO=64,FILTER_TYPE=1,TIME=58,REPEATS=60,ECHO_MIX=40,ECHO_WIDTH=80,ECHO_TONE=40,REV_MIX=30,DECAY=60,REV_TONE=36,MODE=2,LFO_RATE=34,LFO_SHAPE=3,SOURCE_1=4,TARGET_1=2,AMOUNT_1=68,SOURCE_2=4,TARGET_2=4,AMOUNT_2=54,SOURCE_3=3,TARGET_3=1,AMOUNT_3=62,SOURCE_4=1,TARGET_4=8,AMOUNT_4=38), k('Mincer',70,'B'), k('Tenderizer',50,'ABD'), m('Throb','D',RATE=6,SHAPE=9,VOLUME=70,PAN=90,SMOOTH=40,RETRIG=1), k('Spinner',56,'C')]),
('CATHEDRAL CAR',124,'A vast hall riding the kick. B heats up, C gates, D strips it to the bones.',[
  k('Toaster',56,'B'), k('Strainer',56,'D'), m('Revenant',MIX=58,DECAY=80,SIZE=92,PREDELAY=0,TONE=66,MOD=44,MODE=4), m('Throb','ABD',RATE=8,SHAPE=0,VOLUME=98,SMOOTH=36,RETRIG=1), m('Throb','C',RATE=2,SHAPE=5,CELLS=15,SKIP=3,VOLUME=98,SMOOTH=18,RETRIG=1), k('Tenderizer',42)]),
('COFFEE BREAK',110,'Percolating repeats. B warms, C filters, D shuffles.',[
  k('Percolator',74), k('Toaster',72,'B'), m('Shape','C',TYPE=6,CUTOFF=60,RESO=46,MORPH=40,ENV=80,ATTACK=12,RELEASE=48,MIX=100), m('Throb','D',RATE=5,SHAPE=7,VOLUME=82,SWING=40,SMOOTH=22,RETRIG=1), k('Tenderizer',40)]),
('FLIP BOOK',120,'Phrases flip over in time. B stirs, C cuts, D pumps.',[
  k('Spatula',62), k('Whisk',54,'BC'), k('Mincer',76,'C'), m('Throb','D',RATE=8,SHAPE=0,VOLUME=90,SMOOTH=34,RETRIG=1), k('Baster',40,'AD'), k('Tenderizer',42,'ABC')]),
('SAW MILL',120,'A gated saw lead from any melody. B sprays echoes, C thins out, D goes wide.',[
  m('Grumblebum',WAVE=1,OCTAVE=2,SENS=56,POST_CUT=72,POST_RES=34,ATTACK=2,DECAY=44,SUSTAIN=50,RELEASE=38,MIX=80), m('Throb','ABD',RATE=2,SHAPE=5,CELLS=7,SKIP=3,VOLUME=92,SMOOTH=18,RETRIG=1), k('Strainer',60,'C'), k('Emulsifier',56,'BC'), k('Kettle',38,'ABC'), m('Bloom','D',DEPTH=62,RATE=46,MIX=60,WIDTH=100)]),
('BASEMENT',100,'A sub octave under the bass, tight and warm. B adds grip, C adds fuzz, D adds a room.',[
  m('Grumblebum',WAVE=0,OCTAVE=1,SENS=48,PRE_TYPE=0,PRE_CUT=46,POST_CUT=36,POST_RES=8,ATTACK=6,DECAY=60,SUSTAIN=80,RELEASE=40,MIX=38), k('Toaster',46), k('Whisk',26,'A'), k('Kneader',66,'B'), k('Grinder',82,'C'), k('Kettle',32,'D'), k('Tenderizer',46,'BCD')]),
('MAKE IT NICE',120,'Leave it on. Glue, width and a little air. B wider, C warmer, D closer.',[
  k('Toaster',26,'ABC'), k('Toaster',46,'D'), k('Tenderizer',34), m('Bloom','AB',DEPTH=40,RATE=26,MIX=36,WIDTH=100,DRIFT=30), k('Emulsifier',36,'BC'), k('Kettle',26,'ACD')]),
('TIN CAN ALLEY',110,'Small speaker, big attitude. B splashes, C rattles, D rings down the line.',[
  k('Whisk',34,'AC'),   k('Strainer',72), k('Grinder',36,'AC'), k('Toaster',56), k('Baster',52,'B'), k('Mincer',50,'C'), k('Corkscrew',46,'D')]),
# ---- 30-39: performance and wreckage
('YOINK',110,'Hold the right footswitch to sample, let go to loop. B pulses it, C filters, D wrecks it.',[
  m('Yoink',PITCH=24,LOOP=1,MONITOR=1,DELAY=34,FEEDBACK=34,MIX=62), m('Throb','B',RATE=5,SHAPE=0,VOLUME=86,SMOOTH=28,RETRIG=1), m('Cairo','C',SPEED=3,ATTACK=6,DECAY=40,SUSTAIN=34,RELEASE=30,CUTOFF=66,RESO=40,FILTER=80,DRIVE=20,MIX=88,RETRIG=1), k('Grinder',82,'D'), k('Spinner',30)]),
('OCTAVE DOWN HERE',90,'Sample with the right footswitch, hear it back an octave low. B swims, C grinds, D gates.',[
  m('Yoink',PITCH=12,LOOP=1,MONITOR=1,CRUSH=14,DELAY=46,FEEDBACK=44,MIX=66), k('Toaster',46), k('Spinner',28,'ACD'), k('Spinner',64,'B'), k('Grinder',82,'C'), m('Throb','D',RATE=2,SHAPE=5,CELLS=15,SKIP=3,VOLUME=94,SMOOTH=20,RETRIG=1)]),
('FROZEN PEAS',120,'Freeze with the right footswitch, sprinkled up an octave. B chimes, C chops, D spins.',[
  m('Hold',LENGTH=44,DENSITY=58,GRAIN=46,SPRAY=88,REVERSE=40,PITCH=36,SPREAD=100,DRY=84,MIX=84), k('Tenderizer',44), k('Whisk',50,'B'), m('Cairo','C',SPEED=5,ATTACK=4,DECAY=44,SUSTAIN=20,RELEASE=30,CUTOFF=72,RESO=30,FILTER=70,DRIVE=16,MIX=84,RETRIG=1), k('Spinner',62,'D')]),
('BROKEN LIFT',128,'Pitch falls through the floor in steps. B filters, C crushes, D stops on every landing.',[
  k('Grinder',82,'C'), m('Sideslip',GATE='xxxx x.xx xxxx xx.x',PITCH=[24,24,22,24,19,24,17,24,24,12,24,19,24,17,14,12],SIZE=[5,5,8,5,8,5,10,5,5,12,5,8,5,8,10,14],RATE=3,TYPE=3,MIX=78,RETRIG=1), m('Breakdown','B',GATE='xxxx xxxx xxxx xxxx',CUT=[60,52,46,40,34,30,26,22,60,50,42,36,30,26,22,18],RES=[6,6,7,7,8,8,9,9,6,7,8,9,10,11,11,12],RATE=3,GLIDE=30,RETRIG=1), m('Bloom',DEPTH=48,RATE=30,MIX=42,WIDTH=100), m('Throb','D',RATE=5,SHAPE=5,CELLS=7,SKIP=1,VOLUME=96,SMOOTH=14,RETRIG=1)]),
('RUBBER ROOM',120,'Every note bounces off tuned pipes. B flips the polarity, C stirs, D echoes off.',[
  m('Shape','ACD',TYPE=8,CUTOFF=42,RESO=66,SPREAD=30,ENV=62,ATTACK=8,RELEASE=40,MIX=66), m('Shape','B',TYPE=9,CUTOFF=36,RESO=70,SPREAD=20,ENV=36,ATTACK=8,RELEASE=44,MIX=70), k('Whisk',44,'C'), k('Emulsifier',50,'D'), k('Kettle',48), k('Tenderizer',44)]),
('GRAVEL PIT',110,'Crushed, squeezed and loud. B chops, C pickles, D opens the pit.',[
  k('Grinder',70), k('Kneader',60), k('Mincer',62,'B'), k('Pickler',54,'C'), m('Shape','D',TYPE=1,CUTOFF=70,RESO=44,ENV=60,ATTACK=10,RELEASE=50,MIX=100), k('Kettle',40,'ABD')]),
('NIGHT BUS',90,'Wet windows and slow lights. B adds a lead weight, C crackles, D slides by.',[
  m('Bloom','ABD',MODE=1,VOICES=3,DEPTH=52,RATE=26,MIX=50,DRIFT=60,WIDTH=100), k('Toaster',44,'B'), k('Pickler',62,'C'), k('Emulsifier',50), k('Kettle',56), m('Throb','D',RATE=12,SHAPE=9,VOLUME=50,PAN=90,FILTER=30,F_SHAPE=9,CUTOFF=84,RESO=30,SMOOTH=60,RETRIG=1)]),
('TELEGRAPH',128,'Gated code in stereo. B answers with echo, C stretches out, D hammers.',[
  m('Throb','ABC',RATE=2,SHAPE=6,CELLS=15,SKIP=3,VOLUME=98,PAN=92,P_SHAPE=5,SMOOTH=14,RETRIG=1), m('Cairo','D',SPEED=1,ATTACK=2,DECAY=34,SUSTAIN=10,RELEASE=22,CUTOFF=76,RESO=34,FILTER=72,DRIVE=34,MIX=92,RETRIG=1), k('Tenderizer',54), k('Emulsifier',72,'BD'), k('Kettle',44,'ACD'), k('Corkscrew',66,'C')]),
('BLACK HOLE',80,'The infinite one. B bends light, C tears it, D swallows the beat.',[
  k('Grinder',82,'C'), m('Bloom','B',DEPTH=70,RATE=18,MIX=62,DRIFT=70,WIDTH=100,FEEDBACK=30), m('Cloud',SIZE=100,DECAY=96,SHIMMER=30,PITCH_A=0,PITCH_B=4,A__B=50,TONE=46,LOWS=62,HIGHS=40,BUILD=70,MIX=78,MOD=62,PREDELAY=80), m('Throb','D',RATE=13,SHAPE=10,VOLUME=94,SMOOTH=50,FILTER=30,F_SHAPE=10,CUTOFF=90,RESO=30,RETRIG=1)]),
('CLOSING TIME',100,'One long goodbye. B lifts, C unravels, D fades into tape.',[
  k('Toaster',40), m('Shape','BD',TYPE=1,CUTOFF=60,RESO=34,ENV=66,ATTACK=24,RELEASE=62,MIX=100), k('Emulsifier',58), k('Corkscrew',58,'CD'), m('Bloom','ABC',DEPTH=50,RATE=30,MIX=46,WIDTH=100)]),
]
