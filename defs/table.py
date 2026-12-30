"""Every module: name -> build settings. Knob effects share src/knob.cpp."""
D='(1.f-%s*sm((knob-%s)/%s))'
KNOB={ # name: (id, category, knob, default, ram bytes, extra defines, half-rate KEEP, min dma, optimise)
'Grinder':(1,'DRV','GRIT',40,1024),'Toaster':(2,'DRV','WARMTH',45,2048),'Tenderizer':(3,'CMP','PUNCH',50,1024),'Strainer':(4,'EQ','SIFT',45,1024),
'Whisk':(5,'MOD','SWISH',50,12000),'Spinner':(6,'MOD','SPIN',55,2048),'Pickler':(7,'SFX','BRINE',50,12288),'Skimmer':(8,'SFX','SKIM',40,64000),
'Mincer':(9,'SFX','CHOP',50,1024),'Kneader':(10,'CMP','KNEAD',55,1024),
'Emulsifier':(11,'DLY','BLEND',45,90112),'Corkscrew':(12,'DLY','TWIST',45,0),'Percolator':(13,'DLY','PERK',50,0),'Spatula':(14,'DLY','FLIP',50,0),
'Kettle':(15,'REV','STEAM',45,64000),'Baster':(16,'REV','DRIP',45,0),'Proofer':(17,'REV','RISE',45,0),'Icebox':(18,'REV','FROST',55,0)}
TEMPO={'Mincer':'pos.hasPosition=pos.hasBpm=true','Kneader':'(void)0','Corkscrew':'(void)0','Percolator':'(void)0','Spatula':'(void)0'}
KEEP={'Corkscrew':D%('.35f','.6f','.4f'),'Percolator':D%('.45f','.55f','.45f'),'Spatula':D%('1.f','.5f','.5f'),'Baster':D%('.4f','.6f','.4f'),'Proofer':'(1.f-.55f*knob*knob)',
 'Icebox':'((1.f-.35f*std::min(1.f,knob/.86f))*(1.f-(s.engine.isHolding()?std::max(0.f,(knob-.9f)*10.f):0.f)))'}
HALF_TEMPO={'Corkscrew','Percolator','Spatula'}
OWN={'Toaster','Strainer'}
def knob_defines(n):
    h=f'{n}Engine.h' if n in OWN else f'Plugins/{n}/Source/DSP/{n}Engine.h'
    d=[f'ENGINE_HEADER="{h}"',f'ENGINE={n}Engine']
    if n in WIPE: d.append('WIPE=1')
    if n=='Grinder': d.append('AUTORANGE=1')
    if n in TEMPO: d.append('TEMPO='+TEMPO[n])
    if n in KEEP: d+=['HALF=1','KEEP='+KEEP[n]]
    if n in HALF_TEMPO: d.append('MIN_BPM=60.f' if n=='Corkscrew' else 'MIN_BPM=70.f')
    return d
VERSION=1
def param(name,lo,hi,default,bits,unit=None,**k):
    p=dict(name=name,min=lo,max=hi,default=default,step=1,bits=bits); p.update(k)
    if unit: p['unit']=unit
    return p
def knob_module(n):
    id,cat,knob,default,ram,*_=KNOB[n]
    if not ram: ram=RAM[n]
    P=[param(knob,0,100,default,7),param('LEVEL',0,100,50,7)]
    s=dict(id='0x%08x'%(0x54574400+id),version=VERSION,name='TB '+n.upper(),category=cat,abi_minor=4,sample_rate=48000,state_bytes=ram,latency_frames=0,parameters=P)
    if n in TEMPO:
        s['host_controls']=True
        if n!='Corkscrew': P.append(param('RETRIG',0,1,0,1,'retrig'))
    if n in FAST: s['optimize']='speed'
    return s,'knob.cpp',knob_defines(n)+[f'STATE_BYTES={ram}']
