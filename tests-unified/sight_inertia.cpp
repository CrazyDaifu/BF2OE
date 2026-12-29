#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cmath>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include "motion_action_json.hpp"
using u32=unsigned int;
using u8=unsigned char;
template<class T>static T& field(void* p,u32 i){return *reinterpret_cast<T*>((u8*)p+i);}
#include "UniversalRigidPose.h"
#include "GripSpace.h"
@@math@@
#include "DefaultSideRootFallback.h"
static u8 actor[32],skeleton[40],defs[36*70],locals[72*70],asset[96];
static u32 now=100;
static bool valid=true;
static u32 clock_ms(){return now;}
static bool DisplayPoseCanEvaluate(){return true;}
static u32 DisplayPoseThread(){return 1;}
static void* RootHierarchyReturnAddress=(void*)0x1234;
static struct {void* skeleton;u32 serial;}display_scope={skeleton,1};
static struct {bool active;}root_temporary;
static struct {struct{void* context;}contract;bool owns;}default_side={{actor},true};
static void* local_actor(){return actor;}
static bool RootSkeletonProfile(void* s){return s==skeleton;}
static bool GestureOwnsPresentation(){return false;}
static bool GenericHolsterDisplayOwns(void*,void*){return false;}
static bool SlideSideDefaultOwns(){return false;}
static bool DefaultSideGraphCurrent(){return true;}
static bool DefaultSideVisualZoomReady(){return true;}
static bool independent;
static bool SideZoomLodHasSeparateScope(){return independent;}
static float DefaultSidePresentationPhase(){return .5f;}
static float targetX=0;
static bool DefaultSideBasis(){return true;}
static bool DefaultSideCachedBone(u32 bone,PoseMatrix& out){
 out=PoseIdentity();if(bone==1)out.a[12]=targetX;return true;
}
static u8 adsIdle[96],adsEntry[96],member[96],zoomData[32];
static bool readBolt,modelReady=true,enabled=true;
static PoseMatrix shiftFrames[128][3],steadyIdle;
static bool RootReadAssetFrame(void* clip,u32 bone,u32 frame,PoseMatrix* out){
 *out=PoseIdentity();
 if(readBolt){
  if(clip==asset&&frame<128&&(bone==0||bone==1||bone==54))*out=shiftFrames[frame][bone==54?2:bone];
  if((clip==adsIdle||clip==adsEntry)&&bone==54)*out=steadyIdle;
 }
 return true;
}
#include "ParkedAds.h"
static bool AdsReloadEnabledFor(void*){return enabled;}
static bool SideZoomLodHasDisplayedScopeModel(void*){return independent&&modelReady;}
static bool SideZoomLodNativeMainPoseCompatible(void*){return modelReady;}
static void* DefaultSideZoomComponent(void*){return zoomData;}
static void* RootSingleAnimation(void* b){return b;}
static void* RootMountedAdsIdle(void*){return adsIdle;}
static void* NativeAimRoot(void* c){return c;}
static void* DefaultSideRootTransition(void*){return adsEntry;}
static void* NativeAimMountedBranch(void* c,bool){return c;}
static bool BoltShiftBranch(void* c,void*& tr,void*& b){tr=c;b=asset;return true;}
static u32 RootBytesHash(const u8* p,u32 count){u32 h=0;while(count--)h=h*33u+*p++;return h;}
@@display@@
struct ActionOwnerSession{u32 unused;};
namespace PresentationTime{
struct State{u32 ignored;};
static void Begin(State&,u32){}
static float Step(State&,u32,u32,bool){return 0;}
}
#include "BoltAimSample.h"
@@state@@
static bool BoltAimOwner(const BoltAimPlayback& s){return valid&&s.valid;}
static void BoltAimClear(BoltAimPlayback& s){s={};}
static bool BoltAimRefreshCursor(BoltAimPlayback& s){return s.instance!=nullptr;}
@@carry@@
#include "BoltFallbackBlend.h"
static void* inspect_weapon(void*){return actor;}
static bool BoltFallbackPrepare(void*){return true;}
static bool BoltFallbackCacheLive(){return true;}
static u32 RootReloadBlendMs(){return 180;}
@@fallback@@
static PoseMatrix x(float pos){PoseMatrix m=PoseIdentity();m.a[12]=pos;return m;}
static bool close(float a,float b){return std::fabs(a-b)<.00001f;}
#define CHECK(test) do{++count;if(!(test))return __LINE__;}while(0)
namespace ReloadSwitchTest {
static u8 context[128],trigger[56],bundle[48],other[48];
static bool bound=true,live=true,modern=false;
static int aim_switch_owner;
static bool ActionOwnerLive(int,void*,void*){return bound;}
static bool RootPresentationLive(void* c){return live&&c==context;}
static void* ModernReloadPresentation(void*){return modern?other:nullptr;}
namespace WeaponProfile {enum {MainToSide,AuthoredSideTransition};}
struct Playback {float seconds;};
static Playback WeaponProfilePlayback(void*,u32){return {};}
static struct AimModeSwitchState {
 bool checked;
 void *actor,*weapon,*context,*trigger,*transition,*profileFactory;
 struct {struct {void* nativeTransition;Playback playback[2];}authored;}authored;
 void *root,*enterNormal,*enterSide;
}aim_mode_switch_state={true,actor,asset,context,trigger,bundle};
static struct {void *actor,*weapon;SightInertia::Branch sightSwitch;void* instance;}root_reload={actor,asset};
static struct {
 void *actor,*weapon,*context;
 bool valid,hasLastShown,hasLastAdsShown,hasLastShownAim;
 PoseMatrix lastShownAim;
 u32 lastShownAt;
}root_cache={actor,asset,context,true,true,true,true};
// A native Play returns the input bundle as a sentinel in this fixture.
static void* __fastcall play(void*,void*,void*,void* b,u32,float,float){return b;}
template<class T>static T engine(u32 address){return address==0x7f7a20?(T)&play:(T)address;}
#include "SightSwitchPolicy.h"
namespace MotionDiagnostic {
static bf2oe_motion_schedule::Snapshot schedule;
static bf2oe_motion_schedule::PartSample lastParts;
static volatile long scheduleActive,scheduleDropped;
static u32 scheduleStart;
static void ResetMovement(){}
static bool ScheduleEnter(){return true;}
static void ScheduleLeave(){}
}
static u8 soldier[768],weapon[512],component[16];
static void* local_actor(){return soldier;}
static void* inspect_weapon(void*){return weapon;}
static bool BF2OEDebugHotkeysEnabled(){return true;}
@@trace@@
static bool McxEntryBundle(void*,void*){return false;}
static constexpr float WeaponActionPlaybackRateLimit=60000.f;
static constexpr u32 WeaponActionRetimed=1;
struct Fade {u32 mask;};
static Fade WeaponActionFadeState(void*){return {};}
static bool playing_message(void*,u32){return false;}
static bool playing_reload(void*){return false;}
static u8 ammo[80];
static bool holster;
static void* reload_ammo(void*){return ammo;}
static bool EquipmentReloadBlockedFor(void*,void*){return holster;}
#include "AimModeDeferred.h"
@@switch@@
static int run(unsigned& count){
 using namespace bf2oe_motion_schedule;
 auto& sample=MotionDiagnostic::schedule;
 auto& last=sample.lastSwitch.decision;
 field<void*>(weapon,0x1a4)=component;field<void*>(component,4)=context;
 CHECK(MotionScheduleControl(Begin,0,0));
 static PartSample partCopy;
 CHECK(!MotionScheduleControl(ReadParts,(u32)&partCopy,sizeof(partCopy)));
 MotionDiagnostic::lastParts.serial=42;
 CHECK(!MotionScheduleControl(ReadParts,(u32)&partCopy,sizeof(partCopy)-4));
 CHECK(MotionScheduleControl(ReadParts,(u32)&partCopy,sizeof(partCopy))&&partCopy.serial==42);
 sample.hierarchy.actor=(u32)soldier;sample.hierarchy.weapon=(u32)weapon;
 sample.hierarchy.context=(u32)context;sample.hierarchy.serial=1;
 auto& aim=aim_mode_switch_state;
 field<void*>(trigger,0)=(void*)0x941610;
 field<u32>(trigger,0x30)=16;
 field<float>(other,0x1c)=field<float>(bundle,0x1c)=.2f;
 auto request=[](void* b,u32 priority){
  return ModernReloadZoomTransition(context,nullptr,trigger,b,priority,1,(field<u32>(context,8)&16)?1.f:-1.f);
 };
 auto& blend=root_reload.sightSwitch;
 for(bool authored:{false,true})for(u32 mask:{20u,4u}){
  aim.authored.authored.nativeTransition=authored?bundle:nullptr;
  aim.transition=authored?other:bundle;
  field<u32>(context,8)=mask;
  now=0xfffffff0u;
  root_cache.lastShownAim=x(0);root_cache.lastShownAt=now-7;
  CHECK(!request(bundle,10000));
  CHECK(field<u32>(context,8)==mask);
  for(u32 age:{0u,100u,200u}){
   auto a=x(.1f);blend.apply(a,now+age,mask&16,true);
   CHECK(close(a.a[12],.1f*age/200));
  }
  CHECK(!blend.duration);
  CHECK(!request(bundle,10000));
  auto a=x(.1f);blend.apply(a,now+100,mask&16,true);
  root_cache.lastShownAim=a;now+=100;root_cache.lastShownAt=now;
  field<u32>(context,8)^=16;
  CHECK(!request(bundle,10000));
  auto reverse=x(0);blend.apply(reverse,now,(mask^16)&16,true);
  CHECK(close(reverse.a[12],.05f));
  blend.apply(reverse,now,mask&16,true);CHECK(!blend.duration);
  root_cache.lastShownAt=now-81;
  CHECK(!request(bundle,10000)&&!blend.duration);
  CHECK(request(other,10000)==other);
  CHECK(request(bundle,8000)==bundle);
  bound=false;CHECK(request(bundle,10000)==bundle);bound=true;
  live=false;CHECK(request(bundle,10000)==bundle);
  modern=true;CHECK(request(bundle,10000)==other);modern=false;live=true;
 }
 field<u32>(context,8)=20;
 root_cache.lastShownAt=now;field<float>(other,0x1c)=.15f;
 aim.authored.authored.playback[1].seconds=.12f;
 CHECK(!request(bundle,10000)&&close(blend.duration,120)&&last==SightSwitch::Decision::KeepReload);
 aim.authored.authored.playback[1].seconds=0;
 CHECK(!request(bundle,10000)&&close(blend.duration,150));
 auto next=x(.2f);
 blend.apply(next,now+30,16,false);CHECK(!blend.duration&&close(next.a[12],.2f));
 root_cache.hasLastShown=false;CHECK(!request(bundle,10000)&&!blend.duration);
 aim.checked=false;CHECK(request(bundle,10000)==bundle);aim.checked=true;
 aim.profileFactory=other;CHECK(request(bundle,10000)==bundle);aim.profileFactory=nullptr;
 field<u32>(context,8)=0;CHECK(request(bundle,10000)==bundle);
 field<u32>(trigger,0x30)=4;CHECK(!request(bundle,10000));
 field<u32>(trigger,0x30)=2;CHECK(request(bundle,10000)==bundle);
 field<u32>(trigger,0x30)=4;CHECK(request(bundle,9000)==bundle);
 field<void*>(trigger,0)=(void*)0x941408;CHECK(request(bundle,10000)==bundle);
 field<void*>(trigger,0)=(void*)0x941610;
 bolt_aim.context=context;bolt_aim.valid=true;bolt_aim.instance=bundle;
 CHECK(BoltAimBeforePlay(context,trigger,10000));
 field<u32>(trigger,0x30)=16;CHECK(BoltAimBeforePlay(context,trigger,10000));
 CHECK(!BoltAimBeforePlay(context,trigger,9000));
 field<u32>(trigger,0x30)=32;CHECK(!BoltAimBeforePlay(context,trigger,10000));
 bolt_aim={};
 u8 packet[288]={},head[16]={},node[16]={},inst[80]={},fire[64]={};
 aim.root=other;
 field<u32>(context,8)=field<u32>(context,12)=4;
 field<void*>(context,0x60)=head;field<u32>(context,0x64)=1;
 field<void*>(head,0)=node;field<void*>(node,0)=head;field<void*>(node,8)=inst;
 field<void*>(inst,8)=bundle;field<void*>(inst,12)=fire;
 field<void*>(fire,0)=(void*)0x941408;field<u32>(fire,0x30)=1;
 field<float>(inst,0x28)=1;
 field<float>(packet,32)=1;field<u32>(packet,256)=256;
 CHECK(!aim_mode_deferred_ready(packet,true)&&aim_mode_deferred.pending&&last==SightSwitch::Decision::WaitFire);
 CHECK(!aim_mode_deferred_ready(packet,false)&&field<float>(packet,32)==1);
 field<float>(inst,0x10)=.2f;
 CHECK(aim_mode_deferred_ready(packet,false)&&!aim_mode_deferred.pending);
 CHECK(aim_mode_deferred_ready(packet,true)); // held fire alone cannot block
 field<float>(inst,0x10)=0;
 CHECK(!aim_mode_deferred_ready(packet,true));
 CHECK(!aim_mode_deferred_ready(packet,true)&&!aim_mode_deferred.pending);
 CHECK(!aim_mode_deferred_ready(packet,true));
 now+=2001;CHECK(!aim_mode_deferred_ready(packet,false)&&!aim_mode_deferred.pending);
 CHECK(!aim_mode_deferred_ready(packet,true));
 field<float>(packet,48)=1;field<u32>(packet,256)|=1u<<12;
 CHECK(!aim_mode_deferred_ready(packet,false)&&!aim_mode_deferred.pending);
 field<float>(packet,48)=0;field<u32>(packet,256)=0;
 CHECK(!aim_mode_deferred_ready(packet,true));
 holster=true;CHECK(!aim_mode_deferred_ready(packet,false)&&!aim_mode_deferred.pending);holster=false;
 for(u32 state:{2u,3u,4u,5u,6u}){
  CHECK(!aim_mode_deferred_ready(packet,true));
  field<u32>(ammo,0x3c)=state;
  CHECK(!aim_mode_deferred_ready(packet,false)&&!aim_mode_deferred.pending);
  field<u32>(ammo,0x3c)=0;
  CHECK(!aim_mode_deferred_ready(packet,false));
 }
 field<u32>(fire,0x30)=2;CHECK(aim_mode_deferred_ready(packet,true));
 field<u32>(fire,0x30)=1;field<float>(inst,0x28)=0;
 CHECK(aim_mode_deferred_ready(packet,true));
 field<u8>(inst,0x34)=1;CHECK(!aim_mode_deferred_ready(packet,true));
 aim_mode_cancel_deferred();CHECK(!aim_mode_deferred_ready(packet,false));
 field<void*>(node,0)=nullptr;CHECK(!aim_mode_deferred_ready(packet,true)&&!aim_mode_deferred.pending);
 Timing timing{};
 CHECK(!MotionScheduleControl(ReadTiming,(u32)&timing,sizeof(timing)));
 sample.update=sample.hierarchy;
 sample.update.skeleton=(u32)skeleton;
 field<void*>(soldier,0x288)=skeleton;
 using MotionDiagnostic::Stage;
 using MotionDiagnostic::MarkHierarchy;
 MarkHierarchy(other,11,Stage::Enter);
 MarkHierarchy(skeleton,12,Stage::Enter);
 MarkHierarchy(skeleton,12,Stage::Local);
 MarkHierarchy(skeleton,13,Stage::Busy);
 MarkHierarchy(skeleton,14,Stage::ScopeMissing);
 MarkHierarchy(skeleton,15,Stage::WrongDepth);
 MarkHierarchy(skeleton,16,Stage::InvalidInput);
 MarkHierarchy(skeleton,17,Stage::Returned);
 field<u32>(soldier,0x254)=7;
 CHECK(!MotionScheduleControl(ReadTiming,(u32)&timing,sizeof(timing)-4));
 CHECK(MotionScheduleControl(ReadTiming,(u32)&timing,sizeof(timing))&&timing.gateAtPresent==1);
 CHECK(timing.entered==1&&timing.local==1&&timing.returned==5);
 CHECK(timing.lockMiss==1&&timing.scopeMiss==1&&timing.depthMiss==1&&timing.proofMiss==1);
 CHECK(timing.entryUpdate==1&&timing.entryThread==12&&timing.returnThread==17&&timing.returnLow==12345);
 field<u32>(soldier,0x254)=0;
 CHECK(MotionScheduleControl(ReadTiming,(u32)&timing,sizeof(timing))&&timing.gateAtPresent==0);
 field<void*>(soldier,0x288)=nullptr;
 Snapshot n={};
 bf2oe_motion_palette::History copy{};
 CHECK(!MotionScheduleControl(bf2oe_motion_palette::ReadHistory,(u32)&copy,sizeof(copy)-4));
 CHECK(MotionScheduleControl(bf2oe_motion_palette::ReadHistory,(u32)&copy,sizeof(copy)));
 CHECK(!copy.count);
 n.movement.update=45678;
 CHECK(MotionScheduleControl(Read,(u32)&n,2728)&&n.movement.update==45678);
 n.lastSwitch.serial=12345;
 CHECK(MotionScheduleControl(Read,(u32)&n,2684)&&n.lastSwitch.serial==12345);
 CHECK(!MotionScheduleControl(Read,(u32)&n,sizeof(n)-1));
 CHECK(MotionScheduleControl(Read,(u32)&n,sizeof(n))&&n.lastSwitch.serial==sample.lastSwitch.serial);
 CHECK(n.lastSwitch.decision==SwitchDecision::WaitFire&&n.lastSwitch.instance==(u32)inst);
 auto serial=sample.lastSwitch.serial;
 SightSwitch::observe(other,16,0,SwitchDecision::WaitFire,trigger,bundle,inst);
 CHECK(sample.lastSwitch.serial==serial);
 CHECK(MotionScheduleControl(End,0,0));
 SightSwitch::observe(context,16,0,SwitchDecision::WaitFire,trigger,bundle,inst);
 CHECK(sample.lastSwitch.serial==serial&&!MotionScheduleControl(Read,(u32)&n,sizeof(n)));
 n.hierarchy.serial=1;n.hierarchy.actor=1;n.hierarchy.weapon=2;n.hierarchy.context=3;
 n.lastSwitch={1,0xfffffff0,1,2,3,16,10000,SwitchDecision::CarryBolt,4,5,6};
 std::ostringstream out;switch_json(out,n);
 CHECK(out.str().find("CarryBolt")!=std::string::npos);
 n.hierarchy.tick=300;out.str("");switch_json(out,n);CHECK(out.str()=="null");
 n.hierarchy.tick=10;n.hierarchy.weapon=9;out.str("");switch_json(out,n);CHECK(out.str()=="null");
 now=100;
 return 0;
}
}
static int verify(unsigned& count){
 if(int line=ReloadSwitchTest::run(count))return line;
 using namespace DefaultSideRootFallback;
 PoseMatrix o;
 // Compare identical handoffs observed at different sample intervals.
 for(unsigned step:{1u,7u,16u,33u}){
  Continuity c={};const u32 t=0xfffffff0u;
  CHECK(Continue(c,x(0),x(.060f),Full,t,1,o));
  for(u32 i=step;i<100+step;i+=step){
   const float motion=.0002f*i;
   CHECK(Continue(c,x(motion),x(.1f+motion),Root,t+i,1,o));
   CHECK(close(o.a[12],.06f+motion+.04f*ActionInertia::ease(i/80.f)));
   CHECK(c.handoff==(i<80));
  }
 }
 // Irregular spacing, a same-timestamp retry and arbitrary rotations.
 const PoseMatrix turned=PoseFromQuat(PoseUnit({.1f,.3f,-.04f,.8f}));
 SightInertia::Seam seam={};
 CHECK(SightInertia::begin(seam,turned,x(.06f),9,80));
 for(unsigned delta:{0u,0u,3u,7u,23u,53u,79u,80u,102u}){
  PoseMatrix candidate=x(.06f),baseline=candidate,expected;
  CHECK(SightInertia::apply(seam,candidate,9+delta));
  CHECK(ActionInertia::bridge(turned,baseline,delta>=80?1.f:delta/80.f,expected));
  for(unsigned k=0;k<16;k++)CHECK(close(candidate.a[k],expected.a[k]));
  if(delta>=80)CHECK(!std::memcmp(&baseline,&candidate,sizeof(candidate)));
 }
 Continuity c={};
 CHECK(!Continue(c,x(0),x(0),Native,0,1,o));
 CHECK(Continue(c,x(0),x(.1f),Full,0,1,o));
 CHECK(Continue(c,x(.01f),x(.01f),Native,8,1,o)&&close(o.a[12],.11f));
 CHECK(Continue(c,x(.01f),x(.04f),Root,16,1,o)&&c.handoff);
 CHECK(Continue(c,x(.01f),x(.07f),Full,20,1,o,true)&&!c.handoff&&close(o.a[12],.07f));
 CHECK(Continue(c,x(0),x(.15f),Root,150,1,o)&&!c.handoff&&close(o.a[12],.15f));
 // Preserve an arbitrary recoil step during an active seam.
 CHECK(Continue(c,x(0),x(.19f),Full,160,1,o));
 CHECK(Continue(c,x(0),x(.22f),Full,170,1,o)&&close(o.a[12],.18f+.04f*ActionInertia::ease(.25f)));
 for(unsigned i=0;i<70;++i)field<PoseMatrix>(locals,i*72)=PoseIdentity();
 field<void*>(skeleton,4)=locals;field<void*>(skeleton,8)=defs;field<u32>(skeleton,0x14)=70;
 field<unsigned short>(defs,7*36+6)=4;field<unsigned short>(defs,33*36+6)=30;
 asset[0]=1;field<float>(asset,8)=1;field<unsigned short>(asset,0x3c)=2;
 auto& s=bolt_aim;
 s.actor=s.weapon=s.context=s.instance=actor;s.pose=locals;s.skeleton=skeleton;s.definition=defs;
 s.asset=asset;s.sourceLayout=GripSpace::layout(asset);s.thread=1;s.valid=true;s.rate=s.assetScale=s.seconds=1;
 bool model=false;
 auto publish=[&](){++display_scope.serial;return BoltAimApply(skeleton,actor,0x1234,model);};
 auto finish=[&](bool corrupt=false){
  const u32 serial=display_scope.serial;
  BoltAimRemember(skeleton,actor,serial);
  DisplayLowerRestore(skeleton);DisplaySideRestore(skeleton);
  if(corrupt)field<PoseMatrix>(locals,72).a[13]=.1f;
  BoltAimCommit(skeleton,serial);
  field<PoseMatrix>(locals,72)=PoseIdentity();
 };
 {
  const auto original=s;
  const auto id=PoseIdentity();
  for(int j=-1000;j<=1000;j++){
   float v=j*.0001f,d=AdsActionDepth::soften(v);
   CHECK(std::fabs(d)<=.005001f&&close(d,-AdsActionDepth::soften(-v)));
   if(std::fabs(v)<=.003f)CHECK(d==v);
   CHECK(AdsActionDepth::soften(v+.0001f)>=d);
   CHECK(std::fabs(AdsActionDepth::withExtra(.25f,.25f+d,.25f+v)-.25f)<.00501f);
  }
  CHECK(close(AdsActionDepth::withExtra(.25f,.45f,.48f),.45f));
  PoseMatrix aim=id,start=id,tail=id;aim.a[14]=.25f;start.a[14]=.303f;start.a[13]=.027f;
  tail=start;tail.a[14]+=.03f;
  CHECK(!s.steady.bind(aim,start,tail));
  auto shifted=aim;shifted.a[14]+=.028f;
  CHECK(s.steady.bind(aim,shifted,shifted)&&!s.steady.rebase);
  auto centered=shifted;CHECK(s.steady.correct(shifted,1,centered)&&close(centered.a[14],aim.a[14]));
  auto distant=aim;distant.a[14]=1.125f;
  CHECK(s.steady.bind(distant,distant,distant)&&!s.steady.rebase);
  auto farSample=distant;farSample.a[14]+=.045f;
  CHECK(s.steady.correct(farSample,1,farSample)&&farSample.a[14]-distant.a[14]<.00501f);
  CHECK(s.steady.bind(aim,aim,aim)&&!s.steady.rebase);
  PoseMatrix raw=aim;raw.a[14]+=.002f;CHECK(!s.steady.correct(raw,1,raw));
  CHECK(s.steady.bind(aim,start,start)&&s.steady.rebase);
  raw=start;raw.a[12]+=.02f;
  CHECK(s.steady.correct(start,1,raw)&&close(raw.a[12],.02f)&&close(raw.a[14],.25f));
  CHECK(!s.steady.correct(start,0,raw));
  // The camera is turned sideways. Depth correction must move the
  // common root along camera Z and preserve both screen axes.
  const PoseMatrix camera=PoseFromQuat(PoseUnit({0,.7071f,0,.7071f}));
  PoseMatrix turned=PoseMul(start,camera);
  AdsActionDepth::constrain(turned,id,camera,.25f,1);
  auto relative=PoseMul(turned,PoseInv(camera));
  CHECK(close(relative.a[12],start.a[12])&&close(relative.a[13],start.a[13]));
  CHECK(close(relative.a[14],.25f+AdsActionDepth::soften(.053f)));
  PoseMatrix unchanged=turned;AdsActionDepth::constrain(turned,id,camera,0,0);
  CHECK(!memcmp(&unchanged,&turned,sizeof(turned)));
  raw=start;raw.a[14]-=.004f;
  CHECK(s.steady.correct(start,1,raw)&&close(raw.a[14],.246f)); // overlapping shot preserved
  tail=aim;tail.a[13]=.95f;
  CHECK(!s.steady.bind(aim,tail,tail));
  CHECK(s.steady.bind(aim,start,start));
  s.bundle=asset;s.instance=member;s.trigger=actor;independent=true;
  field<u32>(actor,8)=4;field<u32>(zoomData,12)=1;
  field<float>(member,32)=field<float>(member,36)=field<float>(member,40)=1;
  modelReady=false;CHECK(!publish());modelReady=true;
  enabled=false;CHECK(!publish());enabled=true;
  field<u32>(zoomData,12)=0;CHECK(!publish());field<u32>(zoomData,12)=1;
  field<u32>(actor,8)=20;CHECK(!publish());field<u32>(actor,8)=4;
  FILE* f=nullptr;fopen_s(&f,"bolt.dat","rb");
  if(f){
   unsigned n,rows;float seconds;
   CHECK(fread(&n,4,1,f)&&n>=2&&n<=128&&fread(&rows,4,1,f)&&rows&&fread(&seconds,4,1,f));
   CHECK(fread(&steadyIdle,64,1,f)&&fread(shiftFrames,sizeof(shiftFrames[0]),n,f)==n);
   field<unsigned short>(asset,0x3c)=(unsigned short)n;field<float>(asset,8)=seconds;
   readBolt=true;s.seconds=seconds;s.sourceLayout=GripSpace::layout(asset);s.steady={};
   PoseMatrix rest;CHECK(PoseBaseline::sample(asset,0,raw,rest));
   BoltPrepareSteady(s,rest);CHECK(s.steady.active&&!s.steady.rebase);
   field<unsigned short>(adsEntry,0x3c)=2;
   BoltPrepareSteady(s,rest);CHECK(s.steady.active&&s.steady.rebase);
   float before=0,after=0,peak=0;
   for(unsigned i=0;i<rows;i++){
    float data[4];CHECK(fread(data,sizeof(data),1,f));
    s.elapsed=data[0];field<float>(member,40)=data[1];field<float>(member,32)=data[2];field<float>(member,36)=data[3];
    for(u32 k:{0u,1u,54u})CHECK(fread(locals+72*k,64,1,f));
    const auto cam=field<PoseMatrix>(locals,0),gun=field<PoseMatrix>(locals,54*72);
    auto current=[&](){return PoseMul(PoseMul(gun,field<PoseMatrix>(locals,72)),PoseInv(cam));};
    before=std::max(before,std::fabs(current().a[14]-steadyIdle.a[14]));
    u8 saved[sizeof(locals)];memcpy(saved,locals,sizeof(saved));
    CHECK(publish()&&!model&&side_temporary.boneCount==1);
    CHECK(!memcmp(saved,locals,72)&&!memcmp(saved+136,locals+136,sizeof(locals)-136));
    const auto shown=current();
    after=std::max(after,std::fabs(shown.a[14]-steadyIdle.a[14]));
    peak=std::max(peak,PoseSqrt(PoseBaseline::separation2(shown,steadyIdle)));
    BoltAimRemember(skeleton,actor,display_scope.serial);DisplaySideRestore(skeleton);BoltAimCommit(skeleton,display_scope.serial);
    CHECK(!memcmp(saved,locals,sizeof(locals))&&s.elapsed==data[0]&&s.known);
   }
   fclose(f);CHECK(before>.05f&&after<.006f&&peak<.015f);
   FILE* result=nullptr;fopen_s(&result,"bolt.txt","w");CHECK(result);
   fprintf(result,"%u frames depth %.3f -> %.3f mm displacement %.3f mm",rows,before*1000,after*1000,peak*1000);fclose(result);
   field<unsigned short>(asset,0x3c)=2;field<float>(asset,8)=1;readBolt=false;
   for(u32 k:{0u,1u,54u})field<PoseMatrix>(locals,k*72)=id;
  }
  field<u32>(actor,8)=0;independent=false;s=original;
 }
 CHECK(!publish()&&!side_temporary.active);
 CHECK(DisplayLowerPublish(skeleton,locals,defs,PoseIdentity(),x(.05f)));
 finish();CHECK(s.known&&close(s.last.a[12],0));
 BoltAimBeforeSideSwitch(actor);targetX=.04f;now+=16;
 CHECK(publish()&&side_temporary.boneCount==1&&s.elapsed==0);
 CHECK(close(field<PoseMatrix>(locals,72).a[12],targetX*ActionInertia::ease(.2f)));
 finish();CHECK(!s.requested&&s.lastAt==now&&s.seam.duration>0);
 const float first=s.last.a[12];
 now+=16;targetX=.045f;CHECK(publish());
 CHECK(close(field<PoseMatrix>(locals,72).a[12],.005f+.04f*ActionInertia::ease(.4f)));
 finish(true);CHECK(s.lastAt==116&&close(s.last.a[12],first));
 now+=8;BoltAimBeforeSideSwitch(actor);targetX=0;
 CHECK(publish());CHECK(close(field<PoseMatrix>(locals,72).a[12],first*(1-ActionInertia::ease(.3f))));
 finish();
 now+=80;CHECK(publish());finish();CHECK(!s.seam.duration&&close(s.last.a[12],0));
 now+=7;BoltAimBeforeSideSwitch(actor);targetX=.18f;
 CHECK(publish());DisplaySideRestore(skeleton);finish();CHECK(s.lastAt!=now&&s.requested);
 now+=140;CHECK(publish());finish();CHECK(close(s.last.a[12],targetX));
 independent=true;now+=10;targetX=.025f;BoltAimBeforeSideSwitch(actor);
 CHECK(publish()&&model&&close(field<PoseMatrix>(locals,72).a[12],targetX));
 finish();CHECK(!s.seam.duration);
 valid=false;CHECK(!publish()&&!s.valid);
 // A missing native zoom_shift uses a different entry mechanism. Its
 // history must exclude the common SIDE transform and survive restoration.
 auto& cache=bolt_fallback_cache;
 cache.skeleton=skeleton;cache.pose=locals;cache.defs=defs;
 for(unsigned i=0;i<3;i++){
  ++display_scope.serial;now+=20;
  auto& root=field<PoseMatrix>(locals,72);root=x(.004f*i);
  u32 hash=RootBytesHash(locals,sizeof(locals));
  CHECK(DisplayLowerPublish(skeleton,locals,defs,root,x(.05f+.004f*i)));
  BoltFallbackRemember(skeleton,actor,0x1234,hash);
  DisplayLowerRestore(skeleton);
  if(i==2)root.a[13]=.25f;
  BoltFallbackCommit(skeleton,display_scope.serial);
  CHECK(close(bolt_fallback_shown.bone[0].a[12],i?.004f:0));
 }
 auto& receipt=bolt_fallback_receipt;
 BoltFallbackCopyEntry(receipt);
 CHECK(receipt.tangent.span==80);
 PoseMatrix joined=receipt.entry[0];
 CHECK(receipt.tangent.offset(joined,10)&&joined.a[12]>.004f&&joined.a[12]<.008f);
 CHECK(!receipt.tangent.offset(joined,80));
 bolt_fallback_shown.valid=0;
 CHECK(!s.valid);
 return 0;
}
extern "C" void CALLBACK Run(HWND,HINSTANCE,LPSTR,int){
 unsigned count=0;int result=verify(count);FILE* f=nullptr;
 if(!fopen_s(&f,"checks.txt","w")){fprintf(f,"%d %u",result,count);fclose(f);}
}
