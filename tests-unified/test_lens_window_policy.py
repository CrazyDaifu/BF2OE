"""P0 optical-surface corpus. Uses the upload classifier on an isolated x86 DLL."""
from pathlib import Path
import math
import os
import struct
import sys
import tempfile
import subprocess

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tests-495'))
from test_default_side_crosshair import vc_environment


def corpus():
    # Each fan is a single piece. A notch in one sector may not switch
    # the result off as it travels past a particular sample direction.
    for n in (6,8,12,24,48):
        for aspect in (1.,1.8,2.65):
            for bend in (0.,.006,.04):
                for phase in (0.,.17,.39):
                    rim=[(aspect*math.cos(2*math.pi*j/n+phase),math.sin(2*math.pi*j/n+phase),0.) for j in range(n)]
                    yield f'fan-{n}-{aspect}-{bend}-{phase}',True,[(0.,0.,bend)]+rim,[(0,i+1,(i+1)%n+1) for i in range(n)]
    for j in range(24):
        rim=[(math.cos(i*math.pi/12)*(.72 if i==j else 1),math.sin(i*math.pi/12)*(.72 if i==j else 1),0.) for i in range(24)]
        yield f'notch-{j}',True,[(0,0,0)]+rim,[(0,i+1,(i+1)%24+1) for i in range(24)]
    for cut in (.12,.28,.43):
        rim=[(x,y,0) for x,y in ((1,1-cut),(1-cut,1),(-1+cut,1),(-1,1-cut),(-1,-1+cut),(-1+cut,-1),(1-cut,-1),(1,-1+cut))]
        yield f'bevel-{cut}',True,rim,[(0,i,i+1) for i in range(1,7)]
    for n in (1,2,4,8):
        grid=[(2*x/n-1,2*y/n-1,0) for y in range(n+1) for x in range(n+1)]
        tris=[]
        for y in range(n):
            for x in range(n):
                k=x+y*(n+1)
                tris.extend([(k,k+1,k+n+1),(k+1,k+n+2,k+n+1)])
        for tilt in (0,.003,.04):
            yield f'decal-{n}-{tilt}',False,[(x,y,x*tilt) for x,y,z in grid],tris
        for angle in (.07,.21,.38,.62):
            c,s=math.cos(angle),math.sin(angle)
            rotated=[(c*x-s*y,s*x+c*y,0) for x,y,z in grid]
            yield f'rotated-decal-{n}-{angle}',False,rotated,tris
            yield f'double-decal-{n}-{angle}',False,rotated,tris+[t[::-1] for t in tris]
    for n in (8,16,32):
        for hole in (.12,.35,.68,.88):
            ring=[(r*math.cos(i*2*math.pi/n),r*math.sin(i*2*math.pi/n),0.) for r in (1,hole) for i in range(n)]
            strip=[]
            for i in range(n):
                j=(i+1)%n
                strip.extend([(i,j,n+i),(n+i,n+j,j)])
            yield f'ring-{n}-{hole}',False,ring,strip
        for stretch in (5,8,20):
            points=[(0,0,0)]+[(stretch*math.cos(i*2*math.pi/n),math.sin(i*2*math.pi/n),0) for i in range(n)]
            yield f'strip-{n}-{stretch}',False,points,[(0,i+1,(i+1)%n+1) for i in range(n)]
    for gap in (.025,.15,.36):
        # Four separated quadrants, or an unfilled cross. Neither is a sheet.
        for kind in ('split','cross'):
            rects=[(-1,-1,-gap,-gap),(gap,gap,1,1),(-1,gap,-gap,1),(gap,-1,1,-gap)] if kind=='split' else [(-1,-gap,1,gap),(-gap,-1,gap,1)]
            points=[];tris=[]
            for x,y,X,Y in rects:
                i=len(points);points.extend([(x,y,0),(X,y,0),(x,Y,0),(X,Y,0)])
                tris.extend([(i,i+1,i+2),(i+1,i+2,i+3)])
            yield f'{kind}-{gap}',False,points,tris
    yield 'degenerate',False,[(0,0,0)]*4,[(0,1,2),(1,2,3)]


def run():
    cases=list(corpus())
    env,cl=vc_environment()
    temp=ROOT.parents[3]/'temp' if ROOT.parent.name=='BF2OE-5.2.0' else ROOT/'temp'
    temp.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=temp,prefix='optic-policy-') as td:
        d=Path(td);env.update(TMP=td,TEMP=td)
        with (d/'corpus.bin').open('wb') as out:
            for _,_,pts,faces in cases:
                out.write(struct.pack('<2I',len(pts),len(faces)))
                for x,y,z in pts:out.write(struct.pack('<3f36x',.015*x,.1+.015*y,.015*z))
                for tri in faces:out.write(struct.pack('<3H',*tri))
        subprocess.run([cl,'/nologo','/LD','/MT','/O2','/EHsc','/std:c++17','/utf-8',
                        '/I'+str(ROOT/'lens-mvp/source'),Path(__file__).with_name('lens_window_policy.cpp').resolve(),
                        '/Fe:policy.dll','/link','/EXPORT:Run=_Run@16'],cwd=d,env=env,check=True)
        subprocess.run([Path(os.environ['WINDIR'])/'SysWOW64/rundll32.exe',str(d/'policy.dll')+',Run'],
                       cwd=d,env=env,check=True,timeout=30)
        results=(d/'results.txt').read_text().splitlines()
        assert len(results)==len(cases)
        misses=[];false=[]
        for (name,positive,*_),line in zip(cases,results):
            if positive and line=='0':misses.append(name)
            if not positive and line=='1':false.append(name)
        print('positive',sum(c[1] for c in cases),'negative',sum(not c[1] for c in cases),
              'misses',len(misses),misses[:10],'false',len(false),false[:10])
        assert not misses and not false


if __name__=='__main__':run()
