"""Optional historical SRDP decoder for tests only. No live shader or DLL dependency."""
from collections import deque
from functools import lru_cache
import math
import re
import struct


@lru_cache(maxsize=20000)
def near(z):
    # Saved ShaderRedux log-depth pair, NOT the native D3D9 depth encoding.
    if not 0 < z < .999999:
        return False
    distance=max(.05,min(10000,2**(z*math.log2(10001))-1))
    span=.065+.055*max(0,min(1,(distance-.05)/5))
    projected=max(0,min(1,(10000-500/span)/9999.95))
    return 0 < projected/(1000-projected*999) <= .001


def component(w,h,wall,x,y):
    selected=bytearray(w*h)
    start=y*w+x
    if wall[start]:
        return selected
    selected[start]=1
    queue=deque([start])
    while queue:
        i=queue.popleft()
        if i<w or i>=len(wall)-w or i%w in (0,w-1):
            return bytearray(w*h)
        for n in (i-1,i+1,i-w,i+w):
            if not (wall[n] or selected[n]):
                selected[n]=1
                queue.append(n)
    return selected


def decode(path):
    raw=path.read_bytes()
    magic,schema,w,h,epoch,tag,kind,size=struct.unpack_from('<8I',raw)
    if (magic,schema,w,h)!=(0x50445253,1,1600,900) or kind not in (3,8) or size!=16*w*h or len(raw)!=size+32:
        raise ValueError(path)
    x,y,st,sk,e,version,et,ek=struct.unpack_from('<8f',raw,32)
    if not (0<=x<w and 0<=y<h and st==et==tag and sk==ek==kind and e==epoch and version==1):
        raise ValueError(path)
    wall=bytearray(w*h)
    for i,(depth,alpha,t,k) in enumerate(struct.iter_unpack('<4f',memoryview(raw)[80:]),3):
        if t!=tag or k!=kind or not (0<=depth<=1 and 0<=alpha<=1):
            raise ValueError((path,i))
        wall[i]=near(depth)
    return wall,int(x),int(y)


def prepare(root,dest):
    runs=['optic-sr-depth-transition-v2','optic-sr-multi-arc-evidence-v1',
          'optic-general-ports-v1/transition-observer']
    paths=[p for name in runs for p in (root/name/'runs').glob('*/capture/*.srdp')]
    paths.extend((root/runs[1]/'matched-controls').glob('*.srdp'))
    if len(paths)!=12:
        raise ValueError('Expected ten captures and two controls from 2026-12-20')
    with (dest/'replay.bin').open('wb') as output:
        for path in sorted(paths):
            wall,x,y=decode(path)
            spans=[]
            for j in range(900):
                for m in re.finditer(b'\x01+',wall[j*1600:(j+1)*1600]):
                    spans.append((m.start(),j,m.end(),j+1))
            output.write(struct.pack('<III',len(spans),x,y))
            for rect in spans:
                output.write(struct.pack('<4i',*rect))
            for sx,sy in [(x,y),(800,450)]:
                selected=component(1600,900,wall,sx,sy)
                output.write(selected)
                print(path.name,sx,sy,selected.count(1),flush=True)