WIPE={'Whisk','Pickler','Skimmer','Emulsifier','Corkscrew','Percolator','Spatula','Kettle','Baster','Proofer'}
RAM={'Corkscrew':83968,'Percolator':176128,'Spatula':176128,'Baster':28672,'Proofer':196608,'Icebox':225280}
FAST={'Proofer','Baster','Icebox','Skimmer','Pickler','Spinner','Whisk','Emulsifier'}
MODULES={}
def module(n): return MODULES[n](n) if n in MODULES else knob_module(n)
ALL=list(KNOB)
ROOTS=[f'Plugins/{n}/Source/DSP/{n}Engine.h' for n in KNOB if n not in OWN]+['Common/Source/DSP/Effects/TBClassicLadder.h','Plugins/Strainer/Source/DSP/StrainerMapping.h']
# ---- multi-control effects. A control is (name, default) for 0..100, (name, default, [choices]), or (name, default, max, bits)
SYNC16=['1/128','1/64','1/32','1/24','1/16','1/12','1/8','1/6','1/4','1/3','1/4D','1/2','1/2D','1/1','1/1D','2/1']
ONOFF=['OFF','ON']; SHAPES=['PUMP','SOFT PUMP','HOLD PUMP','RAMP UP','RAMP DOWN','GATE','SHORT GATE','PLUCK','TRIANGLE','SINE','SWELL','OPEN','CLOSED']
SEMI=[f'{i-24:+d}' for i in range(49)]; BI=[f'{2*i-100:+d}' for i in range(101)]
RATES=['1/32','1/16T','1/16','1/16D','1/8T','1/8','1/8D','1/4T','1/4','1/4D','1/2T','1/2','1/2D','1 BAR','2 BARS','4 BARS']
STEPR=['1/4','1/8','1/8T','1/16','1/16T','1/32']; ORDER=['FORWARD','BACKWARD','BOUNCE','RANDOM']
RT=('RETRIG',0,'retrig'); LV=('LEVEL',50); FT=['LOW','HIGH','BAND','NOTCH']
def lanes(a,b,da,db,gates,ca=None):
    A=[(f'{a} {i+1}',da[i],ca) if ca else (f'{a} {i+1}',da[i],63,6) for i in range(16)]
    return [(f'GATE {i+1}',int(gates[i]),ONOFF) for i in range(16)]+A+[(f'{b} {i+1}',db[i],15,4) for i in range(16)]
