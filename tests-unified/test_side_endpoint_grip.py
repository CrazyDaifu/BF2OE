#!/usr/bin/env python3
"""Exercise the production SIDE pose publication with synthetic native locals on MSVC x86."""

import os
from pathlib import Path
import re
import runpy
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[1]
CORE = ROOT / 'work/native/action_core'


FIXTURE = r'''
#include <cmath>
#include <cstdio>
#include <cstring>
using u8 = unsigned char;
using u32 = unsigned int;
#include "UniversalRigidPose.h"

template<class T> T field(void* p, u32 offset){ T out; std::memcpy(&out, static_cast<u8*>(p)+offset, sizeof(T)); return out; }
static u8 actorBytes[0x300], skeletonBytes[32], nativePose[70*72];
static int definition;
constexpr u32 HierarchyCaller=0x1ab2;
static void* RootHierarchyReturnAddress=reinterpret_cast<void*>(HierarchyCaller);
static struct { void* skeleton; u32 serial; } display_scope={skeletonBytes, 1};
static struct { bool modelHandoff, mappedBase; } default_side_pass;
static struct { unsigned blocked, retargeted; } DefaultSideDebug;
static struct { struct { void* context; bool endpointReference; } contract; void* actor; bool presentationOnly; } default_side={{&definition,false},actorBytes,false};
static struct { bool hipBone[70], aimBone[70]; PoseMatrix aimPose[70]; } default_side_basis;
static struct { bool full; u32 fullSerial; PoseMatrix shown[69]; float blend; } default_side_tail;
static PoseMatrix hips[70], mains[70], default_side_pose_output[69], published[69];
static float phase, mapped, lowering;
static u32 publications;
static bool publishAllowed=true;

static bool DisplayPoseCanEvaluate(){ return true; }
static bool DefaultSideMechanicalPresentation(void*){ return false; }
static bool DefaultSidePresentationAdvance(){ return true; }
static bool DefaultSidePoseActive(){ return true; }
static bool RootSkeletonProfile(void* skeleton){ return skeleton==skeletonBytes; }
static bool GestureOwnsPresentation(){ return false; }
static bool DefaultSideGraphCurrent(){ return true; }
static bool DefaultSideVisualZoomReady(){ return true; }
static bool DefaultSidePassReady(void*,u8*){ return true; }
static bool DefaultSideBasis(){ return true; }
static bool DefaultSideLive(){ return true; }
static bool DefaultSideTailOwns(void*,u8*){ return default_side_tail.full; }
static float DefaultSideMappedWeight(){ return mapped; }
static float DefaultSidePresentationPhase(){ return phase; }
static float DefaultSidePresentationLowering(){ return lowering; }
static bool DefaultSideAssetBone(u32 i,float p,PoseMatrix& out){ if(p!=1) return false; out=mains[i]; return true; }
static PoseMatrix DefaultSideHipBone(u32 i){ return hips[i]; }
static u32 RootBytesHash(const u8* bytes,u32 count){ u32 hash=2166136261u; while(count--) hash=(hash^*bytes++)*16777619u; return hash; }
static bool DisplaySidePublish(void* skeleton,u8* pose,void* defs,u32 hash,const PoseMatrix* out){
 if(!publishAllowed||skeleton!=skeletonBytes||pose!=nativePose||defs!=&definition||hash!=RootBytesHash(nativePose,sizeof(nativePose)))return false;
 std::memcpy(published,out,sizeof(published)); ++publications; return true;
}

@@PRODUCTION@@

static PoseMatrix sample(u32 bone,float k){
 const float half=.03f*static_cast<float>(1+bone%5)*k;
 PoseQuat q={0,0,0,std::cos(half)};
 const float sine=std::sin(half);
 if(bone%3==0) q.x=sine;
 else if(bone%3==1) q.y=sine;
 else q.z=sine;
 PoseMatrix m=PoseFromQuat(q);
 m.a[12]=.005f*(1+bone%7)*k;
 m.a[13]=-.013f*(1+bone%4)*k;
 m.a[14]=.018f*(1+bone%6)*k;
 return m;
}

static float maxDelta(const PoseMatrix& a,const PoseMatrix& b){
 float max=0;
 for(u32 i=0;i<16;++i){ const float d=std::fabs(a.a[i]-b.a[i]); if(d>max)max=d; }
 return max;
}

static PoseMatrix gunInCamera(const PoseMatrix* out){ return PoseMul(PoseMul(out[53],out[0]),PoseInv(field<PoseMatrix>(nativePose,0))); }

struct Case { float phase, mapped, lowering, tail; bool preview; };

extern "C" __declspec(dllexport) int __cdecl verify_side_endpoint_grip(){
 void* ptr=skeletonBytes;
 std::memcpy(actorBytes+0x288,&ptr,sizeof(ptr));
 ptr=nativePose; std::memcpy(skeletonBytes+4,&ptr,sizeof(ptr));
 ptr=&definition; std::memcpy(skeletonBytes+8,&ptr,sizeof(ptr));
 const Case cases[]={
  {.25f,1.f,.5f,-1,false}, {.25f,.42f,.5f,-1,false}, {.50f,1.f,1.f,-1,false},
  {.75f,1.f,.5f,-1,false}, {.75f,.53f,.5f,-1,false}, {.67f,.36f,.5f,-1,false},
  {.32f,1.f,.31f,-1,true}, {.50f,1.f,1.f,0,false}, {.50f,1.f,1.f,.33f,false},
  {.50f,1.f,1.f,.98f,false}, {.66f,.71f,.7f,.55f,false},
 };
 u32 checks=0;
 for(const Case& c:cases){
  ++display_scope.serial;
  phase=c.phase; mapped=c.mapped; lowering=c.lowering;
  default_side.presentationOnly=c.preview;
  default_side_tail.full=c.tail>=0;
  default_side_tail.blend=c.tail;
  for(u32 i=0;i<70;++i){
   const PoseMatrix raw=sample(i,1.3f+.02f*display_scope.serial);
   std::memcpy(nativePose+i*72,&raw,sizeof(raw));
   hips[i]=sample(i,-.4f);
   mains[i]=sample(i,2.4f);
   default_side_basis.hipBone[i]=default_side_basis.aimBone[i]=true;
   default_side_basis.aimPose[i]=RootArmInterpolate(hips[i],mains[i],phase);
   if(i)default_side_tail.shown[i-1]=sample(i,-1.2f);
  }

  // Use an equivalent sampled transition for the old per-bone trajectory.
  default_side.contract.endpointReference=false;
  if(!DefaultSideRetarget(skeletonBytes,actorBytes,HierarchyCaller))return 10;
  const PoseMatrix expected=gunInCamera(published);
  const PoseMatrix rawRoot=field<PoseMatrix>(nativePose,72);
  const PoseMatrix rawGun=field<PoseMatrix>(nativePose,54*72);
  if(maxDelta(expected,PoseMul(PoseMul(rawGun,rawRoot),PoseInv(field<PoseMatrix>(nativePose,0))))<.01f)return 11;
  if(!std::memcmp(&published[32],nativePose+33*72,sizeof(PoseMatrix)))return 12;
  checks+=3;

  default_side.contract.endpointReference=true;
  default_side_tail.fullSerial=0;
  if(!DefaultSideRetarget(skeletonBytes,actorBytes,HierarchyCaller))return 20;
  if(!PoseRigid(published[0])||maxDelta(expected,gunInCamera(published))>0.00002f)return 21;
  ++checks;
  for(u32 bone=2;bone<70;++bone){
   if(std::memcmp(&published[bone-1],nativePose+bone*72,sizeof(PoseMatrix))){
    std::printf("SIDE changed native child bone %u at phase %.3f\n",bone,phase);
    return 22;
   }
   ++checks;
  }
  if(default_side_tail.fullSerial!=(c.tail>=0?display_scope.serial:0))return 23;
  ++checks;
 }

 // An unavailable paired model sample and a rejected transaction cannot publish.
 const u32 previous=publications;
 default_side_tail.fullSerial=0;
 default_side_pass.modelHandoff=true;
 if(DefaultSideRetarget(skeletonBytes,actorBytes,HierarchyCaller)||publications!=previous)return 30;
 default_side_pass.mappedBase=true;
 publishAllowed=false;
 if(DefaultSideRetarget(skeletonBytes,actorBytes,HierarchyCaller)||publications!=previous||default_side_tail.fullSerial)return 31;
 publishAllowed=true;
 if(!DefaultSideRetarget(skeletonBytes,actorBytes,HierarchyCaller)||publications!=previous+1||default_side_tail.fullSerial!=display_scope.serial)return 32;
 std::printf("SIDE_ENDPOINT_GRIP_CHECKS=%u\n",checks+3);
 return 0;
}
'''


