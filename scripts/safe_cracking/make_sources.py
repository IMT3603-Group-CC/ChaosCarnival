"""Deterministic, original low-poly mesh and short synthesized mechanical cues."""
import itertools
import math
import pathlib
import random
import struct
import wave

OUT = pathlib.Path(__file__).resolve().parents[2] / 'Saved' / 'SafeCracking' / 'Sources'
OUT.mkdir(parents=True, exist_ok=True)
vertices = sorted(set(itertools.chain.from_iterable(
    itertools.permutations((50*x, 42*y, 42*z)) for x,y,z in itertools.product((-1,1), repeat=3))))
planes = []
for axis in range(3):
    for sign in (-1,1):
        n = [0,0,0]; n[axis] = sign; planes.append((n,50))
for axes in itertools.combinations(range(3),2):
    for signs in itertools.product((-1,1),repeat=2):
        n=[0,0,0]
        for a,s in zip(axes,signs): n[a]=s
        planes.append((n,92))
for signs in itertools.product((-1,1),repeat=3): planes.append((signs,134))
def cross(a,b): return (a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0])
def dot(a,b): return sum(x*y for x,y in zip(a,b))
lines=['o SafeBevel']+['v %s %s %s'%v for v in vertices]+['vt 0 0','vt 1 0','vt 1 1','vt 0 1']
for normal,d in planes:
    ids=[i for i,v in enumerate(vertices) if dot(normal,v)==d]
    if len(ids)<3: continue
    center=[sum(vertices[i][a] for i in ids)/len(ids) for a in range(3)]
    u=tuple(vertices[ids[0]][a]-center[a] for a in range(3)); v=cross(normal,u)
    ids.sort(key=lambda i:math.atan2(dot([vertices[i][a]-center[a] for a in range(3)],v),dot([vertices[i][a]-center[a] for a in range(3)],u)))
    lines.append('f '+' '.join(str(i+1)+'/'+str(j%4+1) for j,i in enumerate(ids)))
(OUT/'SM_SafeBevel.obj').write_text('\n'.join(lines)+'\n')
rng=random.Random(42)
for name,duration,freq in [('Tick',.045,1350),('Lock',.18,740),('Error',.23,190),('Unlock',1.25,420)]:
    samples=[]
    for i in range(int(44100*duration)):
        t=i/44100
        env=math.exp(-t/(duration*.22))*min(1,t*2500)
        tone=math.sin(2*math.pi*freq*t)+.35*math.sin(2*math.pi*freq*1.51*t)
        noise=rng.uniform(-1,1)*(.65 if name in ('Tick','Unlock') else .12)
        if name=='Unlock':
            tone+=math.sin(2*math.pi*630*t)*max(0,1-abs(t-.22)*8)+math.sin(2*math.pi*840*t)*max(0,1-abs(t-.45)*6)
            env=max(env,.3*math.exp(-max(0,t-.2)*3))
        samples.append(struct.pack('<h',int(max(-1,min(1,(tone+noise)*env*.35))*32767)))
    with wave.open(str(OUT/f'S_Safe{name}.wav'),'wb') as f:
        f.setnchannels(1); f.setsampwidth(2); f.setframerate(44100); f.writeframes(b''.join(samples))
print(OUT)