STEPG=[('RATE',3,STEPR),('STEPS',15,[str(i+1) for i in range(16)]),('ORDER',0,ORDER),('SWING',0)]
MULTI={
'Cairo':dict(id=32,cat='MOD',src='Cairo.cpp',ram=4096,fast=1,P=[('SPEED',5,['1/64','1/32','1/16T','1/16','1/8T','1/8','1/4','1/4D','1/2','1 BAR']),('ATTACK',20),('DECAY',50),('SUSTAIN',70),('RELEASE',50),('CUTOFF',80),('RESO',20),('FILTER',60),('DRIVE',20),('SHAPE',50),('LIMIT',100),('MIX',100),LV,RT]),
'Pudding':dict(id=33,cat='DLY',src='Pudding.cpp',ram=248000,fast=1,half=1,d=['TB_GRAIN_SECONDS=0.9f'],P=[('PITCH',36,SEMI),('PITCH RAND',0),('WINDOW',1,['FLAT','SINE','GAUSS','SOFT','ROUND','TRIANGLE','TRAPEZE']),('RATE',4,SYNC16),('RATE RAND',10),('SIZE',4,SYNC16),('SIZE RAND',10),('FEEDBACK',40),('TIME',6,SYNC16),('MIX',45),LV],host=1),
'Maelcum':dict(id=34,cat='DLY',src='Maelcum.cpp',ram=190000,fast=1,half=1,d=['HISS_LEVEL=0.1f'],P=[('SYNC',4,['FREE','1/16','1/8T','1/8','1/8D','1/4','1/4D','1/2']),('TIME',50),('MODE',4,['HEAD 1','HEAD 2','1+2','HEAD 3','1+3 SPR','2+3 SPR','ALL SPR','H1 SPR','H2 SPR','1+2 SPR','H3 SPR','SPRING']),('FEEDBACK',50),('MIX',40),('WOW',30),('AGE',1,['NEW','USED','OLD']),('HISS',10),('SPRING',30),LV],host=1),
'Grumblebum':dict(id=35,cat='PIT',src='Grumblebum.cpp',ram=8192,fast=1,P=[('TRACK',0,['DIGITAL','ANALOG']),('SNAP',0,['NOTES','HERTZ']),('WAVE',1,['SINE','SAW','TRIANGLE','PULSE','NOISE']),('OCTAVE',1,['-2','-1','0','+1','+2']),('SENS',40),('PRE TYPE',0,FT),('PRE CUT',75),('PRE RES',10),('POST TYPE',0,FT),('POST CUT',70),('POST RES',20),('ATTACK',10),('DECAY',50),('SUSTAIN',80),('RELEASE',45),('MIX',60),LV]),
'Yoink':dict(id=36,cat='SFX',src='Yoink.cpp',ram=236000,fast=1,half=1,P=[('RECORD',0,ONOFF),('FOOT',1,'pedal_hold'),('PITCH',24,SEMI),('CRUSH',0),('START',0),('END',100),('POINT',0),('REVERSE',0,ONOFF),('LOOP',1,ONOFF),('MONITOR',1,ONOFF),('DELAY',0),('FEEDBACK',30),('MIX',50),LV]),
'Throb':dict(id=37,cat='MOD',src='Throb.cpp',ram=8192,fast=1,P=[('RATE',8,RATES),('SHAPE',0,SHAPES),('CELLS',0,[str(i+1) for i in range(16)]),('SKIP',0,['NONE','4TH','2ND','3-3-2']),('VOLUME',100,BI),('XOVER',100),('SMOOTH',40),('SWING',0),('PHASE',0),('F SHAPE',0,SHAPES),('FILTER',50,BI),('CUTOFF',90),('RESO',25),('F TYPE',0,['LOW','BAND','HIGH']),('P SHAPE',9,SHAPES),('PAN',50,BI),('TRIGGER',0,['CLOCK','INPUT']),('SENS',50),('MIX',100),LV,RT]),
'Breakdown':dict(id=38,cat='MOD',src='Steps.cpp',ram=4096,fast=1,wide=1,d=['BREAKDOWN=1','ENGINE=BreakdownEngine','ENGINE_HEADER="Plugins/Breakdown/Source/DSP/BreakdownEngine.h"','PARAMS="params/Breakdown.h"','RATE_DIV=1'],P=lanes('CUT','RES',[40,20,52,28,45,20,58,33,40,24,63,28,36,50,22,55],[6]*16,'1111111111111111')+STEPG+[('TYPE',0,['LOW','HIGH','BAND']),('GLIDE',30),('MIX',100),LV,RT]),
'Mashup':dict(id=39,cat='DLY',src='Steps.cpp',ram=200704,fast=1,wide=1,half=1,d=['MASHUP=1','ENGINE=MashupEngine','ENGINE_HEADER="Plugins/Mashup/Source/DSP/MashupEngine.h"','PARAMS="params/Mashup.h"','RATE_DIV=2'],P=lanes('TIME','FB',[8,8,16,8,24,8,16,32,8,8,16,12,40,8,20,48],[8]*16,'1010110110101101')+STEPG+[('TYPE',3,['TINY','TINY GLD','SHORT','SHORT GLD','LONG','LONG GLD']),('MIX',50),LV,RT]),
'Sideslip':dict(id=40,cat='PIT',src='Steps.cpp',ram=200704,fast=1,wide=1,d=['SIDESLIP=1','ENGINE=SideslipEngine','ENGINE_HEADER="Plugins/Sideslip/Source/DSP/SideslipEngine.h"','PARAMS="params/Sideslip.h"','RATE_DIV=1','TB_GRAIN_SECONDS=1.0f'],P=lanes('PITCH','SIZE',[24,24,36,24,31,24,24,36,24,24,36,29,31,24,12,36],[6]*16,'1111111111111111',SEMI)+STEPG+[('TYPE',1,['FLAT','SINE','GAUSS','SOFT','ROUND','TRIANGLE','TRAPEZE']),('MIX',60),LV,RT]),
}
PIT7=['-12','-5','+5','+7','+12','+19','+24']
MULTI.update({
'Bloom':dict(id=41,cat='MOD',src='Bloom.cpp',ram=26000,fast=1,P=[('VOICES',2,['2','4','6','8','12','16']),('MODE',0,['SMOOTH','GLASS']),('TIME',55),('DEPTH',45),('RATE',45),('FEEDBACK',0),('DRIFT',30),('WIDTH',85),('MIX',50),LV]),
'Shape':dict(id=42,cat='EQ',src='Shape.cpp',ram=42000,fast=1,P=[('TYPE',1,['LOW 12','LOW 24','HIGH 12','HIGH 24','BAND','NOTCH','MORPH','VOWEL','COMB +','COMB -','PHASER']),('CUTOFF',55),('RESO',35),('MORPH',50),('SPREAD',10),('ENV',65,BI),('ATTACK',20),('RELEASE',50),('MIX',100),LV]),
'Taps':dict(id=43,cat='DLY',src='Taps.cpp',ram=236000,fast=1,half=1,host=1,P=[('SYNC',3,['FREE','1/32','1/16T','1/16','1/8T','1/8','1/8D','1/4']),('TIME',50),('TAPS',3,[str(i+1) for i in range(8)]),('SPACING',50,BI),('RAMP',40,BI),('SCATTER',40),('FEEDBACK',45),('CROSS',50),('ANALOG',30),('REVERSE',0,['OFF','ODD TAPS','ALL']),('LOW CUT',25),('HIGH CUT',80),('LOOP FX',0,['NONE','DIFFUSE','WOBBLE','+12','+7','-12','FREQ SHIFT','TEXTURE']),('FX AMT',40),('MIX',50),LV]),
'Cloud':dict(id=44,cat='REV',src='Cloud.cpp',ram=200704,fast=1,half=1,P=[('SIZE',60),('DECAY',50),('TONE',65),('LOWS',45),('HIGHS',55),('BUILD',0),('BALANCE',70),('DIFFUSE',70),('PREDELAY',30),('MOD',30),('MOD RATE',50),('SHIMMER',20),('PITCH A',4,PIT7),('PITCH B',3,PIT7),('A/B',0),('WIDTH',100),('FREEZE',0,ONOFF),('MIX',35),LV]),
'Hold':dict(id=45,cat='SFX',src='Hold.cpp',ram=226000,fast=1,half=1,P=[('FREEZE',0,ONOFF),('FOOT',1,'pedal_hold'),('LENGTH',60),('DENSITY',65),('GRAIN',70),('SPRAY',50),('REVERSE',0),('PITCH',24,SEMI),('SPREAD',60),('DRY',80),('MIX',70),LV]),
})
DATT='Common/Source/DSP/Effects/TBDattorroReverb.h'; MODE8=['HALL','PLATE','ROOM','CHAMBER','CATHEDRAL','SPACE','NONLIN','AMBIENT']; SLOT=['OFF','GRIND','FILTER','ECHO','REVENANT','BLOOM']
RSRC=['OFF','PICK','HIT','RANDOM','LFO','ECHO','TAIL','STEPS']; RDST=['OFF','GRIT','CUTOFF','RESO','TIME','REPEATS','E.TONE','E.MIX','R.MIX','DECAY','SIZE','R.TONE','R.MOD','LFO RATE','E.WIDTH','LEVEL','B.DEPTH','B.RATE','B.MIX']
S31=[f'{round((i-15)*100/15):+d}' for i in range(31)]
def route(i,s,t,a): return [(f'SOURCE {i}',s,RSRC),(f'TARGET {i}',t,RDST),(f'AMOUNT {i}',a,BI)]
MULTI.update({
'Revenant':dict(id=0x54574310,v=3,cat='REV',src='Revenant.cpp',ram=146000,fast=1,P=[('MIX',35),('DECAY',55),('SIZE',50),('PREDELAY',10,250,8),('TONE',75),('MOD',30),('MODE',0,MODE8),LV]),
'Rig':dict(id=0x54574320,v=3,cat='SFX',src='Rig.cpp',ram=239000,fast=1,json=dict(min_dma_frames=16,no_jump_tables=True),P=[(f'SLOT {i+1}',i+1 if i<4 else 5,SLOT) for i in range(5)]+[('GRIT',22),('CUTOFF',42),('RESO',45),('FILTER TYPE',0,['LOW','BAND','HIGH']),('ECHO SYNC',0,['FREE','1/16','1/8T','1/8','1/8D','1/4','1/4D']),('TIME',52),('REPEATS',42),('ECHO TONE',60),('ECHO WIDTH',50),('PING PONG',0,ONOFF),('ECHO MIX',35),
  ('REV MIX',35),('DECAY',55),('SIZE',60),('REV TONE',55),('REV MOD',30),('PREDELAY',10),('MODE',0,MODE8),('BLOOM MIX',40),('BLOOM DEPTH',45),('BLOOM RATE',40),('BLOOM MODE',0,['SMOOTH','GLASS']),
  ('LFO SYNC',0,['FREE','1/16','1/8','1/4','1/2','1 BAR','2 BARS','4 BARS']),('LFO RATE',35),('LFO SHAPE',0,['SINE','TRI','SQUARE','DRIFT']),('PICK SENS',55),('RELEASE',45)]+route(1,1,2,72)+route(2,4,4,52)+route(3,0,0,50)+route(4,0,0,50)+route(5,0,0,50)+route(6,0,0,50)
  +[('STEP RATE',2,['1/32','1/16T','1/16','1/8T','1/8','1/4','1/2','1 BAR']),('STEP COUNT',15,[str(i+1) for i in range(16)]),('STEP GLIDE',2,15,4)]+[(f'STEP {i+1}',d,S31) for i,d in enumerate([30,15,8,22,26,15,4,18,30,12,20,15,26,8,22,0])]+[('INPUT',50),LV,RT]),
})
SPECIAL={'Revenant':[DATT],'Rig':[DATT,'Plugins/Pollen/Source/DSP/PollenBloom.h','Common/Source/DSP/Effects/TBBitcrusher.h','Common/Source/DSP/Utilities/TBTransferCurves.h'],'Bloom':['Plugins/Pollen/Source/DSP/PollenBloom.h'],'Shape':['Plugins/Pollen/Source/DSP/PollenShape.h'],'Taps':['Common/Source/DSP/Effects/TBMultiTapDelay.h','Plugins/Pollen/Source/DSP/PollenEchoFx.h'],'Cloud':['Plugins/Pollen/Source/DSP/PollenCloud.h'],'Hold':['Common/Source/DSP/Effects/TBFreezeBuffer.h']}
def bits_for(n): return max(1,n.bit_length())
def control(c):
    n,d=c[0],c[1]; k=c[2] if len(c)>2 else 100
    if isinstance(k,str): return param(n,0,1,d,1,k)
    if isinstance(k,list): return param(n,0,len(k)-1,d,bits_for(len(k)-1),choices=k)
    return param(n,0,k,d,c[3] if len(c)>3 else bits_for(k))
