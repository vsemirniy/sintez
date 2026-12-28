"""Author SINTEZ Factory 1 from an init voice and the score in factory.txt."""
from pathlib import Path
import json,bisect,sys
here=Path(__file__).resolve().parent
schema=json.loads((here/'ui/schema.js').read_text().split('=',1)[1].strip().rstrip(';'))
keys=schema['keys']
out=Path(sys.argv[1])
out.mkdir(parents=True,exist_ok=True)
def time(ms):
 t=max(0,(ms/1000-1/48000)/44)
 c=schema['curves']['time']
 i=max(0,bisect.bisect_left(c,t)-1)
 return (i+(t-c[i])/(c[i+1]-c[i]))/(len(c)-1)
# Oscillator family, controls A/B, harmonic wave, mix, nominal gain.
colors={
 'saw':(0,.01,.5,0,.03,.69),'square':(0,.92,.51,0,.11,.63),
 'pulse':(0,.95,.27,0,.08,.61),'tri':(0,.23,.49,0,.74,.72),
 'sine':(0,0,.5,0,1,.75),'pwm':(4,.25,.58,0,.07,.61),
 'sync':(3,.38,.26,6,.16,.51),'reed':(0,.73,.36,9,.49,.59),
 'glass':(0,.1,.44,17,.83,.66),'air':(0,.28,.61,33,.73,.64),
 'fm':(2,.22,.5,0,.57,.60),'brass':(0,.33,.32,4,.34,.63),
 'vowel':(6,.52,.36,11,.27,.54),'wool':(0,.38,.55,2,.56,.67),
 'breath':(1,.49,.68,0,0,.25)}
# chorus, delay, feedback, room, decay
spaces={
 'dry':(0,0,0,0,0),'echo':(.06,.21,.33,.09,.4),'grit':(0,0,0,.036,.24),
 'hall':(.11,.061,.27,.26,.68),'vista':(.17,.145,.38,.207,.62),
 'tape':(.093,.083,.23,.065,.37),'phaser':(0,.075,.28,.098,.48),
 'flange':(.043,.047,.21,.055,.34),'dub':(.025,.25,.49,.123,.55),
 'wide':(.223,.09,.27,.144,.51),'chorus':(.26,.021,.22,.069,.45)}
motion={'pulse':(13,1,.075),'fast':(16,0,.053),'swing':(11,1,.069),
 'drift':(2,0,.042),'slow':(4,1,.085),'shimmer':(10,0,.036),'vibrato':(16,0,.018)}
arp=[(0,16,1,7,40),(8,16,0,15,34),(2,13,1,11,65),(1,16,1,5,21),
 (3,13,1,15,49),(4,16,1,11,52),(7,16,1,7,43),(0,15,2,11,71),
 (9,13,0,7,32),(2,16,2,15,52),(5,13,1,5,57),(1,13,0,7,66),
 (0,16,2,15,35),(8,16,0,15,31),(4,15,1,11,74),(7,16,1,15,57)]