def function(source, name):
    match = re.search(rf'^static \w+ {name}\([^\n]+\)\{{(?:[^\n]*\}}$|.*?^\}})', source, re.M | re.S)
    if not match:
        raise ValueError(f'Could not locate production function {name}')
    return match[0]


def run(presentation):
    reload_policy = (CORE / 'NativeRootReloadPolicy.h').read_text(encoding='utf-8')
    production = '\n'.join((function(reload_policy, 'RootArmInterpolate'),
                           function(presentation, 'DefaultSideChangeBasis'),
                           function(presentation, 'DefaultSideRetarget')))
    sys.path.insert(0, str(ROOT / 'build-tools'))
    compiler = runpy.run_path(str(ROOT / 'build-tools/build.py'))['find_tools']()['cl.exe']
    ps32 = Path(os.environ['WINDIR']) / 'SysWOW64/WindowsPowerShell/v1.0/powershell.exe'
    temp = ROOT / 'temp'
    temp.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='side-endpoint-grip-', dir=temp) as directory:
        folder = Path(directory)
        source = folder / 'fixture.cpp'
        dll = folder / 'fixture.dll'
        source.write_text(FIXTURE.replace('@@PRODUCTION@@', production), encoding='utf-8')
        subprocess.run([compiler, '/nologo', '/LD', '/MT', '/O2', '/std:c++14',
                        '/I' + str(CORE), str(source), '/link', '/OUT:' + str(dll)],
                       cwd=folder, check=True)
        script = folder / 'run.ps1'
        script.write_text(f'''$ErrorActionPreference = 'Stop'
Add-Type @'
using System.Runtime.InteropServices;
public static class EndpointGrip {{
    [DllImport(@"{dll.as_posix()}", CallingConvention=CallingConvention.Cdecl, ExactSpelling=true)]
    public static extern int verify_side_endpoint_grip();
}}
'@
exit [EndpointGrip]::verify_side_endpoint_grip()
''', encoding='utf-8-sig')
        env = dict(os.environ, TMP=directory, TEMP=directory)
        subprocess.run([str(ps32), '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', str(script)],
                       cwd=folder, env=env, check=True)


if __name__ == '__main__':
    run((CORE / 'DefaultSidePresentation.h').read_text(encoding='utf-8'))