def layout(ps):
    at=0; r=[]
    for p in ps: r.append((p['name'].replace(' ','_').replace('.','_').replace('/','_'),at,p['bits'])); at+=p['bits']
    return r,at
def header(n,ps):
    r,_=layout(ps); s='// Generated by defs/table.py\n#pragma once\n'+''.join(f'constexpr unsigned o_{k} = {o}, w_{k} = {w};\n' for k,o,w in r)
    if MULTI.get(n,{}).get('wide'): s+=f'constexpr unsigned o_A_1 = {r[16][1]}, o_B_1 = {r[32][1]};\n'
    return s
def multi_module(n):
    m=MULTI[n]; ps=[control(c) for c in m['P']]; r,total=layout(ps)
    s=dict(id='0x%08x'%(m['id'] if m['id']>255 else 0x54574400+m['id']),version=m.get('v',VERSION),name='TB '+n.upper(),category=m['cat'],abi_minor=6,sample_rate=48000,state_bytes=m['ram'],latency_frames=0,parameters=ps)
    if total>128: s['snapshot_bytes']=32 if total<=256 else 64
    if total>128: s['metadata']={'stable':{p['name']:[o,w] for p,(k,o,w) in zip(ps,r)}}
    if m.get('host') or any(p.get('unit') for p in ps): s['host_controls']=True
    if m.get('fast'): s['optimize']='speed'
    s.update(m.get('json',{}))
    d=list(m.get('d',[]))+[f'STATE_BYTES={m["ram"]}']+(['HALF=1'] if m.get('half') else [])
    return s,m['src'],d