def sound(group,j,recipe):
 name,voices,score=recipe.split('|')
 reg,model,cut,depth,a,d,s,r,space,move=score.split()
 model,cut,depth,a,d,s,r=map(int,(model,cut,depth,a,d,s,r))
 bass=group=='BA'; pad=group=='PD'; lead=group=='LD'; fx=group=='FX'
 v=list(schema['defaults'])
 def put(start,*values):v[start:start+len(values)]=values
 def enum(n):return n/999
 put(0,enum(4),enum(7),enum(2),enum(2),1,0,1,.0,.62,.40)
 put(21,0,0,0,0)
 def osc(i,key,g,octave=0,semitone=0,fine=.5,unison=1,width=0,det=.19):
  ty,x,y,wave,mix,gain=colors[key]
  v[21+i]=gain*g
  put(25+19*i,enum(ty),.5+octave/8,.5+semitone/22,fine,x,y,.12+i*.26 if bass or group=='PL' else 0,enum(wave),mix,det,width,enum(unison-1),0,.55,.5)
 width=.12 if bass else (.81 if pad else .56)
 x,y=voices.split()
 unison=1 if x in ('sine','fm','breath') else (4 if pad else 3 if lead or space in ('wide','vista') else 2 if space in ('flange','chorus') else 1)
 osc(0,x,1,unison=unison,width=width,det=.12 if bass else .16+.012*(cut%9))
 osc(1,y, .68 if reg=='sub' else .45 if reg=='same' else .30 if reg=='up' else .21,
     {'up':1,'sub':-1}.get(reg,0),7 if reg=='fifth' else 0,.50 if bass else .464 if reg=='same' else .514,2 if pad and y!='breath' else 1,width*.89)
 if bass and x not in ('sine','tri') and reg!='sub':osc(2,'sine',.42)
 if pad and reg!='up':osc(2,'air',.165,1,fine=.531,unison=2,width=.84)
 if lead and reg=='same':osc(2,'tri',.21,-1)
 if group in ('PL','KB') and x in ('sine','tri','glass','reed'):osc(2,'breath',.071,1)
 put(101,enum(model),0,cut*.01,.14+depth*.005,0,0,.5,0,0,0,1,.62 if not bass else .53)
 put(113,time(a),time(d),s/100,0,s/100,time(r))
 put(129,time(a*.72),time(d*.68),.16 if pad else 0,0,.0,time(r*.82))
 put(139,enum(45),.50+depth*.005,.61)
 put(155,0,.5,.5)
 speed,shape,amt=motion[move]
 put(178,enum(speed),.50,1,0,.50,0,enum(shape),.55,time(125) if move=='vibrato' else 0)
 dest=7 if x in ('pulse','square','pwm') else 9 if move=='shimmer' else 45
 put(187,enum(dest),.5+amt,.5)
 if move=='vibrato':
  put(187,enum(5),.5018,.5,enum(15),.5018,.5)
 if move=='drift':put(190,enum(23),.565,.5)
 if space in ('phaser','flange'):
  put(250,enum(4 if space=='phaser' else 1),.29,.53,.58,.21,.72,.24 if space=='phaser' else .14)
 if space in ('grit','tape'):
  put(241,enum(1),0,.41 if space=='grit' else .21,1,1,.82,.07,.37 if space=='grit' else .14)
 c,dl,fb,room,decay=spaces[space]
 if bass:dl*=.37;fb*=.7;room*=.30;c*=.71
 put(261,.27,.39,.87,.82,.41,c)
 put(269,enum(9 if move in ('swing','pulse') else 7),enum(7 if move in ('swing','pulse') else 9),1,1,.0,fb,.72,.038,.52,dl)
 put(283,.34,.91,decay,.61,room)
 if group=='AR':
  m,division,octaves,wrap,gate=arp[j]
  put(650,1,gate/100,enum(division),.56 if move=='swing' else .50,enum(m),enum(octaves),enum(3),enum(wrap))
  pattern=[.94,.52,.73,.61,.87,.55,.69,.79]
  for k in range(16):
   v[658+k]=pattern[(k*(1+j%3))%8]
   if m==8:
    notes=[0,0,12,7,0,12,0,7,0,0,12,7,0,-12,7,0] if j==1 else [0,-12,0,0,7,0,-12,0,0,12,0,-12,7,0,12,0]
    v[690+k]=.5+notes[k]/48
 if fx:
  put(145,time(a),time(d),.05,0,0,time(r))
  put(155,enum(5),[.04,.61,.81,.95,.73,.55,.45,.11][j],.5,enum(15),[.06,.40,.73,.89,.66,.55,.66,.16][j],.5)
  if j==6:put(244,.57,.36);v[248]=.6
 for i,(target,amount) in enumerate([(45,.645),(12 if unison>1 else 129,.71 if unison>1 else .635),(86,.76),(143,.674)]):
  put(288+i*10,enum(26+i),0,amount,enum(target))
 put(714,.0,.0,.0,.0)
 assert len(v)==725 and all(0<=x<=1 for x in v),name
 return dict(name=group+' '+name,parameters=dict(zip(keys,[round(x,8) for x in v])))
def build():
 patches=[]
 for line in (here/'factory.txt').read_text().splitlines():
  if not line or line.startswith('#'):continue
  if line.startswith('['):group=line[1:-1];j=0;continue
  patches.append(sound(group,j,line));j+=1
 assert len(set(p['name'] for p in patches))==len(patches)==128
 return patches
if __name__=='__main__':
 patches=build()
 trims=json.loads((here/'factory-trims.json').read_text())
 assert len(trims)==len(patches)
 for p in patches:
  changes=trims[p['name']]
  assert all(k in keys and 0<=v<=1 for k,v in changes.items())
  p['parameters'].update(changes)
 data=dict(format='SINTEZ',version=1,bank='SINTEZ Factory',presets=patches)
 (out/'SINTEZ Factory.sintez').write_text(json.dumps(data,indent=2)+'\n')
 print('Built',len(patches),'original voices')
