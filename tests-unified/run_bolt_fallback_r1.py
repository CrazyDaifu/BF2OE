#!/usr/bin/env python3
"""Production fallback + production SIDE/display helpers; explicit engine adapters only."""
from pathlib import Path
import re,subprocess,tempfile,json
R=Path(__file__).resolve().parents[1]; T=R/'tests-unified'
# Reuse only the established freestanding compiler/emulator shims, not its tests.
prefix=(T/'run_side_exit_u14_linux.py').read_text().split('with tempfile.TemporaryDirectory(prefix=')[0]
exec(prefix,globals())
def fn(s,name):
 at=s.index('static bool '+name+'(') if 'static bool '+name+'(' in s else s.index('static void* '+name+'(')
 b=s.index('{',at);i=b+1;depth=1
 while depth:depth+=(s[i]=='{')-(s[i]=='}');i+=1
 return s[at:i]
s=(T/'side_exit_u14.cpp').read_text();s=s[:s.index('int main(){')]
s=s.replace('u32 defaultSideDirectionLimitEnabled,defaultSideDirectionLimitMilliDegrees;', 'u32 defaultSideDirectionLimitEnabled,defaultSideDirectionLimitMilliDegrees,adsReloadEnabled,aimMode;')
s=s.replace('template<class T>T engine(u32 va){','static bool fixtureMessage(void*,void*);\ntemplate<class T>T engine(u32 va){if(va==0x7ff240)return (T)&fixtureMessage;')
s=s.replace('static bool mechanicalPresentation=false;static bool DefaultSideMechanicalPresentation(void*){return mechanicalPresentation;}','static bool mechanicalPresentation=false;static bool BoltFallbackMechanical(void*);static bool DefaultSideMechanicalPresentation(void* c){return mechanicalPresentation||BoltFallbackMechanical(c);}')
extra=r'''
static u8 ammoData[128],animTemp[128],controlVtable[512],shiftNode[96],shiftBundle[96],shiftHead[24],shiftRecord[24],shiftAsset[128];
static void* adsReloadDisabledWeapon;
static void BoltAimRemember(void*,void*,u32){}
static void BoltAimCommit(void*,u32){}
static bool AdsReloadEnabledFor(void* weapon){return RuntimeConfig.adsReloadEnabled&&weapon&&weapon!=adsReloadDisabledWeapon;}
static void* hipFour[4];static void* shiftBundles[1];static u32 have_input=1,aim_held=1,nativeShifts=0,nativeFire=0;static bool nativeRestart=true;
typedef bool (*BoolMethod)(void*);static bool sprint(void*){return false;}
static void* reload_ammo(void*){return ammoData;}static bool bolt_template(void*){return true;}
'''
core=(R/'work/native/action_core/NativeRootReloadPolicy.h').read_text()
s += extra+fn(core,'RootSingleAnimation')+'\n#include "../work/native/action_core/PlaybackInstanceList.h"\n'+fn(core,'RootPlayedMember')+'\n#include "../work/native/action_core/BoltFallbackPresentation.h"\n'
s+=r'''
static bool fixtureMessage(void* trigger,void*){
 if(trigger!=shiftNode){++nativeFire;return false;}
 ++nativeShifts;if(nativeRestart){list(1);slot<void*>(instances[0],8)=shiftBundle;slot<void*>(instances[0],12)=shiftNode;slot<float>(instances[0],0x10)=0;slot<float>(instances[0],0x28)=1;slot<float>(instances[0],0x24)=slot<float>(instances[0],0x20)=1;slot<u8>(instances[0],0x34)=1;}return true;
}
static bool resource(void* asset,u32 bone,u32 frame,PoseMatrix* out){
 *out=PoseIdentity();if(bone>=60)return false;
 float t=asset==idleAnimation?1:asset==animation?(float)frame/7:0;
 if(bone==1)out->a[12]=.1f*t;if(bone==2)out->a[13]=.2f*t;return true;
}
static void displayed(){
 DisplayPoseBegin(skel);u32 raw=BoltFallbackRawHash(skel,actor,0x1234);
 BoltFallbackRemember(skel,actor,0x1234,raw);u32 serial=display_scope.serial;DisplayPoseEnd(skel);BoltFallbackCommit(skel,serial);
}
int main(){
 RuntimeConfig.adsReloadEnabled=1;RuntimeConfig.aimMode=2;fixtureReadAsset=resource;
 slot<void*>(actor,0x154)=controlVtable;slot<void*>(controlVtable,0xf8)=(void*)sprint;
 slot<void*>(ac,0x10)=animTemp;slot<u8>(animTemp,0x10)=1;slot<u32>(animTemp,0x18)=100;slot<u8>(ac,0x14)=1;
'''
orig=(T/'side_exit_u14.cpp').read_text();setup=orig[orig.index(' slot<void*>(actor,0x288)='):orig.index(' DefaultSideContract cap;ck(')]
s+=setup
s+=r'''
 bundle(shiftBundle,shiftHead,shiftRecord,shiftAsset);shiftBundles[0]=shiftBundle;node(shiftNode,0x941408,shiftBundles,0,0);slot<u32>(shiftNode,0x30)=32;
 hipFour[0]=hipStill;hipFour[1]=hipFire;hipFour[2]=hipMove;hipFour[3]=shiftNode;node(normalNode,0x941c60,0,hipFour,4);
 for(u32 i=0;i<3;i++){void* a=i==0?hipAsset:i==1?idleAnimation:shiftAsset;slot<int>(a,0x24)=-1;slot<u32>(a,0x28)=60;slot<void*>(a,0x2c)=maps;slot<void*>(a,0x30)=maps;slot<u32>(a,0x34)=59;}
 ck(BoltFallbackPrepare(weapon),"complete no-zoom32 graph admitted");
 ck(!BoltFallbackKeepZoom(weapon),"unpresented cache is not a displayed anchor");
 frame(0,0);slot<float>(pose,72+12*4)=.1f;slot<float>(pose,2*72+13*4)=.2f;displayed();
 ck(BoltFallbackFresh(),"snapshot commits only after restored scope");ck(BoltFallbackKeepZoom(weapon),"fresh main ADS admission");
 slot<u32>(ctx,8)=4|32|1;slot<u32>(ctx,0x10)=32;slot<u8>(ac,0x14)=0;slot<u32>(ac,0x18)=0;
 BoltFallbackContextBegin(ctx);BoltFallbackMessage(adsFire,ctx);bool fire=fixtureMessage(adsFire,ctx);BoltFallbackMessage(adsFire,ctx);BoltFallbackContextEnd(ctx);
 ck(nativeShifts==1&&nativeFire==1&&!fire,"real delayed32 routes once and preserves incoming fire result");
 ck(BoltFallbackContributes(ctx),"exact native member accepted after zero busy");
 frame(.02f,0);slot<float>(pose,33*72+12*4)=.03f;u8 raw[sizeof(pose)];std::memcpy(raw,pose,sizeof(pose));
 // The existing output scratch is private to the locked outer display owner.
 DisplayPoseBegin(skel);u32 scratchHash=RootBytesHash((u8*)bolt_fallback_output,sizeof(bolt_fallback_output));
 fixtureThread=2;DisplayPoseBegin(skel);ck(!BoltFallbackApply(skel,actor,0x1234),"foreign thread cannot evaluate bolt scratch");DisplayPoseEnd(skel);
 ck(RootBytesHash((u8*)bolt_fallback_output,sizeof(bolt_fallback_output))==scratchHash,"foreign thread leaves unpublished scratch unchanged");
 fixtureThread=1;DisplayPoseBegin(skel);ck(!BoltFallbackApply(skel,actor,0x1234),"nested hierarchy cannot evaluate bolt scratch");DisplayPoseEnd(skel);
 ck(RootBytesHash((u8*)bolt_fallback_output,sizeof(bolt_fallback_output))==scratchHash,"nested hierarchy leaves unpublished scratch unchanged");DisplayPoseEnd(skel);
 DisplayPoseBegin(skel);ck(BoltFallbackApply(skel,actor,0x1234),"ADS fallback publishes");ck(near(slot<float>(pose,2*72+13*4),.2f),"zero-time whole-pose entry is previous shown pose");DisplayPoseEnd(skel);ck(!std::memcmp(raw,pose,sizeof(pose)),"all display borrowed matrices restored bit exactly");
 now+=180;slot<float>(instances[0],0x10)=.18f;DisplayPoseBegin(skel);ck(BoltFallbackApply(skel,actor,0x1234),"middle native action applies");
 ck(near(slot<float>(pose,33*72+12*4),.03f)&&near(slot<float>(pose,54*72+13*4),.02f),"middle hand and gun locals remain original dynamic samples");
 ck(near(slot<float>(pose,72+12*4),.1f),"HIP motion is transported to ADS gun basis");DisplayPoseEnd(skel);
 slot<u32>(z,12)=0;DisplayPoseBegin(skel);ck(BoltFallbackApply(skel,actor,0x1234)&&near(slot<float>(pose,72+12*4),.1f),"manual exit does not snap first presentation frame");DisplayPoseEnd(skel);now+=180;
 DisplayPoseBegin(skel);ck(BoltFallbackApply(skel,actor,0x1234)&&near(slot<float>(pose,72+12*4),0),"manual exit reaches live HIP without changing zoom level");DisplayPoseEnd(skel);ck(slot<u32>(z,12)==0,"manual zoom remains exited");
 slot<u32>(z,12)=1;now+=1;displayed();
 ck(DefaultSideInput(ring,packet,actor,weapon,false,false),"generic SIDE binds same resource");default_side.owns=1;default_side.motion.side=true;default_side.motion.phase=.5f;default_side.motion.target=.5f;default_side.motion.lowering=1;default_side.motion.offset=1;default_side.motion.stamp=now;
 DefaultSidePassBegin(ctx);ck(default_side_pass.mechanical&&near(DefaultSideMappedWeight(),1),"same SIDE pass latches mechanical HIP sampling");DefaultSidePassEnd();
 DisplayPoseBegin(skel);ck(BoltFallbackApply(skel,actor,0x1234),"SIDE consumes same native shift member");DisplayPoseEnd(skel);
 ck(nativeShifts==1,"SIDE display does not replay native shift or sound");
 slot<void*>(instances[0],12)=adsFire;ck(!BoltFallbackContributes(ctx),"wrong actual trigger rejects bundle-only receipt");slot<void*>(instances[0],12)=shiftNode;
 live=false;ck(!BoltFallbackContributes(ctx)&&!BoltFallbackKeepZoom(weapon),"owner identity loss cancels old visual ticket");live=true;alive=false;ck(!BoltFallbackContributes(ctx),"death cancels");alive=true;
 RuntimeConfig.adsReloadEnabled=0;ck(!BoltFallbackContributes(ctx)&&!BoltFallbackKeepZoom(weapon),"feature off remains native");RuntimeConfig.adsReloadEnabled=1;
 adsReloadDisabledWeapon=weapon;ck(!BoltFallbackPrepare(weapon)&&!BoltFallbackKeepZoom(weapon),"weapon override keeps native bolt cycling");adsReloadDisabledWeapon=0;
 node(zoomNode,0x941c60,0,hipFour,4);DefaultSideContract cap={};cap.root=root;void *t=0,*b=0,*cb=0;ck(!BoltFallbackGraph(cap,t,b,cb),"existing zoom32 never takes fallback");
 std::printf("BOLT_FALLBACK_R1_CHECKS=%u\n",checks);return 0;
}
'''
# Keep the generated test auditable; it contains no uploaded executable code.
artifact=R/'bolt-fallback-validation';artifact.mkdir(exist_ok=True)
(artifact/'fixture_generated.cpp').write_text(s)
with tempfile.TemporaryDirectory(prefix='bolt-r1-') as td:
 p=Path(td)/'fixture.cpp';local=T/'bolt_fallback_generated.tmp.cpp';local.write_text(s)
 try: p.write_text(adapt(expand(local)))
 finally: local.unlink()
 exe=p.with_suffix('');subprocess.run(['g++','-m32','-std=c++11','-O1','-ffreestanding','-fno-exceptions','-fno-rtti','-fno-stack-protector','-fno-pie','-no-pie','-nostdlib','-Wl,-e,_start',str(p),'-o',str(exe)],check=True)
 run_fixture(exe)
(artifact/'production_fixture.json').write_text(json.dumps({'status':'PASS','scope':'Actual fallback/graph/SIDE/display headers; native calls, owner cells and resource reads are explicit authored adapters. Not game validation.'},indent=2)+'\n')