for _n in MULTI: MODULES[_n]=multi_module
def write_headers():
    import os
    os.makedirs('src/params',exist_ok=True)
    for n in MULTI: open(f'src/params/{n}.h','w').write(header(n,multi_module(n)[0]['parameters']))
ALL=list(KNOB)+list(MULTI)
ROOTS+=[r for n in MULTI for r in SPECIAL.get(n,[f'Plugins/{n}/Source/DSP/{n}Engine.h'])]+['Common/Source/DSP/Modulators/TBADSR.cpp']
# ---- layouts for the pedal's screen and the browser editor
def lane(a): return [f'{a} {i+1}' for i in range(16)]
def steplay(a,b): return [('Pattern',['RATE','STEPS','ORDER','SWING']),('Sound',['TYPE','MIX','LEVEL'] if a!='CUT' else ['TYPE','GLIDE','MIX','LEVEL']),('Gates',[lane('GATE')]),({'CUT':'Cutoff','TIME':'Time','PITCH':'Pitch'}[a],[lane(a)]),({'RES':'Resonance','FB':'Feedback','SIZE':'Size'}[b],[lane(b)])]
GROUPS={
'Cairo':[('Gate',['SPEED','MIX','LEVEL']),('Envelope',['ATTACK','DECAY','SUSTAIN','RELEASE']),('Filter',['CUTOFF','RESO','FILTER']),('Drive',['DRIVE','SHAPE','LIMIT'])],
'Pudding':[('Grains',['PITCH','SIZE','RATE','MIX']),('Random',['PITCH RAND','RATE RAND','SIZE RAND','WINDOW']),('Echo',['TIME','FEEDBACK','LEVEL'])],
'Maelcum':[('Echo',['SYNC','TIME','FEEDBACK','MIX']),('Tape',['MODE','WOW','AGE','HISS']),('Spring',['SPRING','LEVEL'])],
'Grumblebum':[('Synth',['WAVE','OCTAVE','MIX','LEVEL']),('Tracking',['TRACK','SNAP','SENS']),('Input Filter',['PRE TYPE','PRE CUT','PRE RES']),('Output Filter',['POST TYPE','POST CUT','POST RES']),('Envelope',['ATTACK','DECAY','SUSTAIN','RELEASE'])],
'Yoink':[('Sampler',['RECORD','PITCH','CRUSH','MIX']),('Slice',['START','END','POINT']),('Playback',['LOOP','REVERSE','MONITOR','LEVEL']),('Echo',['DELAY','FEEDBACK'])],
'Throb':[('Rhythm',['RATE','SHAPE','VOLUME','MIX']),('Pattern',['CELLS','SKIP','SWING','PHASE']),('Feel',['SMOOTH','XOVER','LEVEL']),('Filter',['F SHAPE','FILTER','CUTOFF','RESO','F TYPE']),('Pan',['P SHAPE','PAN']),('Trigger',['TRIGGER','SENS'])],
'Breakdown':steplay('CUT','RES'),'Mashup':steplay('TIME','FB'),'Sideslip':steplay('PITCH','SIZE'),
'Bloom':[('Ensemble',['DEPTH','RATE','MIX','VOICES']),('Shape',['MODE','TIME','FEEDBACK','DRIFT','WIDTH','LEVEL'])],
'Shape':[('Filter',['TYPE','CUTOFF','RESO','MORPH']),('Follow',['ENV','ATTACK','RELEASE']),('Output',['SPREAD','MIX','LEVEL'])],
'Taps':[('Taps',['SYNC','TIME','TAPS','MIX']),('Sequence',['SPACING','RAMP','SCATTER','REVERSE']),('Repeats',['FEEDBACK','CROSS','LOW CUT','HIGH CUT','ANALOG']),('In The Loop',['LOOP FX','FX AMT','LEVEL'])],
'Cloud':[('Reverb',['SIZE','DECAY','MIX','FREEZE']),('Shimmer',['SHIMMER','PITCH A','PITCH B','A/B']),('Tone',['TONE','LOWS','HIGHS','WIDTH']),('Space',['BUILD','BALANCE','DIFFUSE','PREDELAY','MOD','MOD RATE','LEVEL'])],
'Hold':[('Freeze',['FREEZE','LENGTH','PITCH','MIX']),('Grains',['DENSITY','GRAIN','SPRAY','REVERSE','SPREAD']),('Output',['DRY','LEVEL'])],
'Revenant':[('Reverb',['MIX','DECAY','SIZE','MODE']),('Character',['TONE','MOD','PREDELAY','LEVEL'])],
'Rig':[('Chain',[[f'SLOT {i+1}' for i in range(5)]]),('Grind and Filter',['GRIT','CUTOFF','RESO','FILTER TYPE']),('Echo',['ECHO MIX','ECHO SYNC','TIME','REPEATS','ECHO TONE','ECHO WIDTH','PING PONG']),('Revenant',['REV MIX','DECAY','SIZE','MODE','REV TONE','REV MOD','PREDELAY']),('Bloom',['BLOOM MIX','BLOOM DEPTH','BLOOM RATE','BLOOM MODE']),('Movement',['LFO SYNC','LFO RATE','LFO SHAPE','PICK SENS','RELEASE']),('Steps',['STEP RATE','STEP COUNT','STEP GLIDE']),('Step Values',[[f'STEP {i+1}' for i in range(16)]]),
  ('Routes',[[f'{w} {i+1}' for w in('SOURCE','TARGET','AMOUNT')] for i in range(6)]),('Levels',['INPUT','LEVEL'])]}
