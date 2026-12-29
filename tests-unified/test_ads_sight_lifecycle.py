"""Exercise the paired ADS sight policy on x86 without a game, renderer or asset files."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
LENS = ROOT / 'lens-mvp/source'
CORE = ROOT / 'work/native/action_core'

FIXTURE = r'''
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include "ads_sight_protocol.hpp"
#include "sight_probe_core.hpp"
using u32=unsigned;
using u8=unsigned char;
namespace diag=bf2oe_ads_sight;
template<class T>T& field(void* p,u32 offset){return *(T*)((u8*)p+offset);}
static u32 tick=1000;
static u32 clock_ms(){return tick;}
namespace bf2oe_sight_pose {
 struct Projection {unsigned id;float slopeX,slopeY,nearZ;};
 struct Matrix {float a[4][3];};
}
namespace bf2oe_sight {
 constexpr int Pending=-2,NoPacket=-3;
 static unsigned rev=1,submissions=0,collects=0;
 static int answer=Pending;
 static float sampled;
 static U Generation(){return 1;}
 static U Revision(uintptr_t){return rev;}
 static int Observe(const Sight&,const Matrix* parts,U){
  submissions++;sampled=parts[0].a[3][2];return answer;
 }
 static int Collect(const Sight&,U){collects++;return answer;}
}
namespace bf2oe_sight_mesh {
@@SPLITS@@
}
@@RENDER@@
namespace br=bf2oe_sight_render;
struct Action {
 void *actor,*weapon,*instance;
 bool exiting,sightPending;
 u32 sightSince,sightProof;
 int sightEntry,sightStatus;bool valid;
};
static u8 actor[700],gun[512],renderer[720],definition[128],zoom[96],ammo[96],component[32],context[128],skel[32],idle[64];
static Action root_reload={},bolt_fallback_receipt={},bolt_aim={};

static void* local_actor(){return actor;}
static void* inspect_weapon(void*){return gun;}
static void* reload_ammo(void*){return ammo;}
static bool RootAdsSightMainThread(){return true;}
static bool AdsReloadEnabledFor(void*){return true;}
static void* ads_sight_renderer=(void*)0x100000;
static diag::Lookup ads_sight_lookup=br::lookup;
static bool SideZoomLodDisplayedOwner(void*,void*& z,void*& w,void*& r){z=zoom+16;w=gun;r=renderer;return true;}
static bool DefaultSidePresentationOwns(){return false;}
static bool DefaultSidePresentationKeepsScope(){return false;}
static float DefaultSidePresentationPhase(){return 0;}
template<class T>T engine(u32 v){return (T)v;}
namespace AdsPoseReference {static struct {u32 count;}stable;static u32 aimEpoch=1;}
struct {struct {u32 actorEpoch,actor,weaponEpoch,weapon;}facts;}ActionCoreFrame;
struct {void *actor,*weapon,*context,*skeleton,*pose,*definition,*sightIdle;u32 valid,sightStance,sightBranch,sightActorEpoch,sightWeaponEpoch;struct {float a[16];}relative;}root_cache;
@@NATIVE@@
using namespace bf2oe_sight;
#define REQUIRE(cond) do {if(!(cond))return __LINE__;checks++;}while(0)
static int test(unsigned& checks){
 ActionCoreFrame.facts={1,(u32)actor,4,(u32)gun};
 field<void*>(actor,0x288)=skel;
 root_cache={actor,gun,context,skel,actor,definition,idle,1,0,0,1,4};
 root_cache.relative.a[14]=.4f;
 field<void*>(skel,4)=actor;field<void*>(skel,8)=definition;
 field<void*>(gun,0x38)=renderer;field<void*>(gun,0x18c)=zoom+16;
 field<void*>(gun,0x1a4)=component;field<u32>(component,0)=0x8f6ca0;field<void*>(component,4)=context;
 field<void*>(zoom,12)=gun;field<u32>(zoom,0x1c)=1;
 field<u32>(renderer,0)=0x31b350;field<void*>(renderer,0x2ac)=gun;
 field<void*>(renderer,0x284)=actor;field<void*>(renderer,0x258)=definition;
 field<u8>(definition,0x4c)=1;field<float>(renderer,0x268)=.8f;
 field<u32>(renderer,0x290)=1;field<u32>(renderer,0x1dc)=1;
 auto edge=[](u32 level){u32 prior=field<u32>(zoom,0x1c);field<u32>(zoom,0x1c)=level;RootAdsSightObserveZoom(zoom,prior);};
 br::Projection projection{1,.68f,.38f,.01f};
 bf2oe_sight_pose::Matrix parts[16]={};parts[0].a[3][2]=9;
 auto draw=[&](){
  diag::Owner o{};o.size=sizeof(o);
  int mode=BF2OEAdsSightRead(&o,(u32)renderer);
  if(mode)br::capture(o,projection,parts,field<u32>(renderer,0x1dc),mode==diag::CheckProjection);
  return mode;
 };
 u32 n=0;
 diag::Owner part{};part.size=sizeof(part);part.meshTemplate=42;part.lod=1;
 auto partsQuery=[&](){part.verifiedParts=diag::PartQuery;return br::lookup(&part,&n);};
 bf2oe_sight_mesh::splits[0]={42,1,rev,1,128};
 REQUIRE(partsQuery()==diag::PartReply&&!n&&part.verifiedParts==128&&!submissions);
 part.lod=0;REQUIRE(partsQuery()==diag::PartReply&&!part.verifiedParts);
 part.lod=1;rev=2;REQUIRE(partsQuery()==diag::PartReply&&!part.verifiedParts);
 rev=0;REQUIRE(partsQuery()==diag::NoRevision&&!part.verifiedParts);
 rev=1;part.meshTemplate=43;REQUIRE(partsQuery()==diag::PartReply&&!part.verifiedParts);
 diag::Owner bad{};bad.size=60;
 REQUIRE(!BF2OEAdsSightRead(&bad,(u32)renderer)&&br::lookup(&bad,&n)==diag::InvalidOwner);
 root_reload=bolt_fallback_receipt={actor,gun,actor,false,true,tick};
 bolt_fallback_receipt.valid=true;bolt_aim=bolt_fallback_receipt;REQUIRE(!verify(root_reload,n)&&root_reload.sightPending);
 REQUIRE(draw()==diag::CheckProjection&&sampled==.4f&&submissions==1);
 REQUIRE(!verify(bolt_fallback_receipt,n)&&bolt_fallback_receipt.sightPending);
 auto screen=[](){return br::fullscreen(42,(u32)actor,(u32)gun,(u32)(zoom+16),1);};
 br::begin_scene(42);REQUIRE(!screen().instance);
 answer=Overlay;tick+=30;draw();
 REQUIRE(screen().instance==(u32)renderer&&screen().mesh==(u32)definition);
 REQUIRE(!br::fullscreen(41,(u32)actor,(u32)gun,(u32)(zoom+16),1).instance);
 REQUIRE(!br::fullscreen(42,(u32)actor,(u32)gun+4,(u32)(zoom+16),1).instance);
 REQUIRE(!br::fullscreen(42,(u32)actor,(u32)gun,(u32)(zoom+16),2).instance);
 REQUIRE(!br::fullscreen(42,(u32)actor,(u32)gun,(u32)zoom,1).instance);
 ++rev;REQUIRE(!screen().instance);--rev;
 br::begin_scene(42);REQUIRE(!screen().instance);
 draw();REQUIRE(screen().instance==(u32)renderer);
 REQUIRE(verify(root_reload,n)&&verify(bolt_fallback_receipt,n)&&n==1);
 u32 initial=submissions,proof=root_reload.sightProof;
 answer=Normal;
 for(int i=0;i<100;i++){tick+=300;draw();REQUIRE(verify(root_reload,n)&&submissions==initial);}
 edge(0);REQUIRE(!verify(bolt_aim,n)&&!verify(root_reload,n)&&!verify(bolt_fallback_receipt,n)&&!draw());
 edge(1);REQUIRE(verify(bolt_aim,n)&&verify(bolt_fallback_receipt,n)&&bolt_fallback_receipt.sightProof!=proof);
 draw();REQUIRE(verify(root_reload,n)&&verify(bolt_fallback_receipt,n));
 REQUIRE(!root_reload.sightPending&&submissions==initial);
 REQUIRE(verify(bolt_aim,n)&&verify(bolt_fallback_receipt,n));
 projection.id++;draw();REQUIRE(!screen().instance);REQUIRE(!verify(root_reload,n)&&!verify(bolt_fallback_receipt,n));
 auto ordinary=Action{actor,gun,actor,false,true,tick};
 REQUIRE(!verify(ordinary,n)&&!ordinary.sightPending&&ordinary.sightStatus==diag::Ordinary);
 initial=submissions;answer=Overlay;tick+=2000;draw();REQUIRE(submissions==initial);
 // Multi-part: movement may keep a view fresh but can never seed a verdict.
 field<u32>(renderer,0x1dc)=5;field<u32>(context,8)=4;
 u8 head[12]={},node[12]={},member[80]={};
 field<void*>(context,0x60)=head;field<void*>(head,0)=node;field<void*>(node,0)=head;
 field<void*>(node,8)=member;field<void*>(member,8)=idle;
 for(int i=0x20;i<=0x28;i+=4)field<float>(member,i)=1;
 field<u32>(context,0x64)=2;REQUIRE(draw()==2&&submissions==initial);
 field<u32>(context,0x64)=1;field<float>(member,0x28)=.5f;REQUIRE(draw()==2&&submissions==initial);
 field<float>(member,0x28)=1;field<void*>(member,8)=gun;REQUIRE(draw()==2&&submissions==initial);
 field<void*>(member,8)=idle;field<u32>(ammo,0x3c)=3;REQUIRE(draw()==2&&submissions==initial);
 field<u32>(ammo,0x3c)=0;answer=Pending;REQUIRE(draw()==1&&submissions==initial+1&&sampled==9);
 field<u32>(context,0x64)=2;answer=Overlay;tick+=20;REQUIRE(draw()==2&&br::view.proof&&collects);
 auto late=Action{actor,gun,actor,false,true,tick-121};REQUIRE(!verify(late,n)&&!late.sightPending);
 auto current=Action{actor,gun,actor,false,true,tick};REQUIRE(verify(current,n)&&n==5);
 rev++;REQUIRE(!verify(current,n)&&!current.sightProof);
 draw();REQUIRE(!br::view.proof);
 field<u32>(context,0x64)=1;draw();REQUIRE(br::view.proof);
 field<u32>(context,4)=1;draw();REQUIRE(!br::view.proof);
 field<u32>(context,4)=0;draw();REQUIRE(br::view.proof);
 ActionCoreFrame.facts.weapon=0;REQUIRE(!draw());
 ActionCoreFrame.facts.weapon=(u32)gun;
 root_cache.valid=0;draw();REQUIRE(!br::view.proof);
 return 0;
}
extern "C" void CALLBACK Run(HWND,HINSTANCE,LPSTR,int){
 unsigned checks=0;int failure=test(checks);
 FILE* f=nullptr;if(!fopen_s(&f,"result.txt","w")){fprintf(f,"%d %u",failure,checks);fclose(f);}
}
'''

def fixture_source():
    render = (LENS/'sight_render_binding.hpp').read_text(encoding='utf8')
    render = render[render.index('namespace bf2oe_sight_render'):render.index('static bf2oe_ads_sight::Lookup bind')]
    native = (CORE/'AdsSightRuntime.h').read_text(encoding='utf8')
    scope = (CORE/'ScopedReloadPresentation.h').read_text(encoding='utf8')
    native = native[native.index('static bool RootSightRetryable'):]
    native += scope[scope.index('static void RootBoltSightZoom'):scope.index('namespace ScopedReloadPresentation')]
    native += scope[scope.index('template<class Action> static bool verify'):scope.index('// A missing zoom-shift')]
    mesh=(LENS/'sight_mesh_acquisition.hpp').read_text(encoding='utf8')
    splits=mesh[mesh.index('struct SplitRecord'):mesh.index('static void snapshot(')]
    return FIXTURE.replace('@@SPLITS@@',splits).replace('@@RENDER@@', render.replace('GetTickCount()', 'clock_ms()')+'}\n').replace('@@NATIVE@@', native)


def run():
    sys.path.insert(0,str(ROOT/'tests-495'))
    from test_default_side_crosshair import vc_environment
    env,compiler=vc_environment()
    with tempfile.TemporaryDirectory(prefix='ads-sight-') as td:
        folder=Path(td)
        (folder/'fixture.cpp').write_text(fixture_source(),encoding='utf8')
        env.update(TMP=td,TEMP=td)
        subprocess.run([compiler,'/nologo','/LD','/MT','/O2','/utf-8','/std:c++17','/EHsc','/I'+str(LENS),
                        'fixture.cpp','/link','/machine:x86','/NOIMPLIB','/EXPORT:Run=_Run@16'],
                       cwd=td,env=env,check=True)
        subprocess.run([str(Path(os.environ['WINDIR'])/'SysWOW64/rundll32.exe'),'fixture.dll,Run'],cwd=td,env=env,check=True,timeout=30)
        line,checks=map(int,(folder/'result.txt').read_text().split())
        assert not line, f'Failure at fixture line {line}'
        print(f'ADS_SIGHT_LIFECYCLE_PASS checks={checks}')


if __name__=='__main__':
    run()