ACCENT=['#F2C14E','#E4572E','#36C9D6','#7BD389','#9B7EDE','#F78FB3']
def widget(p):
    c=p.get('choices')
    if c in(BI,SEMI,S31): return 'bipolar'
    if c: return 'toggle' if len(c)==2 else 'segmented' if len(c)<=4 else 'select'
    return 'knob'
def ui(n):
    if n not in GROUPS: return None
    ps=[p for p in module(n)[0]['parameters'] if p.get('unit')not in('retrig','pedal_hold')]; G=GROUPS[n]; flat=lambda f:[x for y in f for x in(y if isinstance(y,list) else [y])]
    names=[x for _,f in G for x in flat(f)]; assert sorted(names)==sorted(p['name'] for p in ps),(n,set(names)^{p['name'] for p in ps})
    first=0 if isinstance(G[0][1][0],str) else -1
    primary=(list(G[0][1]) if first==0 else [])+[dict(title=t[:15],fields=flat(f)) for i,(t,f) in enumerate(G) if i!=first]
    blocks=[]
    for i,(t,f) in enumerate(G):
        b=dict(title=t,accent=ACCENT[i%6]); tab=isinstance(f[0],list); b['span']=8 if tab or len(f)>4 else 4; b['table' if tab else 'rows']=f if tab else [f]; blocks.append(b)
    at=0   # a lone half-width block fills its line
    for i,b in enumerate(blocks):
        if b['span']==4 and at==0 and (i+1==len(blocks) or blocks[i+1]['span']==8): b['span']=8
        at=(at+b['span'])%8
    native=[p['name'] for p in module(n)[0]['parameters'] if p.get('unit') in('retrig','pedal_hold')]
    return dict(version=4,primary=primary,**(dict(setup=dict(fields=native)) if native else {}),controls={p['name']:dict(widget=widget(p)) for p in ps},editor=dict(columns=8,blocks=blocks))
if __name__=='__main__':
    write_headers()
    for n in ALL:
        s,_,_=module(n); print(f"{s['id']} {s['name']:15} {len(s['parameters']):3} controls {sum(p['bits'] for p in s['parameters']):4} bits")
