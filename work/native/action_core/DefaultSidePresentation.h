#pragma once
#include "DefaultSideDirection.h"
#include "ParkedAds.h"
#include "PoseRotationBridge.h"
#include "DefaultSideRootFallback.h"
#include "PresentationClock.h"
// Native accepted instances keep their clocks/events. Only their pose samples
// are adapted to HIP motion; a single post-blend basis change establishes SIDE.
struct DefaultSideDebugData {volatile u32 sampled,bypassed,lowered,invalid,lastPhaseBits,fire,movement,retargeted,blocked;};
extern "C" DefaultSideDebugData DefaultSideDebug={0};
static volatile long default_side_sample_lock=0;
struct DefaultSideWeightBridge {volatile long active;void *snapshot,*source,*context;u32 thread;};
static DefaultSideWeightBridge default_side_weight_bridge={0};
// The native weight hook must keep seeing the real, linked instance while
// a shared-clip contribution is sampled using a private clip clock.
static struct {void* snapshot;void* instance;u32 thread;} mcx_shared_clip_sample={0};
// Camera-relative output of the last verified model and pose combination.
static constexpr u32 DefaultSidePoseHoldMs=90;
struct DefaultSideModelPose {
 void *actor,*weapon,*context,*renderer,*skeleton,*pose,*definition;
 u32 thread,generation,at,lod;
 bool full;
 PoseMatrix gunRelative;
};
static DefaultSideModelPose default_side_model_pose={};
struct DefaultSideSourceAnchor {PoseMatrix gun;u32 lod;bool valid;};
struct DefaultSidePassState {
 void *context,*skeleton,*pose;u32 thread,depth,ready,failed,generation,serial,bound,latched,owns,side,slide,mechanical;
 float phase,lowering,offset;
 bool nativeScope,separateScope,modelHandoff,mappedBase;
 DefaultSidePolicy::SourceBlend source;
 DefaultSideSourceAnchor anchor;
};
static DefaultSidePassState default_side_pass={0};
// Only a completed display may set the origin for a later direction change.
struct DefaultSideDisplayedSource {
 DefaultSidePolicy::SourceBlend blend;
 void* renderer;u32 generation,thread,at;
 float lowering,offset;
 bool full;
 DefaultSideSourceAnchor anchor;
};
static DefaultSideDisplayedSource default_side_source={};
static bool DefaultSidePreviousSource(u32 thread){
 return default_side_source.blend.ready&&default_side_source.generation==default_side.generation&&
        default_side_source.thread==thread&&default_side_source.renderer==field<void*>(default_side.weapon,0x38)&&
        clock_ms()-default_side_source.at<=DefaultSidePoseHoldMs;
}
static bool DefaultSideSavedModel(const DefaultSideModelPose& saved,void* skeleton,void* pose,u32 thread){
 return saved.actor==default_side.actor&&saved.weapon==default_side.weapon&&saved.context==default_side.contract.context&&
        saved.renderer==field<void*>(default_side.weapon,0x38)&&saved.skeleton==skeleton&&saved.pose==pose&&
        saved.definition==field<void*>(skeleton,8)&&saved.thread==thread&&saved.generation==default_side.generation&&
        clock_ms()-saved.at<=DefaultSidePoseHoldMs;
}
static void DefaultSideReentryAnchor(DefaultSidePassState& p,bool previous){
 p.anchor={};
 if(!previous||!p.source.correction||p.slide||p.mechanical||!default_side_source.full)return;
 const auto& old=default_side_source;
 void* renderer=old.renderer;
 if(!renderer||!SideZoomLodHasDisplayedFullModel(default_side.actor))return;
 const u32 lod=method<u32 (__thiscall*)(void*)>(renderer,0x7c)(renderer);
 if(old.anchor.valid&&old.anchor.lod==lod&&old.blend.target==p.source.target&&old.blend.pinned==p.source.pinned&&
    old.blend.splitModel==p.source.splitModel&&old.blend.from==p.source.from){
  p.anchor=old.anchor;return;
 }
 if(!p.source.pinned&&!old.anchor.valid&&!(p.source.splitModel&&p.phase>.5f&&p.phase<1))return;
 const auto& saved=default_side_model_pose;
 if(saved.full&&saved.lod==lod&&DefaultSideSavedModel(saved,p.skeleton,p.pose,p.thread))
  p.anchor={saved.gunRelative,lod,true};
}
static bool DefaultSideKeepsNativeScope(float phase,float target,bool separate){
 if(!separate)return false;
 // A native scope can arrive before an interrupted entry reaches the
 // middle. Keep it on an early frame or if the trip to SIDE was cancelled
 // before any complete model was acquired.
 return SideZoomLodUsesNativeMain(phase)||
  ((target==1||phase<.5f||(phase==.5f&&target!=.5f))&&SideZoomLodHasDisplayedScopeModel(default_side.actor));
}
static void DefaultSidePassBegin(void* context){
 u32 thread=DisplayPoseThread();if(default_side_pass.depth){if(default_side_pass.thread==thread){++default_side_pass.depth;default_side_pass.failed=1;}return;}
 // Other actors/weapons also run the global context-apply hook. They must
 // not erase a completed local sample receipt before its hierarchy consumes it.
 // Keep nested same-thread passes fail-closed above; their End still balances.
 if(context!=default_side.contract.context)return;
 default_side_pass.ready=default_side_pass.latched=0;
 if(!DefaultSideAdvance())return;
 void* skeleton=field<void*>(default_side.actor,0x288);
 void* pose=skeleton?field<void*>(skeleton,4):0;
 if(!pose)return;
 default_side_pass.context=context;default_side_pass.skeleton=skeleton;
 default_side_pass.pose=pose;default_side_pass.thread=thread;default_side_pass.depth=1;default_side_pass.failed=0;
 // One sample/retarget/lowering transaction must use one visual state. In
 // particular the final instance cannot retire SIDE before earlier HIP
 // snapshots have received their basis change in this very same pass.
 SlideSideAdvance();
 default_side_pass.generation=default_side.generation;default_side_pass.serial=default_side_pass.bound=0;
 default_side_pass.mechanical=DefaultSideMechanicalPresentation(context)?1:0;
 default_side_pass.slide=SlideSideDefaultOwns()?1:0;
 default_side_pass.owns=default_side.owns||default_side_pass.slide;
 default_side_pass.side=default_side.motion.side?1:0;
 const bool ordinary=default_side_pass.owns&&!default_side_pass.slide&&!default_side.presentationOnly;
 const bool pinHip=ordinary&&SideZoomLodUsesHipSource();
 const bool previous=DefaultSidePreviousSource(thread);
 default_side_pass.source=previous?default_side_source.blend:DefaultSidePolicy::SourceBlend{};
 auto& motion=default_side.motion;
 if(pinHip&&motion.target==.5f&&motion.phase>.5f&&
    !(previous&&default_side_source.full&&default_side_source.blend.phase>.5f)){
  // After a real return to the full model, the phase can still describe a
  // scoped frame. Resume its last compatible full pose, or start at HIP.
  const bool resume=previous&&default_side_source.full&&default_side_source.blend.phase<=.5f;
  motion.phase=resume?default_side_source.blend.phase:0;
  motion.lowering=resume?default_side_source.lowering:0;
  motion.offset=resume?default_side_source.offset:0;
  if(!resume)default_side_pass.source={};
  DefaultSidePolicy::Retarget(motion,.5f,1);
 }
 default_side_pass.phase=default_side_pass.slide?slide_side.motion.phase:default_side.motion.phase;
 default_side_pass.lowering=default_side_pass.slide?slide_side.motion.lowering:default_side.motion.lowering;
 default_side_pass.offset=default_side_pass.slide?slide_side.motion.offset:default_side.motion.offset;
 default_side_pass.separateScope=ordinary&&SideZoomLodHasSeparateScope();
 default_side_pass.nativeScope=DefaultSideKeepsNativeScope(default_side_pass.phase,motion.target,default_side_pass.separateScope);
 default_side_pass.modelHandoff=default_side_pass.separateScope&&!default_side_pass.nativeScope;
 default_side_pass.mappedBase=false;
 if(default_side_pass.slide)default_side_pass.source={};
 DefaultSidePolicy::SampleSourceBlend(default_side_pass.source,default_side_pass.phase,motion.target,pinHip,default_side_pass.separateScope);
 DefaultSideReentryAnchor(default_side_pass,previous);
 default_side_pass.latched=1;
}
static void DefaultSidePassEnd(){if(default_side_pass.depth&&default_side_pass.thread==DisplayPoseThread()&&!--default_side_pass.depth)default_side_pass.ready=1;}
static bool DefaultSidePassReady(void* skeleton,void* pose){
 bool ok=default_side_pass.ready&&!default_side_pass.failed&&default_side_pass.generation==default_side.generation&&default_side_pass.thread==DisplayPoseThread()&&default_side_pass.context==default_side.contract.context&&default_side_pass.skeleton==skeleton&&default_side_pass.pose==pose;
 if(ok&&DisplayPoseCanEvaluate()&&display_scope.skeleton==skeleton){
  if(default_side_pass.bound&&default_side_pass.serial!=display_scope.serial)ok=false;
  else {default_side_pass.serial=display_scope.serial;default_side_pass.bound=1;}
 }
 default_side_pass.ready=0;return ok;
}
static bool DefaultSideMechanicalBatchReady(void* skeleton,void* pose){return DefaultSidePassReady(skeleton,pose);}
// The latch is only a visual transaction, never gameplay intent/zoom or an
// animation clock. A new context pass replaces it; owner loss invalidates it.
static bool DefaultSideVisualLatched(){
 DefaultSidePassState& p=default_side_pass;
 if(!p.latched||p.thread!=DisplayPoseThread()||p.generation!=default_side.generation||!DefaultSideLive()||
    !DefaultSideVisualZoomReady()||p.context!=default_side.contract.context)return false;
 if(p.depth)return true;
 if(!DisplayPoseCanEvaluate()||display_scope.skeleton!=p.skeleton||field<void*>(p.skeleton,4)!=p.pose)return false;
 if(p.ready&&!p.bound){p.serial=display_scope.serial;p.bound=1;}
 return p.bound&&p.serial==display_scope.serial;
}
static bool DefaultSidePresentationAdvance(){return DefaultSideVisualLatched()?true:DefaultSideAdvance();}
static bool DefaultSidePresentationOwns(){return DefaultSideVisualLatched()?default_side_pass.owns!=0:DefaultSideVisualOwns();}
static float DefaultSidePresentationPhase(){return DefaultSideVisualLatched()?default_side_pass.phase:DefaultSideVisualPhase();}
static float DefaultSidePresentationLowering(){return DefaultSideVisualLatched()?default_side_pass.lowering:DefaultSideVisualLowering();}
static bool DefaultSidePresentationKeepsScope(){
 if(DefaultSideVisualLatched())return default_side_pass.nativeScope;
 return !SlideSideDefaultOwns()&&DefaultSideKeepsNativeScope(DefaultSideVisualPhase(),default_side.motion.target,SideZoomLodHasSeparateScope());
}
static bool DefaultSidePresentationSeparateScope(){
 return DefaultSideVisualLatched()?default_side_pass.separateScope:SideZoomLodHasSeparateScope();
}
static float DefaultSidePresentationOffset(){
 if(DefaultSideVisualLatched())return default_side_pass.offset;
 SlideSideAdvance();return SlideSideDefaultOwns()?slide_side.motion.offset:default_side.motion.offset;
}
static bool DefaultSideMember(void* context,void* instance){
 void* h=field<void*>(context,0x60);u32 n=field<u32>(context,0x64);if(!h||!n||n>256)return false;
 void* p=field<void*>(h,0);u32 matches=0;
 for(u32 i=0;i<n;i++){if(!p||p==h)return false;if(field<void*>(p,8)==instance)++matches;p=field<void*>(p,0);}
 return p==h&&matches==1;
}
static bool DefaultSidePoseActive(){return DefaultSideLive()&&DefaultSidePresentationOwns()&&DefaultSidePresentationPhase()>0&&!DefaultSidePresentationKeepsScope()&&(DefaultSidePresentationPhase()<1||(DefaultSideVisualLatched()?(default_side_pass.side||default_side_pass.slide):(default_side.motion.side||SlideSideDefaultOwns())));}
// Bind the sampler and the post-blend correction to the same source weight.
// A verified HIP entry already has a complete phase-driven visual path.
static float DefaultSideMappedWeight(){
 const bool latched=DefaultSideVisualLatched();
 if(default_side.presentationOnly||(latched?default_side_pass.mechanical!=0:DefaultSideMechanicalPresentation(default_side.contract.context)))return 1;
 if(latched){
  const auto& p=default_side_pass;
  // During reentry, blend in display space from the last proven gun pose.
  // The newly accepted native idle must not leak into the HIP trajectory.
  return DefaultSidePolicy::MappedSampleWeight(p.source,p.anchor.valid);
 }
 const float phase=DefaultSideVisualPhase();
 if(SlideSideDefaultOwns())return DefaultSidePolicy::PoseSourceWeight(phase,false);
 auto blend=DefaultSidePreviousSource(DisplayPoseThread())?default_side_source.blend:DefaultSidePolicy::SourceBlend{};
 DefaultSidePolicy::SampleSourceBlend(blend,phase,default_side.motion.target,SideZoomLodUsesHipSource(),SideZoomLodHasSeparateScope());
 return DefaultSidePolicy::MappedSampleWeight(blend,false);
}
static void* DefaultSideWeightSource(void* instance){
 if(instance&&instance==mcx_shared_clip_sample.snapshot&&mcx_shared_clip_sample.thread==DisplayPoseThread())return mcx_shared_clip_sample.instance;
 DefaultSideWeightBridge& b=default_side_weight_bridge;
 if(!b.active||instance!=b.snapshot||b.thread!=DisplayPoseThread())return instance;
 if(!DefaultSideLive()||b.context!=default_side.contract.context||!DefaultSideMember(b.context,b.source))return instance;
 return DefaultSidePairFor(default_side.contract,field<void*>(b.source,8))?b.source:instance;
}
// Keep one original contribution per compatible accepted instance. These
// helpers edit only the non-owning global pose queue, before per-bone mixing.
static bool DefaultSideQueueCount(void* skeleton,u32& count){
 u8* begin=field<u8*>(skeleton,0x3c);u8* end=field<u8*>(skeleton,0x40);u8* capacity=field<u8*>(skeleton,0x44);
 if(!begin){count=0;return !end&&!capacity;}
 u32 b=(u32)begin,e=(u32)end,c=(u32)capacity;
 if((b&3)||e<b||c<e||(e-b)%28)return false;
 count=(e-b)/28;return true;
}
static void* DefaultSideSingleAsset(void* bundle){
 if(!bundle||field<u32>(bundle,8)!=1)return 0;
 void* head=field<void*>(bundle,4);void* record=head?field<void*>(head,0):0;
 if(!record||record==head||field<void*>(record,0)!=head)return 0;
 return field<void*>(record,12);
}
// +0x24 is ignoreMotherOrientation bone index, NOT a boolean. Single
// sampling has an extra parent-chain path for that index which dual omits.
static bool DefaultSideQueueAssets(void* a,void* b,u32 bones){
 if(!a||!b||!field<u8>(a,0)||!field<u8>(b,0)||field<int>(a,0x24)!=-1||field<int>(b,0x24)!=-1)return false;
 u32 count=field<u32>(a,0x28);if(!count||count>256||field<u32>(b,0x28)!=count)return false;
 unsigned short* x=field<unsigned short*>(a,0x2c);unsigned short* y=field<unsigned short*>(b,0x2c);
 if(!x||!y)return false;
 for(u32 i=0;i<count;i++)if(x[i]!=y[i]||x[i]>=bones)return false;
 return true;
}
// The global vector is consumed only after the entire context Apply. No
// per-bone five-slot queue has been built while this function is running.
// Both original pose calls use unpartitioned multipliers, so an accepted
// pair preserves the native/N4-selected, clamped weight bits EXACTLY.
static bool DefaultSideTryQueuePair(void* skeleton,void* source,void* target,u32* nativeSnapshot,u32* mappedSnapshot,float mapped,float originalMultiplier){
 if(!(mapped>0&&mapped<1))return false;
 void* nativeAsset=DefaultSideSingleAsset(source);void* hipAsset=DefaultSideSingleAsset(target);
 if(!DefaultSideQueueAssets(nativeAsset,hipAsset,field<u32>(skeleton,0x14)))return false;
 u32 before=0,middle=0,after=0;if(!DefaultSideQueueCount(skeleton,before))return false;
 typedef void (__thiscall* Sample)(void*,void*);
 ((float*)nativeSnapshot)[9]=((float*)mappedSnapshot)[9]=originalMultiplier;
 default_side_weight_bridge.snapshot=nativeSnapshot;engine<Sample>(0x7fe200)(nativeSnapshot,skeleton);
 bool oneNative=DefaultSideQueueCount(skeleton,middle)&&middle==before+1;
 default_side_weight_bridge.snapshot=mappedSnapshot;engine<Sample>(0x7fe200)(mappedSnapshot,skeleton);
 bool valid=DefaultSideQueueCount(skeleton,after);
 if(valid&&oneNative&&after==before+2){
  u8* n=field<u8*>(skeleton,0x3c)+before*28;u8* h=n+28;float weight=field<float>(n,0);
  if(field<void*>(n,4)==nativeAsset&&field<void*>(h,4)==hipAsset&&
     !field<void*>(n,0x14)&&!field<void*>(h,0x14)&&field<float>(n,0x10)==1&&field<float>(h,0x10)==1&&
     weight>0&&weight<=1&&field<u32>(n,0)==field<u32>(h,0)){
   *(float*)(n+0xc)=mapped;*(void**)(n+0x14)=hipAsset;*(u32*)(n+0x18)=field<u32>(h,8);
   *(u8**)((u8*)skeleton+0x40)=h;return true;
  }
 }
 // The caller will retry the unchanged split path. These are non-owning POD
 // records; rewind only this instance's tail, retaining all prior contributions.
 if(!valid||after<before){default_side_pass.failed=1;return true;}
 *(u8**)((u8*)skeleton+0x40)=field<u8*>(skeleton,0x3c)+before*28;
 ((float*)nativeSnapshot)[9]=originalMultiplier*(1-mapped);((float*)mappedSnapshot)[9]=originalMultiplier*mapped;
 return false;
}

// B420 7FF586–7FF61A selects the forward and lateral tracks from the
// current context. Replay that selection on the borrowed pose only.
static bool DefaultSideDirectionalSnapshot(void* context,u32* snapshot){
 float forward=field<float>(context,0x14),lateral=field<float>(context,0x1c);
 constexpr float finiteLimit=3.4028234e38f;
 if(!(forward>=-finiteLimit&&forward<=finiteLimit&&lateral>=-finiteLimit&&lateral<=finiteLimit))return false;
 float magnitude=lateral<0?-lateral:lateral;
 ((float*)snapshot)[16]=(1.57079632679f-PoseAcos(magnitude))*.636619746685f;
 snapshot[17]=forward>=.01f?2:3;
 snapshot[18]=lateral<-.01f?1:0;
 return true;
}

struct DefaultSideIdleClock {
 void *context,*source,*target;
 u32 generation;
 float period,time;
};
static DefaultSideIdleClock default_side_idle_clock={};

static float DefaultSideIdleWrap(float time,float period){
 if(time<period)return time;
 const float wrapped=time-(int)(time/period)*period;
 return wrapped>=0&&wrapped<period?wrapped:0;
}
static float DefaultSideIdleSample(const DefaultSideContract& c,float nativeTime,float period){
 auto& idle=default_side_idle_clock;
 if(idle.context!=c.context||idle.source!=c.idle||idle.target!=c.hipIdle||
    idle.generation!=default_side.generation||idle.period!=period)
  idle={c.context,c.idle,c.hipIdle,default_side.generation,period,DefaultSideIdleWrap(nativeTime,period)};
 return idle.time;
}
// Advance once with the native context update. Its ADS instance loop can
// wrap or even return the same cursor after one whole cycle. Pose reads
// reuse this time, including both submissions of a split sample.
static void DefaultSideIdleTick(void* context,float delta){
 if(!context||context!=default_side.contract.context||!(delta>0&&delta<=60))return;
 if(_InterlockedCompareExchange(&default_side_sample_lock,1,0))return;
 auto& idle=default_side_idle_clock;
 const auto& c=default_side.contract;
 if(idle.context==context&&idle.generation==default_side.generation&&
    idle.source==c.idle&&idle.target==c.hipIdle){
  const auto& motion=default_side.motion;
  if(default_side.valid&&field<u32>(context,4)==c.pose&&
     ((default_side.owns&&motion.phase>0&&motion.phase<1)||SlideSideDefaultOwns()))
   idle.time=DefaultSideIdleWrap(idle.time+delta,idle.period);
  else idle.context=nullptr;
 }
 _InterlockedExchange(&default_side_sample_lock,0);
}

static bool DefaultSideApplyOwned(void* instance,void* output){
 if(default_side.presentationOnly||!DefaultSidePresentationAdvance()||!DefaultSidePoseActive()||GestureOwnsPresentation())return false;
 if(!DefaultSideGraphCurrent()||!DefaultSideVisualZoomReady())return false;
 const DefaultSideContract& c=default_side.contract;
 if(!DefaultSideMember(c.context,instance))return false;
 const DefaultSidePair* pair=DefaultSidePairFor(c,field<void*>(instance,8));if(!pair)return false;
 void* skeleton=field<void*>(default_side.actor,0x288);
 if(output!=skeleton||!RootSkeletonProfile(skeleton))return false;
 float a=field<float>(instance,0x28),b=field<float>(instance,0x24),d=field<float>(instance,0x20);
 if(!(a>=0&&a<=1.01f&&b>=0&&b<=1.01f&&d>=0&&d<=1.01f&&a*b*d>0))return false;
 void* source=field<void*>(instance,8);void* target=pair->target;void* head=target?field<void*>(target,4):0;
 u32 count=target?field<u32>(target,8):0;float from=field<float>(source,0x1c),to=target?field<float>(target,0x1c):0;
 if(!head||!count||count>16||!(from>.001f&&from<=60&&to>.001f&&to<=60))return false;
 float time=field<float>(instance,0x10);if(!(time>=-1&&time<=3600))return false;
 if(source==c.transition)time=0;
 else if(pair->role==SideBase&&source==c.idle&&target==c.hipIdle&&time>=0&&
         field<u8>(source,0x2b)&&field<u8>(target,0x2b)&&!field<u8>(source,0x29)&&!field<u8>(target,0x29))
  time=DefaultSideIdleSample(c,time,to);
 else {if(pair->role!=SideFire&&pair->role!=SideShift&&time>=0)time-=((int)(time/from))*from;time=time/from*to;}
 u32 snapshot[19];for(u32 k=0;k<19;k++)snapshot[k]=field<u32>(instance,k*4);
 snapshot[2]=(u32)target;((float*)snapshot)[4]=time;
 if(count==1){
  void* first=field<void*>(head,0);if(!first||first==head||field<void*>(first,0)!=head||!field<void*>(first,12))return false;
  snapshot[0]=(u32)first;snapshot[17]=snapshot[18]=0xffffffffu;((float*)snapshot)[12]=0;((u8*)snapshot)[0x18]=0;
 }else if(pair->role==SideMove&&SideMovementVisualPolicy::SingleToDirectional(field<u32>(source,8),count)){
  if(!DefaultSideDirectionalSnapshot(c.context,snapshot))return false;
 }else{
  int first=field<int>(instance,0x44),second=field<int>(instance,0x48);
  if(field<u32>(source,8)!=count||first<0||second<0||(u32)first>=count||(u32)second>=count)return false;
 }
 if(!DefaultSideLive())return false;
 typedef void (__thiscall* Sample)(void*,void*);
 float mapped=DefaultSideMappedWeight();
 u32 nativeSnapshot[19];for(u32 k=0;k<19;k++)nativeSnapshot[k]=field<u32>(instance,k*4);
 // 0x28 stays the native/N4 selected base weight. Split only the independent
 // 0x24 multiplier; real instances, clocks, event cursors and choices stay put.
 ((float*)nativeSnapshot)[9]*=1-mapped;((float*)snapshot)[9]*=mapped;
 default_side_weight_bridge.snapshot=snapshot;default_side_weight_bridge.source=instance;
 default_side_weight_bridge.context=c.context;default_side_weight_bridge.thread=DisplayPoseThread();
 _InterlockedExchange(&default_side_weight_bridge.active,1);
 const bool handoff=default_side_pass.modelHandoff&&default_side_pass.depth&&
                   default_side_pass.thread==DisplayPoseThread();
 bool mappedProof=false;
 if(!DefaultSideTryQueuePair(output,source,target,nativeSnapshot,snapshot,mapped,b)){
  if(mapped<1){default_side_weight_bridge.snapshot=nativeSnapshot;engine<Sample>(0x7fe200)(nativeSnapshot,output);}
  if(mapped>0){
   u32 before=0,after=0;
   const bool haveBefore=handoff&&DefaultSideQueueCount(output,before);
   default_side_weight_bridge.snapshot=snapshot;engine<Sample>(0x7fe200)(snapshot,output);
   if(handoff){
    mappedProof=haveBefore&&DefaultSideQueueCount(output,after)&&after>before;
    if(!mappedProof)default_side_pass.failed=1;
   }
  }
 }else mappedProof=handoff&&!default_side_pass.failed;
 if(mappedProof&&(pair->role==SideBase||pair->role==SideMove))default_side_pass.mappedBase=true;
 _InterlockedExchange(&default_side_weight_bridge.active,0);
 default_side_weight_bridge.snapshot=default_side_weight_bridge.source=default_side_weight_bridge.context=0;
 ++DefaultSideDebug.sampled;if(pair->role==SideFire)++DefaultSideDebug.fire;if(pair->role==SideMove)++DefaultSideDebug.movement;
 DefaultSideDebug.lastPhaseBits=*(u32*)&default_side.motion.phase;return true;
}
#include "WeaponFirePresentation.h"
#include "McxOpticPresentation.h"
#include "WeaponSteadyPresentation.h"
#include "McxSideBodyPresentation.h"
static bool McxApplySharedClip(void* instance,void* skeleton){
 if(!instance||display_scope.locked)return false;
 const auto& timing=mcx_shared_clip_timing;
 void* bundle=field<void*>(instance,8);
 if(!bundle)return false;
 const McxSharedClip* clip=0;
 for(const auto& shared:timing.clips)if(bundle==shared.retimed[0]||bundle==shared.retimed[1]){clip=&shared;break;}
 if(!clip)return false;
 const WeaponProfileRecord& profile=WeaponProfiles[WeaponProfileIdMcx];
 if(profile.status!=1||!profile.issued||!profile.validated||profile.factory!=timing.factory||profile.generation!=timing.generation)return false;
 void* actor=local_actor();void* weapon=actor?inspect_weapon(actor):0;void* ac=weapon?field<void*>(weapon,0x1a4):0;
 if(!actor||!LocalInfantryAccess::aliveAndControlled(actor)||field<u32>(actor,0x2b8)||field<void*>(actor,0x288)!=skeleton||
    !RootSkeletonProfile(skeleton)||!weapon||!field<u8>(weapon,0x1cc)||!ac||field<void*>(ac,0)!=engine<void*>(0x8f6ca0))return false;
 void* context=field<void*>(ac,4);
 if(!context||field<void*>(context,0x48)!=timing.factory||!DefaultSideMember(context,instance))return false;
 void* sourceRecord=McxSharedClipRecord(bundle);void* asset=sourceRecord?field<void*>(sourceRecord,0xc):0;
 if(!asset||field<void*>(instance,0)!=sourceRecord||asset!=clip->source||!WeaponFireAsset(asset)||field<float>(asset,8)!=clip->sourceLength||
    field<float>(bundle,0x1c)!=clip->length)return false;
 u32 before=0;if(!DefaultSideQueueCount(skeleton,before))return false;
 WeaponFirePose::View* view=WeaponFirePose::Acquire(skeleton);if(!view)return false;
 for(u32 i=0;i<20;i++)view->asset[i]=field<u32>(asset,i*4);
 typedef void (__thiscall* SetLength)(void*,float);
 engine<SetLength>(0x7fccf0)(view->asset,clip->length);
 ((float*)view->asset)[5]=-2.0f; // invalidate the sampler's cached time

 // B420 reads clip length before enqueueing a pose. Supply a synchronous
 // snapshot of the single-record bundle so the native gate and interpolation
 // see the original per-bundle source duration. The render queue borrows only the asset
 // view, which stays alive through the hierarchy alongside the other views.
 u32 instanceCopy[19],bundleCopy[12],head[4]={0},record[4]={0};
 for(u32 i=0;i<19;i++)instanceCopy[i]=field<u32>(instance,i*4);
 for(u32 i=0;i<12;i++)bundleCopy[i]=field<u32>(bundle,i*4);
 instanceCopy[0]=(u32)record;instanceCopy[2]=(u32)bundleCopy;bundleCopy[1]=(u32)head;
 head[0]=head[1]=(u32)record;
 record[0]=record[1]=(u32)head;record[2]=field<u32>(sourceRecord,8);record[3]=(u32)view->asset;
 mcx_shared_clip_sample.instance=instance;mcx_shared_clip_sample.thread=DisplayPoseThread();mcx_shared_clip_sample.snapshot=instanceCopy;
 typedef void (__thiscall* Original)(void*,void*);
 engine<Original>(0x7fe200)(instanceCopy,skeleton);
 mcx_shared_clip_sample.snapshot=0;
 u32 after=0;if(DefaultSideQueueCount(skeleton,after)&&after==before)WeaponFirePose::Cancel(view);
 return true;
}
static void DefaultSideSampleNative(void* instance,void* output){
 // A native MAIN pass intentionally leaves its accepted samples unmodified.
 if(!default_side.presentationOnly&&default_side_pass.depth&&default_side_pass.thread==DisplayPoseThread()&&
    DefaultSidePoseActive()&&DefaultSidePairFor(default_side.contract,field<void*>(instance,8))&&
    field<float>(instance,0x28)*field<float>(instance,0x24)*field<float>(instance,0x20)>0)default_side_pass.failed=1;
 ++DefaultSideDebug.bypassed;typedef void (__thiscall* Original)(void*,void*);engine<Original>(0x7fe200)(instance,output);
}
namespace SideFirePose {static bool apply(void*,void*);}
extern "C" void __fastcall DefaultSideInstanceApply(void* instance,void*,void* output){
 bool applied=false;
 if(!_InterlockedCompareExchange(&default_side_sample_lock,1,0)){
  const McxSideBody* body=McxSideBodyFor(instance,output);
  u32 before=0;bool patch=body&&DefaultSideQueueCount(output,before);
  applied=McxApplySharedClip(instance,output);
  if(!applied)applied=McxOpticApplyOwned(instance,output);
  if(!applied)applied=WeaponFireApplyOwned(instance,output);
  if(!applied)applied=WeaponSteadyApplyOwned(instance,output);
  if(!applied)applied=SideFirePose::apply(instance,output);
  if(!applied)applied=DefaultSideApplyOwned(instance,output);
  if(patch){
   if(!applied){DefaultSideSampleNative(instance,output);applied=true;}
   McxSideBodyApply(*body,output,before);
  }
  _InterlockedExchange(&default_side_sample_lock,0);
 }
 if(!applied)DefaultSideSampleNative(instance,output);
}
static bool DefaultSideEndpointHipBone(u32 bone,PoseMatrix& value);
static bool DefaultSideBasis();
static bool DefaultSideRawBone(u32 bone,float phase,PoseMatrix& value){
 if(default_side.contract.endpointReference){
  if(!(phase>=0&&phase<=1))return false;
  PoseMatrix hip,aim;
  if(!DefaultSideEndpointHipBone(bone,hip)||
     !RootReadAssetFrame(default_side.contract.animation,bone,0,&aim))return false;
  value=RootArmInterpolate(hip,aim,phase);return PoseRigid(value);
 }
 void* animation=default_side.contract.animation;u32 n=field<unsigned short>(animation,0x3c);
 if(!n||n>10000||!(phase>=0&&phase<=1))return false;
 float sample=phase*(n-1);u32 frame=(u32)(int)sample;
 if(!RootReadAssetFrame(animation,bone,frame,&value))return false;
 if(frame+1<n){PoseMatrix next;if(!RootReadAssetFrame(animation,bone,frame+1,&next))return false;value=RootArmInterpolate(value,next,sample-frame);}
 return true;
}
static bool DefaultSideAssetBone(u32 bone,float phase,PoseMatrix& value);
static bool DefaultSideAssetReference(float phase,PoseMatrix& reference){
 PoseMatrix camera,root,gun;
 if(!DefaultSideAssetBone(0,phase,camera)||!DefaultSideAssetBone(1,phase,root)||!DefaultSideAssetBone(54,phase,gun))return false;
 reference=PoseMul(PoseMul(gun,root),PoseInv(camera));return PoseRigid(reference);
}
#include "GripSpace.h"
// Some optics park the full mesh in ADS and use a shared to-zoom clip
// already pulled back from this weapon's actual HIP. Restore its missing
// origin, retaining the authored travel, roll and every child local.
struct DefaultSideBasisCache;
static bool DefaultSideWrist(const DefaultSideBasisCache&,PoseMatrix&);
struct SideOrigin {
 float delta[3],clearance,startDepth,travel;
 void measure(void* idle,const PoseMatrix& hip,const DefaultSideBasisCache* basis=nullptr){
  *this={};
  PoseMatrix camera,root,gun;
  if(!idle||!PoseRigid(hip)||!RootReadAssetFrame(idle,54,0,&gun)||
     !RootReadAssetFrame(idle,0,0,&camera)||!RootReadAssetFrame(idle,1,0,&root))return;
  const PoseMatrix base=PoseMul(root,PoseInv(camera));
  const auto held=ParkedAds::assess(idle,PoseMul(gun,base),base,default_side.contract.animation,true,54);
  if(!held.last)return;
  PoseMatrix start;
  if(!PoseBaseline::sample(default_side.contract.animation,0,camera,start))return;
  const float x=hip.a[12]-start.a[12],y=hip.a[13]-start.a[13],z=hip.a[14]-start.a[14];
  if(!(start.a[14]>0&&z>.01f&&z<.3f&&x*x+y*y<.0256f))return;
  // Only an independently verified endpoint and the actual HIP grip can
  // justify extra depth. A wrist behind the camera alone proves nothing.
  PoseMatrix wrist;
  if(held.matched&&basis&&DefaultSideWrist(*basis,wrist)&&wrist.a[14]>.05f&&wrist.a[14]<.45f&&
     DefaultSideRawBone(0,.5f,camera)&&DefaultSideRawBone(1,.5f,root)&&DefaultSideRawBone(54,.5f,gun)){
   const PoseMatrix mid=PoseMul(PoseMul(gun,root),PoseInv(camera));
   const PoseMatrix hand=PoseMul(PoseMul(wrist,PoseInv(hip)),mid);
   if(PoseRigid(mid)&&PoseRigid(hand)&&hand.a[14]<0&&mid.a[14]>0&&mid.a[14]<start.a[14]){
    // Keep a small, weapon-relative margin. Do not fine-tune a
    // previously corrected grip already clear of the camera.
    const float goal=wrist.a[14]<.12f?wrist.a[14]*.5f:.06f;
    const float need=goal-hand.a[14]-z;
    if(need>0&&(z<=.05f||hand.a[14]+z<.02f)){
     startDepth=start.a[14];travel=startDepth-mid.a[14];
     clearance=need<travel?need:travel;
    }
   }
  }
  if(z<=.05f&&clearance<=0)return;
  delta[0]=x;delta[1]=y;delta[2]=z;
 }
 void apply(PoseMatrix& root,const PoseMatrix& camera,float phase,const PoseMatrix* gun=nullptr)const{
  const float gain=phase<=.5f?1.f:RootSmooth(2.f-2.f*phase);
  // Scale only the authored withdrawal. A time-based ramp can push the
  // grip forward before the weapon starts moving toward the camera.
  float depth=delta[2]+clearance;
  if(clearance>0&&phase<.5f&&gun&&travel>0){
   const float z=PoseMul(PoseMul(*gun,root),PoseInv(camera)).a[14];
   const float t=(startDepth-z)/travel;
   depth=delta[2]+clearance*(t<0?0:t>1?1:t);
  }
  for(u32 j=0;j<3;j++)root.a[12+j]+=gain*(delta[0]*camera.a[j]+delta[1]*camera.a[4+j]+depth*camera.a[8+j]);
 }
};
struct DefaultSideBasisCache {SideOrigin origin,previousOrigin;void *definition,*idle,*hip,*aim,*context;GripSpace::Layout hipStorage,aimStorage;bool incompatible;float phase,morphValue,aimMorphValue;u32 hipValid,aimValid,generation,morphActive,morphAt,endpoint,gripPolicy;PresentationTime::State morphClock;u8 hipBone[70],aimBone[70],previousHipBone[70];PoseMatrix hipPose[70],aimPose[70],previousHipPose[70];};
static DefaultSideBasisCache default_side_basis={0};
static SideOrigin DefaultSideCurrentOrigin(){
 const auto& b=default_side_basis;
 SideOrigin out=b.origin;
 if(b.morphActive)for(u32 j=0;j<3;j++)
  out.delta[j]=b.previousOrigin.delta[j]+(out.delta[j]-b.previousOrigin.delta[j])*b.morphValue;
 if(b.morphActive){
  out.clearance=b.previousOrigin.clearance+(out.clearance-b.previousOrigin.clearance)*b.morphValue;
  if(!out.travel){out.travel=b.previousOrigin.travel;out.startDepth=b.previousOrigin.startDepth;}
 }
 return out;
}
static bool DefaultSideAssetBone(u32 bone,float phase,PoseMatrix& value){
 if(!DefaultSideRawBone(bone,phase,value))return false;
 if(bone!=1||phase>=1)return true;
 const auto& b=default_side_basis;
 if(!b.hipValid||b.endpoint||b.idle!=default_side.contract.idle||b.generation!=default_side.generation||b.context!=default_side.contract.context||
    b.aim!=default_side.contract.animation||b.hip!=default_side.contract.hipAnimation)return true;
 const auto origin=DefaultSideCurrentOrigin();
 if(origin.delta[2]>0){
  PoseMatrix camera,gun;if(!DefaultSideRawBone(0,phase,camera))return false;
  const bool depth=origin.clearance>0&&phase<.5f;
  if(depth&&!DefaultSideRawBone(54,phase,gun))return false;
  origin.apply(value,camera,phase,depth?&gun:nullptr);
  return PoseRigid(value);
 }
 return true;
}
static PoseMatrix default_side_pose_output[69];
static float DefaultSideHipMorph(){
 float elapsed=PresentationTime::Elapsed(default_side_basis.morphClock,clock_ms(),display_scope.serial,DisplayPoseCanEvaluate());
 float t=elapsed/(DefaultSideDuration()*1000.0f);if(t<0)t=0;if(t>1)t=1;return t*t*(3-2*t);
}
static PoseMatrix DefaultSideHipBone(u32 bone){
 DefaultSideBasisCache& b=default_side_basis;
 return b.morphActive&&b.previousHipBone[bone]&&b.hipBone[bone]?RootArmInterpolate(b.previousHipPose[bone],b.hipPose[bone],b.morphValue):b.hipPose[bone];
}
static bool DefaultSideEndpointHipBone(u32 bone,PoseMatrix& value){
 DefaultSideBasisCache& b=default_side_basis;
 if(bone<70&&b.endpoint&&b.hipValid&&b.context==default_side.contract.context&&b.generation==default_side.generation&&b.hip==default_side.contract.hipAnimation&&b.aim==default_side.contract.animation){
  if(!b.hipBone[bone])return false;value=DefaultSideHipBone(bone);return true;
 }
 return RootReadAssetFrame(default_side.contract.hipAnimation,bone,0,&value);
}
static bool DefaultSideWrist(const DefaultSideBasisCache& b,PoseMatrix& wrist){
 const u32 first=FirstPersonRig::Right;
 if(!b.definition)return false;
 const u32 mask=FirstPersonRig::armMask(b.definition,first);
 if(!mask)return false;
 wrist=PoseMul(b.hipPose[1],PoseInv(b.hipPose[0]));
 for(u32 i=0;i<FirstPersonRig::ArmSlots;i++)if(mask&(1u<<i)){
  if(!b.hipBone[first+i])return false;
  wrist=PoseMul(b.hipPose[first+i],wrist);
 }
 return PoseRigid(wrist);
}
static bool DefaultSideBasis(){
 if(!DefaultSideGraphCurrent()||!DefaultSideVisualZoomReady())return false;
 DefaultSideBasisCache& b=default_side_basis;
 // Sample the reference clock once. All bones and repeated consumers in one
 // hierarchy use this same value, including interruption of an older morph.
 b.morphValue=b.morphActive?DefaultSideHipMorph():1;
 if(!default_side.contract.hipAnimation||!default_side.contract.animation)return false;
 const auto hipStorage=GripSpace::layout(default_side.contract.hipAnimation);
 const auto aimStorage=GripSpace::layout(default_side.contract.animation);
 void* sk=default_side.actor?field<void*>(default_side.actor,0x288):nullptr;
 void* definition=sk&&field<u32>(sk,0x14)==FirstPersonRig::Bones?field<void*>(sk,8):nullptr;
 bool same=b.definition==definition&&b.idle==default_side.contract.idle&&b.context==default_side.contract.context&&b.generation==default_side.generation&&b.endpoint==default_side.contract.endpointReference&&
    (b.hip!=default_side.contract.hipAnimation||b.hipStorage==hipStorage)&&b.aimStorage==aimStorage;
 b.definition=definition;b.hipStorage=hipStorage;b.aimStorage=aimStorage;
 if(same&&b.hipValid&&b.hip!=default_side.contract.hipAnimation&&b.aim==default_side.contract.animation){
  for(u32 bone=0;bone<70;bone++){b.previousHipPose[bone]=DefaultSideHipBone(bone);b.previousHipBone[bone]=b.hipBone[bone];}
  b.previousOrigin=DefaultSideCurrentOrigin();
  b.morphAt=clock_ms();b.morphActive=1;b.morphValue=0;
  PresentationTime::Begin(b.morphClock,b.morphAt,display_scope.serial,DisplayPoseCanEvaluate());
 }else if(!same||b.aim!=default_side.contract.animation)b.morphActive=0;
 if(!same||b.hip!=default_side.contract.hipAnimation){b.idle=default_side.contract.idle;b.endpoint=default_side.contract.endpointReference;b.generation=default_side.generation;b.context=default_side.contract.context;b.hip=default_side.contract.hipAnimation;b.hipValid=b.aimValid=0;}
 if(b.aim!=default_side.contract.animation){b.aim=default_side.contract.animation;b.aimValid=0;}
 if(!b.hipValid||!b.aimValid)b.gripPolicy=0;
 if(!b.hipValid){for(u32 bone=0;bone<70;bone++)b.hipBone[bone]=RootReadAssetFrame(b.hip,bone,0,&b.hipPose[bone])?1:0;b.hipValid=1;}
 // Compare the actual destination, never an interpolated mid-transition
 // length. Cache this once per HIP/aim asset pair.
 if(!b.aimValid){
  b.origin={};
  if(!b.endpoint&&b.hipBone[0]&&b.hipBone[1]&&b.hipBone[54]){
   b.origin.measure(DefaultSideNativeAnimation(default_side.contract.idle),
      PoseMul(PoseMul(b.hipPose[54],b.hipPose[1]),PoseInv(b.hipPose[0])),
      &b);
  }
  b.incompatible=false;
  const u32 slots[]={4,7,30,33};
  const u32 frames=field<unsigned short>(b.aim,0x3c);
  for(u32 i:slots){
   PoseMatrix endpoint;
   if(!b.hipBone[i]||!frames||!RootReadAssetFrame(b.aim,i,b.endpoint?0:frames-1,&endpoint)||
      GripSpace::conflict(b.hipPose[i],endpoint)){b.incompatible=true;break;}
  }
 }
 // Numerator, denominator and all bones share one HIP-morph snapshot.
 // Cache the sampled value, not merely "morph active": repeated consumers
 // in one hierarchy reuse it, while a fixed SIDE phase still refreshes on
 // every changed morph value, including its final frame. These are private
 // integer-frame references, not the engine's shared time/loop sampler cache.
 if(!b.morphActive)b.morphValue=1;
 float phase=DefaultSidePresentationPhase();
 if(!b.aimValid||b.phase!=phase||((b.endpoint||b.origin.delta[2]>0||b.previousOrigin.delta[2]>0)&&b.aimMorphValue!=b.morphValue)){
  for(u32 bone=0;bone<70;bone++)b.aimBone[bone]=DefaultSideRawBone(bone,phase,b.aimPose[bone])?1:0;
  if(phase<1&&b.aimBone[0]&&b.aimBone[1]&&b.aimBone[54]){
   const auto origin=DefaultSideCurrentOrigin();
   if(origin.delta[2]>0){
    origin.apply(b.aimPose[1],b.aimPose[0],phase,&b.aimPose[54]);
    if(!PoseRigid(b.aimPose[1]))b.aimBone[1]=0;
   }
  }
  b.phase=phase;b.aimMorphValue=b.morphValue;b.aimValid=1;
 }
 if(b.morphActive&&b.morphValue>=1)b.morphActive=0;
 if(!b.hipBone[0]||!b.hipBone[1]||!b.hipBone[54]||!b.aimBone[0]||!b.aimBone[1]||!b.aimBone[54])return false;
 return true;
}
// Used only after a successful DefaultSideBasis in this display pass.
static bool DefaultSideCachedBone(u32 bone,PoseMatrix& value){
 if(bone>=70||!default_side_basis.aimBone[bone])return false;
 value=default_side_basis.aimPose[bone];return true;
}
static bool DefaultSideReference(void* context,PoseMatrix* output){
 if(!output||!DefaultSidePresentationAdvance()||!DefaultSidePresentationOwns()||context!=default_side.contract.context||
    DefaultSidePresentationKeepsScope()||!DefaultSideBasis())return false;
 const auto& a=default_side_basis.aimPose;
 *output=PoseMul(PoseMul(a[54],a[1]),PoseInv(a[0]));
 return PoseRigid(*output);
}
#include "DefaultSideFirePose.h"
static bool DefaultSideHipReference(void* context,PoseMatrix* output){
 if(!output||!DefaultSideLive()||context!=default_side.contract.context||!DefaultSideBasis())return false;
 PoseMatrix camera=DefaultSideHipBone(0),root=DefaultSideHipBone(1),gun=DefaultSideHipBone(54);
 *output=PoseMul(PoseMul(gun,root),PoseInv(camera));return PoseRigid(*output);
}
// Use the mounted native sample's clock. A scope weapon can move its gun
// between the end of tozoom and the first frame of its ADS idle.
static bool DefaultSideActiveAimReference(PoseMatrix& reference){
 const DefaultSideContract& c=default_side.contract;
 const auto list=PlaybackInstanceList::Read(c.context);
 if(!list.head||list.count>128)return false;
 void* node=field<void*>(list.head,0);
 void* selected=nullptr;
 float largest=0;
 for(u32 i=0;i<list.count;++i){
  if(!node||node==list.head)return false;
  void* instance=field<void*>(node,8);node=field<void*>(node,0);
  if(!instance)return false;
  void* bundle=field<void*>(instance,8);
  if(!bundle||(bundle!=c.idle&&bundle!=c.transition))continue;
  const float weight=field<float>(instance,0x28)*field<float>(instance,0x24)*field<float>(instance,0x20);
  if(weight>largest&&weight<=1.04f){largest=weight;selected=instance;}
 }
 if(node!=list.head||!selected)return false;
 void* bundle=field<void*>(selected,8);
 void* animation=DefaultSideNativeAnimation(bundle);
 if(!animation||field<u8>(bundle,0x29))return false;
 const float length=field<float>(animation,8);
 void* record=field<void*>(field<void*>(bundle,4),0);
 float time=field<float>(selected,0x10)-field<float>(record,8);
 const u32 frames=field<unsigned short>(animation,0x3c);
 if(!(length>.001f&&length<=60&&time>=0&&time<=3600)||!frames||frames>10000)return false;
 if(field<u8>(bundle,0x2b))time-=static_cast<int>(time/length)*length;
 if(time<0)return false;
 float sample=(time>length?1:time/length)*(frames-1);
 const u32 frame=static_cast<u32>(static_cast<int>(sample));
 const u32 ids[]={0,1,54};
 PoseMatrix bones[3];
 for(u32 i=0;i<3;++i){
  if(!RootReadAssetFrame(animation,ids[i],frame,&bones[i]))return false;
  if(frame+1<frames){
   PoseMatrix next;
   if(!RootReadAssetFrame(animation,ids[i],frame+1,&next))return false;
   bones[i]=RootArmInterpolate(bones[i],next,sample-frame);
  }
 }
 reference=PoseMul(PoseMul(bones[2],bones[1]),PoseInv(bones[0]));
 return PoseRigid(reference);
}
static bool DefaultSideNativeMoveTracks(void* bundle,void* instance){
 void* head=field<void*>(bundle,4);const u32 count=field<u32>(bundle,8);
 const float elapsed=field<float>(instance,0x10);
 if(!head||!count||count>16||field<u8>(bundle,0x29)||!(elapsed>=0&&elapsed<=3600))return false;
 const int first=field<int>(instance,0x44),second=field<int>(instance,0x48);
 void* current=first<0?field<void*>(instance,0):0;
 const float blend=field<float>(instance,0x40);
 if(first>=0&&((u32)first>=count||second<0||(u32)second>=count||!(blend>=0&&blend<=1)))return false;
 void* node=field<void*>(head,0);bool selected=false;
 for(u32 i=0;i<count;++i){
  if(!node||node==head)return false;
  const bool active=first<0?node==current:((int)i==first||(int)i==second);
  if(active){
   void* asset=field<void*>(node,12);PoseMatrix sample;
   if(!asset||!RootReadAssetFrame(asset,0,0,&sample)||!RootReadAssetFrame(asset,1,0,&sample)||
      !RootReadAssetFrame(asset,54,0,&sample))return false;
   if(first<0){
    const float start=field<float>(node,8),length=field<float>(asset,8),time=elapsed-start;
    if(!(length>.001f&&length<=60&&time>=0&&time<=3600)||
       (time>length&&!field<u8>(asset,1)&&!field<u8>(bundle,0x2d)))return false;
   }
   selected=true;
  }
  node=field<void*>(node,0);
 }
 return node==head&&selected;
}
// A current ADS movement sample plus the native bone locals can authorize a
// model return. That sample is not an idle reference for the Root1 fallback.
static bool DefaultSideNativeMainReady(void* skeleton){
 PoseMatrix reference;
 if(DefaultSideActiveAimReference(reference))return true;
 const auto& pass=default_side_pass;
 if(!skeleton||!DefaultSideGraphCurrent()||!DefaultSideVisualLatched()||pass.depth||pass.failed||
    pass.skeleton!=skeleton||root_temporary.active||side_temporary.active||lower_temporary.active)return false;
 u8* pose=field<u8*>(skeleton,4);if(!pose)return false;
 const u32 bones[]={0,1,54};
 for(u32 bone:bones){
  PoseMatrix raw;for(u32 i=0;i<16;++i)raw.a[i]=field<float>(pose,bone*72+i*4);
  if(!PoseRigid(raw))return false;
 }
 const auto& c=default_side.contract;
 const auto list=PlaybackInstanceList::Read(c.context);
 if(!list.head||list.count>128)return false;
 void* node=field<void*>(list.head,0);
 for(u32 i=0;i<list.count;++i){
  if(!node||node==list.head)return false;
  void* instance=field<void*>(node,8);node=field<void*>(node,0);
  if(!instance)return false;
  void* bundle=field<void*>(instance,8);
  const auto* pair=DefaultSidePairFor(c,bundle);if(!pair||pair->role!=SideMove)continue;
  const float weight=field<float>(instance,0x28)*field<float>(instance,0x24)*field<float>(instance,0x20);
  void* actual=0;
  if(!(weight>0&&weight<=1.04f)||!RootPlayedMember(c.context,bundle,instance,actual))continue;
  for(u32 j=0;j<c.nodeCount;++j)
   if(c.nodes[j]==actual&&DefaultSideNativeMoveTracks(bundle,instance))return true;
 }
 return false;
}
// Change only the sampled pose baseline; preserve its current action delta.
// The caller supplies the same mixed baseline used by the source weights.
static PoseMatrix DefaultSideChangeBasis(const PoseMatrix& raw,const PoseMatrix& hip,const PoseMatrix& aim){return PoseMul(PoseMul(raw,PoseInv(hip)),aim);}
// Remember the displayed gun even when an empty attachment slot prevents
// carrying the complete mechanical pose. Both use the same visual clock.
struct DefaultSideTailState {
 void *actor,*weapon,*context,*skeleton,*pose,*defs;
 void* sightAnimation;
 u32 thread,generation,sampledAt,sampledSerial,at,serial,fullSerial;
 bool valid,exiting,full,coreOnly,hasSightLine;
 float blend;
 PresentationTime::State clock;
 PoseMatrix gunRelative,localSightLine,shown[69];
 PoseArc wrists[2];
};
static DefaultSideTailState default_side_tail={0};
static bool DefaultSideTailLive(void* skeleton,void* pose){
 DefaultSideTailState& t=default_side_tail;
 return t.valid&&t.generation==default_side.generation&&t.thread==DisplayPoseThread()&&DefaultSideLive()&&
  default_side.owns&&!default_side.presentationOnly&&default_side.motion.side&&DefaultSideVisualZoomReady()&&
  t.actor==default_side.actor&&t.weapon==default_side.weapon&&t.context==default_side.contract.context&&
  t.skeleton==skeleton&&t.pose==pose&&t.defs==field<void*>(skeleton,8);
}
static bool DefaultSideTailOwns(void* skeleton,void* pose){
 const auto& t=default_side_tail;
 return t.exiting&&t.serial==display_scope.serial&&DefaultSideTailLive(skeleton,pose)&&
  !DefaultSideMechanicalPresentation(default_side.contract.context);
}
static void DefaultSideTailBegin(void* skeleton,void* actor,u32 caller){
 auto& t=default_side_tail;
 if(!t.valid||!skeleton||!DisplayPoseCanEvaluate()||display_scope.skeleton!=skeleton||caller!=(u32)RootHierarchyReturnAddress||
    !actor||actor!=t.actor)return;
 if(!DefaultSideTailLive(skeleton,field<void*>(skeleton,4))||!DefaultSidePoseActive()||DefaultSideMappedWeight()<=0||
    GestureOwnsPresentation()||GenericHolsterDisplayOwns(actor,t.weapon)){
  t.valid=false;return;
 }
 if(DefaultSideMechanicalPresentation(t.context)){if(t.exiting)t.valid=false;return;}
 const u32 now=clock_ms(),duration=RootReloadBlendMs();
 if(!t.exiting){
  if(now-t.sampledAt>duration){t.valid=false;return;}
  t.wrists[0]=t.wrists[1]={};
  t.exiting=true;t.at=now;PresentationTime::Begin(t.clock,now,display_scope.serial,true);
 }
 const float progress=PresentationTime::Elapsed(t.clock,now,display_scope.serial,true)/(float)duration;
 if(progress>=1.f||now-t.at>duration+1000u){t.valid=false;return;}
 t.blend=RootSmooth(progress);t.serial=display_scope.serial;
}
static void DefaultSideTailRemember(void* skeleton,void* actor,u32 caller,bool boltPublished){
 DefaultSideTailState& t=default_side_tail;
 if(!DefaultSideCanonical()||!default_side.owns||!default_side.motion.side){t.valid=false;return;}
 if(!DisplayPoseCanEvaluate()||display_scope.skeleton!=skeleton||caller!=(u32)RootHierarchyReturnAddress||
    actor!=default_side.actor||!RootSkeletonProfile(skeleton)||GestureOwnsPresentation())return;
 u8* pose=field<u8*>(skeleton,4);void* defs=field<void*>(skeleton,8);const u32 thread=DisplayPoseThread();
 if(!DefaultSideVisualZoomReady()||!DefaultSideMechanicalPresentation(default_side.contract.context))return;
 const bool wroteRoot=root_temporary.active&&root_temporary.thread==thread&&root_temporary.skeleton==skeleton&&
  root_temporary.pose==pose&&root_temporary.definition==defs;
 const bool wroteBolt=boltPublished&&side_temporary.active&&side_temporary.firstBone==1&&
  (side_temporary.boneCount==1||side_temporary.boneCount==69||side_temporary.boneCount==FirstPersonRig::Equipment)&&
  side_temporary.thread==thread&&side_temporary.skeleton==skeleton&&side_temporary.pose==pose&&side_temporary.definition==defs;
 if(!wroteRoot&&!wroteBolt)return;
 PoseMatrix camera,root,gun;
 for(u32 j=0;j<16;j++){
  camera.a[j]=field<float>(pose,j*4);root.a[j]=field<float>(pose,72+j*4);gun.a[j]=field<float>(pose,54*72+j*4);
 }
 if(!PoseRigid(camera)||!PoseRigid(root)||!PoseRigid(gun))return;
 const PoseMatrix invCamera=PoseInv(camera);
 const PoseMatrix gunRelative=PoseMul(PoseMul(gun,root),invCamera);
 if(!PoseRigid(gunRelative))return;
 if(!DefaultSideTailLive(skeleton,pose)||t.sightAnimation!=default_side.contract.animation)t.hasSightLine=false;
 t.gunRelative=gunRelative;t.full=true;t.coreOnly=false;
 for(u32 bone=1;bone<70;bone++){
  PoseMatrix raw;for(u32 j=0;j<16;j++)raw.a[j]=field<float>(pose,bone*72+j*4);
  if(!PoseRigid(raw)){t.coreOnly=bone>FirstPersonRig::Equipment;t.full=t.coreOnly;break;}
  t.shown[bone-1]=bone==1?PoseMul(raw,invCamera):raw;
 }
 t.actor=actor;t.weapon=default_side.weapon;t.context=default_side.contract.context;t.skeleton=skeleton;t.pose=pose;t.defs=defs;
 t.thread=thread;t.generation=default_side.generation;t.sampledAt=clock_ms();t.sampledSerial=display_scope.serial;
 t.serial=t.fullSerial=0;t.exiting=false;t.valid=true;
}
static void DefaultSideTailRefreshRootCache(void* skeleton,void* actor,const PoseMatrix& gunRelative){
 if(root_cache.actor!=actor||root_cache.weapon!=default_side.weapon||root_cache.context!=default_side.contract.context||
    root_cache.skeleton!=skeleton||root_cache.pose!=field<void*>(skeleton,4)||root_cache.definition!=field<void*>(skeleton,8))return;
 root_cache.lastShown=gunRelative;root_cache.lastShownAt=clock_ms();root_cache.hasLastShown=1;root_cache.hasLastAdsShown=0;
 root_cache.hasLastShownAim=false;
}
// Do not guess the base of a live action. An empty list permits a cached
// HIP reference; known fire instances keep their own current locals.
static bool DefaultSideUnmappedBase(const DefaultSideContract& c,bool& empty){
 const auto list=PlaybackInstanceList::Read(c.context);
 if(!list.head||list.count>8||!(field<u32>(c.context,8)&4))return false;
 void* node=field<void*>(list.head,0);
 for(u32 i=0;i<list.count;++i){
  if(!node||node==list.head)return false;
  void* instance=field<void*>(node,8);if(!instance)return false;
  void* trigger=field<void*>(instance,12);void* bundle=field<void*>(instance,8);
  if(!WeaponNativeFireOwns(c.hipFire,trigger,bundle)&&!WeaponNativeFireOwns(c.adsFire,trigger,bundle))return false;
  node=field<void*>(node,0);
 }
 if(node!=list.head)return false;
 empty=!list.count;
 return true;
}
// A HIP clip can deliberately park an arm outside the view and animate
// it back during zoom. Keep that authored motion instead of freezing it.
static bool DefaultSideCheckGrip(u32 left,u32 right){
 const auto& b=default_side_basis;
 PoseMatrix camera,root,gun;
 if(!DefaultSideAssetBone(0,.5f,camera)||!DefaultSideAssetBone(1,.5f,root)||
    !DefaultSideAssetBone(54,.5f,gun))return false;
 const PoseMatrix basis=PoseMul(PoseInv(b.hipPose[54]),PoseMul(PoseMul(gun,root),PoseInv(camera)));
 if(!PoseRigid(basis))return false;
 for(u32 side=0;side<2;++side){
  const u32 first=side?FirstPersonRig::Right:FirstPersonRig::Left;
  const u32 mask=side?right:left;
  for(u32 j=0;j<FirstPersonRig::ArmSlots;++j)
   if((mask&(1u<<j))&&!b.hipBone[first+j])return false;
  const auto& collar=b.hipPose[first];
  const float x=collar.a[12],y=collar.a[13],z=collar.a[14];
  if(!(x*x+y*y+z*z<1.f))return false;
  // Screen the collar and shoulder against the central view at the fixed
  // SIDE midpoint. Never switch policies on a walk cycle or firing frame.
  PoseMatrix joint=PoseMul(collar,basis);
  for(u32 i=0;i<2;++i){
   if(i)joint=PoseMul(b.hipPose[first+1],joint);
   const float dx=joint.a[12],dy=joint.a[13],dz=joint.a[14];
   if(dz>0&&dx*dx+dy*dy<.06f*.06f+.36f*dz*dz)return false;
  }
 }
 return true;
}
static bool DefaultSideGripAvailable(void* definition){
 const u32 left=FirstPersonRig::armMask(definition,FirstPersonRig::Left);
 const u32 right=FirstPersonRig::armMask(definition,FirstPersonRig::Right);
 if(!left||!right)return false;
 const u32 shape=(left<<8)|(right<<2);
 auto& policy=default_side_basis.gripPolicy;
 if((policy&~3u)!=shape)policy=shape|(DefaultSideCheckGrip(left,right)?1u:2u);
 return (policy&3u)==1;
}
// Only the wrists can carry a changing rotation branch across this handoff.
// The source remains the same displayed mechanical pose until the tail ends.
static PoseMatrix DefaultSideTailBlend(const PoseMatrix& from,const PoseMatrix& to,float t,u32 bone,PoseArc* arcs){
 if(bone==FirstPersonRig::Left+FirstPersonRig::Wrist||bone==FirstPersonRig::Right+FirstPersonRig::Wrist){
  PoseArc& arc=arcs[bone>=FirstPersonRig::Right?1:0];
  PoseMatrix shown;
  if(PoseRotationBridge(from,to,t,arc.rotation,arc.valid,shown))return shown;
  arc.valid=0;
 }
 return RootArmInterpolate(from,to,t);
}
static bool DefaultSideRetarget(void* skeleton,void* actor,u32 caller){
 if(!DisplayPoseCanEvaluate()||display_scope.skeleton!=skeleton||caller!=(u32)RootHierarchyReturnAddress||
  DefaultSideMechanicalPresentation(default_side.contract.context)||!DefaultSidePresentationAdvance()||!DefaultSidePoseActive()||actor!=default_side.actor||field<void*>(actor,0x288)!=skeleton||
  !RootSkeletonProfile(skeleton)||GestureOwnsPresentation())return false;
 if(!DefaultSideGraphCurrent()||!DefaultSideVisualZoomReady())return false;
 u8* pose=field<u8*>(skeleton,4);
 const auto& contract=default_side.contract;
 const bool ordinary=!default_side.presentationOnly&&!SlideSideDefaultOwns();
 const bool detached=ordinary&&contract.detachedIdle&&default_side.motion.side;
 const bool generic=ordinary&&contract.genericGrip;
 bool empty=false;
 if(!DefaultSidePassReady(skeleton,pose)) {++DefaultSideDebug.blocked;return false;}
 if(default_side_pass.modelHandoff&&!default_side_pass.mappedBase&&
     !((detached||generic)&&default_side.motion.side&&default_side.motion.target==.5f&&
      !GenericHolsterDisplayOwns(actor,default_side.weapon)&&DefaultSideUnmappedBase(contract,empty)&&
      (detached||(empty&&SideZoomLodHasDisplayedFullModel(actor)&&default_side_pass.phase==.5f)))){
  ++DefaultSideDebug.blocked;return false;
 }
 u32 rawHash=RootBytesHash(pose,70*72);
 if(!DefaultSideBasis()){++DefaultSideDebug.blocked;return false;}
 PoseMatrix camera;for(u32 j=0;j<16;j++)camera.a[j]=*(float*)(pose+j*4);if(!PoseRigid(camera))return false;
 float mapped=DefaultSideMappedWeight();bool main=DefaultSidePresentationPhase()>.5f;PoseMatrix mainCamera;
 if(main&&mapped<1&&!DefaultSideAssetBone(0,1,mainCamera))return false;
 const bool rigidGrip=detached||(generic&&!contract.endpointReference&&DefaultSideGripAvailable(field<void*>(skeleton,8)));
 const bool rootOnly=default_side_basis.incompatible||GripSpace::shortChain(field<void*>(skeleton,8));
 const bool keepNativeGrip=rootOnly||rigidGrip||contract.endpointReference!=0;
 if(empty&&(!rigidGrip||!default_side_basis.hipBone[7]||!default_side_basis.hipBone[33]))return false;
 const float previewWeight=default_side.presentationOnly?DefaultSidePresentationLowering():1.f;
 auto& tail=default_side_tail;
 const bool blendTail=tail.full&&DefaultSideTailOwns(skeleton,pose);
 PoseArc arcs[2];
 if(blendTail){arcs[0]=tail.wrists[0];arcs[1]=tail.wrists[1];}
 PoseMatrix nativeGun={};
 GunParts::Basis parts;
 u32 lastBone=rootOnly||(blendTail&&tail.coreOnly)?FirstPersonRig::Equipment:69;
 for(u32 bone=1;bone<=lastBone;bone++){
  if(rootOnly&&bone!=1&&bone!=54)continue;
  PoseMatrix raw;for(u32 j=0;j<16;j++)raw.a[j]=*(float*)(pose+bone*72+j*4);
  if(!PoseRigid(raw)){
   // Optional mesh tracks may be undefined after fire. The rigid transform
   // only needs the arm chains and mesh1. Leave all attachments untouched.
   if((!rigidGrip&&!blendTail)||bone<=FirstPersonRig::Equipment)return false;
   lastBone=FirstPersonRig::Equipment;
   break;
  }
  // Empty queues can retain the final reload locals indefinitely.
  if(empty&&default_side_basis.hipBone[bone]){
   raw=DefaultSideHipBone(bone);
   if(bone==1)raw=PoseMul(PoseMul(raw,PoseInv(DefaultSideHipBone(0))),camera);
  }
  PoseMatrix& output=default_side_pose_output[bone-1];
  output=raw;
  if(keepNativeGrip&&bone!=1&&bone!=54)continue;
  if(bone>54){
   const auto relative=parts.local(raw);
   output=relative;
   if(default_side_basis.hipBone[bone]&&default_side_basis.aimBone[bone]){
    PoseMatrix base=DefaultSideHipBone(bone);
    PoseMatrix endpoint;
    if(!main||mapped>=1)output=parts.transfer(relative,base,default_side_basis.aimPose[bone]);
    else if(DefaultSideAssetBone(bone,1,endpoint))
     output=parts.transfer(relative,RootArmInterpolate(endpoint,base,mapped),default_side_basis.aimPose[bone]);
    if(!main&&mapped<1)output=RootArmInterpolate(relative,output,mapped);
    if(default_side.presentationOnly)output=RootArmInterpolate(relative,output,previewWeight);
   }
   if(blendTail){
    const auto from=PoseMul(tail.shown[bone-1],PoseInv(tail.shown[53]));
    output=RootArmInterpolate(from,output,tail.blend);
   }
   output=PoseMul(output,default_side_pose_output[53]);
   if(!PoseRigid(output))return false;
   continue;
  }
  if(bone==54)nativeGun=raw;
  if(default_side_basis.hipBone[bone]&&default_side_basis.aimBone[bone]){
   if(bone==1){
    PoseMatrix hip=PoseMul(DefaultSideHipBone(1),PoseInv(DefaultSideHipBone(0)));
    PoseMatrix aim=PoseMul(default_side_basis.aimPose[1],PoseInv(default_side_basis.aimPose[0]));
    if(main&&mapped<1){PoseMatrix endpoint;if(!DefaultSideAssetBone(1,1,endpoint))return false;hip=RootArmInterpolate(PoseMul(endpoint,PoseInv(mainCamera)),hip,mapped);}
    output=PoseMul(DefaultSideChangeBasis(PoseMul(raw,PoseInv(camera)),hip,aim),camera);
   }else {
    PoseMatrix base=DefaultSideHipBone(bone);
    if(main&&mapped<1){PoseMatrix endpoint;if(!DefaultSideAssetBone(bone,1,endpoint))return false;base=RootArmInterpolate(endpoint,base,mapped);}
    if(bone==54)parts.bind(raw,base,default_side_basis.aimPose[54]);
    output=DefaultSideChangeBasis(raw,base,default_side_basis.aimPose[bone]);
   }
   // Retire correction with the mapped source during the native reverse blend.
   if(!main&&mapped<1)output=RootArmInterpolate(raw,output,mapped);
  }
  if(default_side.presentationOnly)output=RootArmInterpolate(raw,output,previewWeight);
  if(blendTail&&(!rigidGrip||rootOnly)){
   PoseMatrix from=bone==1?PoseMul(tail.shown[0],camera):tail.shown[bone-1];
   output=DefaultSideTailBlend(from,output,tail.blend,bone,arcs);
  }
 }
 if(keepNativeGrip){
  // Move the hierarchy to the endpoint-derived gun target. Retain the native
  // child locals so the grip and equipment animation travel with the gun.
  PoseMatrix& root=default_side_pose_output[0];
  PoseMatrix& gun=default_side_pose_output[53];
  if(rootOnly){
   if(!GripSpace::follow(field<PoseMatrix>(pose,54*72),gun,root))return false;
   lastBone=1;
  }else root=PoseMul(PoseInv(nativeGun),PoseMul(gun,root));
  gun=nativeGun;
  if(!rootOnly&&rigidGrip&&blendTail){
   for(u32 i=0;i<lastBone;++i){
    if(i>53){
     const auto from=PoseMul(tail.shown[i],PoseInv(tail.shown[53]));
     const auto to=PoseMul(default_side_pose_output[i],PoseInv(nativeGun));
     default_side_pose_output[i]=PoseMul(RootArmInterpolate(from,to,tail.blend),gun);
     continue;
    }
    PoseMatrix from=i?tail.shown[i]:PoseMul(tail.shown[0],camera);
    default_side_pose_output[i]=DefaultSideTailBlend(from,default_side_pose_output[i],tail.blend,i+1,arcs);
   }
  }
 }
 if(!GripSpace::guard(pose,camera,default_side_pose_output,lastBone))return false;
 if(DefaultSideLive()&&DisplayLocalsPublish(skeleton,pose,field<void*>(skeleton,8),rawHash,1,lastBone,default_side_pose_output)){
  if(blendTail){
   tail.fullSerial=display_scope.serial;
   // A root-only fallback never published the proposed wrist rotation.
   if(lastBone==1)arcs[0].valid=arcs[1].valid=0;
   tail.wrists[0]=arcs[0];tail.wrists[1]=arcs[1];
  }
  ++DefaultSideDebug.retargeted;
  return true;
 }
 return false;
}
// The authored full-ADS camera defines the optical sight line, not a guessed
// gun-bone forward vector. Transport its complete frame through the actual
// full-ADS gun transform into this frame's displayed gun transform.
static bool DefaultSideSightLine(const PoseMatrix& camera,const PoseMatrix& root,const PoseMatrix& gun,PoseMatrix& line){
 if(!DefaultSideGraphCurrent()||!DefaultSideVisualZoomReady())return false;
 PoseMatrix adsCamera,adsRoot,adsGun;
 if(!DefaultSideAssetBone(0,1,adsCamera)||!DefaultSideAssetBone(1,1,adsRoot)||!DefaultSideAssetBone(54,1,adsGun))return false;
 PoseMatrix localLine=PoseMul(adsCamera,PoseInv(PoseMul(adsGun,adsRoot)));
 line=PoseMul(PoseMul(localLine,PoseMul(gun,root)),PoseInv(camera));return PoseRigid(line);
}
// Clamp the authored baseline, never the live fire/reload deviation. The
// optical frame is transported exactly as DefaultSideSightLine; translation
// is immaterial to this angular-only calculation (including scope1m hides).
static bool DefaultSideBaselineDirection(PoseMatrix& line){
 PoseMatrix camera,root,gun;
 float phase=DefaultSidePresentationPhase();
 if(!DefaultSideAssetBone(0,phase,camera)||!DefaultSideAssetBone(1,phase,root)||!DefaultSideAssetBone(54,phase,gun))return false;
 return DefaultSideSightLine(camera,root,gun,line);
}
static PoseMatrix DefaultSideAroundLine(const PoseMatrix& pose,const PoseMatrix& line,float angle){
 return PresentationAroundSightLine(pose,line,angle);
}
// Some native 2D optics hide the idle mesh a metre above the actual ADS
// endpoint. Its rotation is valid but its displaced pivot reverses the visible
// lateral sweep during a holster. Use the mounted transition endpoint ONLY
// when it proves a pure, large upward hide offset with the same sight basis.
// This does not change ADS rendering/reload references or any roll parameter.
static bool GenericHolsterVisibleAdsLine(void* context,const PoseMatrix& camera,const PoseMatrix& root,const PoseMatrix& gun,PoseMatrix& localLine){
 void* transition=DefaultSideRootTransition(RootNamedTrigger(context,"root"));
 void* asset=DefaultSideTransitionAnimation(transition);
 if(!asset||field<u8>(transition,0x29)||field<u8>(transition,0x2b))return false;
 void* record=field<void*>(field<void*>(transition,4),0);
 float length=field<float>(asset,8),duration=field<float>(transition,0x1c),delta=duration-length;
 if(delta<0)delta=-delta;
 u32 frames=field<unsigned short>(asset,0x3c);
 if(field<float>(record,8)!=0||!(length>.001f&&length<=30)||!(duration>.001f&&duration<=30)||delta>.001f||!frames||frames>10000)return false;
 PoseMatrix endCamera,endRoot,endGun;
 if(!RootReadAssetFrame(asset,0,frames-1,&endCamera)||!RootReadAssetFrame(asset,1,frames-1,&endRoot)||!RootReadAssetFrame(asset,54,frames-1,&endGun))return false;
 PoseMatrix idleRelative=PoseMul(PoseMul(gun,root),PoseInv(camera));
 PoseMatrix endRelative=PoseMul(PoseMul(endGun,endRoot),PoseInv(endCamera));
 if(!PoseRigid(idleRelative)||!PoseRigid(endRelative))return false;
 for(u32 i=0;i<3;i++)for(u32 j=0;j<3;j++){
  float difference=idleRelative.a[i*4+j]-endRelative.a[i*4+j];
  if(!(difference>=-.001f&&difference<=.001f))return false;
 }
 float x=idleRelative.a[12]-endRelative.a[12],y=idleRelative.a[13]-endRelative.a[13],z=idleRelative.a[14]-endRelative.a[14];
 if(!(x>=-.01f&&x<=.01f&&z>=-.01f&&z<=.01f&&y>.5f&&y<=2.0f))return false;
 PoseMatrix candidate=PoseMul(endCamera,PoseInv(PoseMul(endGun,endRoot)));
 if(!PoseRigid(candidate))return false;localLine=candidate;return true;
}
// Capture an authored optical frame for generic holster, even from HIP and
// when DefaultSIDE is disabled. Never guess a gun-forward/screen-center axis.
static bool GenericHolsterCaptureLine(void* weapon,void* context,bool departingSide,PoseMatrix& localLine){
 if(!context)return false;
 PoseMatrix camera,root,gun;
 bool authored=false;
 if(DefaultSideGraphCurrent()&&DefaultSideVisualZoomReady()&&context==default_side.contract.context){
  if(!DefaultSideAssetBone(0,1,camera)||!DefaultSideAssetBone(1,1,root)||!DefaultSideAssetBone(54,1,gun))return false;
 }else{
  void* idle=0;
  if(WeaponProfileIndex(weapon)<0){
   authored=RootAuthoredAdsIdle(context,departingSide,RootAuthoredSideIdle(weapon,context,departingSide),idle);
   if(!authored)idle=RootMountedAdsIdle(context);
  }else idle=DefaultSideSingle(RootNamedTrigger(context,"zoom_still"),context);
  void* asset=DefaultSideAnimation(idle);
  if(!asset&&!authored&&WeaponProfileIndex(weapon)<0)asset=DefaultSideRepeatedAdsIdle(idle,context);
  if(!asset||!RootReadAssetFrame(asset,0,0,&camera)||!RootReadAssetFrame(asset,1,0,&root)||!RootReadAssetFrame(asset,54,0,&gun))return false;
 }
 if(!PoseRigid(camera)||!PoseRigid(root)||!PoseRigid(gun))return false;
 localLine=PoseMul(camera,PoseInv(PoseMul(gun,root)));
 if(!PoseRigid(localLine))return false;
 // The native root entry targets MAIN. It cannot correct a SIDE reference.
 if(!authored||!departingSide)GenericHolsterVisibleAdsLine(context,camera,root,gun,localLine);
 return true;
}
struct DefaultSideRootDisplayHistory {
 DefaultSideRootFallback::Continuity state;
 void *skeleton,*pose,*definition;
 u32 thread,generation;
};
static DefaultSideRootDisplayHistory default_side_root_display={};
static bool DefaultSideAlignedRoot(void* skeleton,u8* pose,const PoseMatrix& camera,const PoseMatrix& root,
                                  const PoseMatrix& gun,float progress,bool reloadTail,PoseMatrix& relative,
                                  DefaultSideRootDisplayHistory& next){
 using namespace DefaultSideRootFallback;
 void* definition=field<void*>(skeleton,8);u32 thread=DisplayPoseThread();
 if(default_side_root_display.skeleton==skeleton&&default_side_root_display.pose==pose&&
    default_side_root_display.definition==definition&&default_side_root_display.generation==default_side.generation&&
    default_side_root_display.thread==thread)next=default_side_root_display;
 else next={{},skeleton,pose,definition,thread,default_side.generation};
 const PoseMatrix invCamera=PoseInv(camera);
 PoseMatrix raw=PoseMul(PoseMul(gun,root),invCamera),candidate=raw;
 Path path=Native;
 if(side_temporary.active){
  if(side_temporary.firstBone!=1||(side_temporary.boneCount!=1&&side_temporary.boneCount!=69&&side_temporary.boneCount!=FirstPersonRig::Equipment)||side_temporary.thread!=thread||
     side_temporary.skeleton!=skeleton||side_temporary.pose!=pose||side_temporary.definition!=definition)return false;
  PoseMatrix originalRoot,originalGun;
  for(u32 j=0;j<16;++j){originalRoot.a[j]=side_temporary.original[0][j];originalGun.a[j]=side_temporary.boneCount==1?gun.a[j]:side_temporary.original[53][j];}
  if(!PoseRigid(originalRoot)||!PoseRigid(originalGun))return false;
  raw=PoseMul(PoseMul(originalGun,originalRoot),invCamera);path=Full;
 }else if(DefaultSideBasis()){
  PoseMatrix main,mainCamera,mainRoot,mainGun;
  const bool actualMain=!SlideSideDefaultOwns()&&DefaultSidePresentationSeparateScope();
  const bool validMain=actualMain?DefaultSideActiveAimReference(main):
   DefaultSideAssetBone(0,1,mainCamera)&&DefaultSideAssetBone(1,1,mainRoot)&&DefaultSideAssetBone(54,1,mainGun);
  if(validMain){
   const PoseMatrix hip=PoseMul(PoseMul(DefaultSideHipBone(54),DefaultSideHipBone(1)),PoseInv(DefaultSideHipBone(0)));
   const PoseMatrix side=PoseMul(PoseMul(default_side_basis.aimPose[54],default_side_basis.aimPose[1]),PoseInv(default_side_basis.aimPose[0]));
   if(!actualMain)main=PoseMul(PoseMul(mainGun,mainRoot),PoseInv(mainCamera));
   if(Adapt(raw,hip,main,side,progress,candidate,actualMain))path=Root;
  }
 }
 // A cached correction or an unmapped native sample alone cannot publish
 // the first SIDE pose that authorizes a different visible model.
 if(path==Native&&!reloadTail&&!SlideSideDefaultOwns()&&DefaultSidePresentationSeparateScope())return false;
 if(reloadTail&&default_side_tail.fullSerial!=display_scope.serial){
  // A verified reload output can join the mounted SIDE reference directly.
  // In this handoff no guessed HIP/MAIN classification is required.
  if(path==Native){
   PoseMatrix reference;
   if(!DefaultSideReference(default_side.contract.context,&reference)){
    // The last reload sample is still valid, but there is no trusted SIDE
    // target to teach the ongoing correction.
    next.state={};
    next.state.displayed=RootArmInterpolate(default_side_tail.gunRelative,raw,default_side_tail.blend);
    relative=PoseMul(PoseInv(gun),next.state.displayed);
    return PoseRigid(relative);
   }
   candidate=reference;
   path=Root;
  }
  candidate=RootArmInterpolate(default_side_tail.gunRelative,candidate,default_side_tail.blend);
 }
 PoseMatrix shown;
 const bool anchored=DefaultSideVisualLatched()&&default_side_pass.anchor.valid&&
  DefaultSidePolicy::SourceBlendRemaining(default_side_pass.source)>0;
 if(!Continue(next.state,raw,candidate,path,clock_ms(),progress,shown,reloadTail||anchored))return false;
 if(path==Full&&!next.state.handoff&&(!reloadTail||default_side_tail.fullSerial==display_scope.serial))return true;
 relative=PoseMul(PoseInv(gun),shown);
 return PoseRigid(relative);
}
static bool DefaultSideApplyDisplay(void* skeleton,void* actor,u32 caller,bool tailOnly,bool* aligned=nullptr,bool requireAlignment=false,bool prealigned=false){
 if(!skeleton||!DisplayPoseCanEvaluate()||display_scope.skeleton!=skeleton||caller!=(u32)RootHierarchyReturnAddress||
    !actor||actor!=local_actor()||field<void*>(actor,0x288)!=skeleton||!RootSkeletonProfile(skeleton)||
    lower_temporary.active)return false;
 if(GestureOwnsPresentation()){default_side_root_display.state.valid=false;return false;}
 bool side=DefaultSidePresentationAdvance()&&DefaultSidePresentationOwns()&&actor==default_side.actor&&DefaultSideVisualZoomReady()&&!DefaultSidePresentationKeepsScope();
 void* equipment=inspect_weapon(actor);
 bool holster=GenericHolsterDisplayOwns(actor,equipment);
 if(!side&&!holster){default_side_root_display.state.valid=false;return false;}
 float lowering=side?DefaultSidePresentationLowering():0,offset=side?DefaultSidePresentationOffset():0;
 float distance=DefaultSidePolicy::Distance(RuntimeConfig.defaultSideLoweringMm,offset);
 float horizontal=DefaultSidePolicy::Horizontal((int)RuntimeConfig.defaultSideHorizontalMm,offset);
 float angle=DefaultSidePolicy::RollRadians((int)RuntimeConfig.defaultSideRollMilliDegrees,offset);
 bool direction=side&&!default_side.presentationOnly&&RuntimeConfig.defaultSideDirectionLimitEnabled&&lowering>0;
 float progress=side?DefaultSideMappedWeight():0;
 u8* pose=field<u8*>(skeleton,4);
 const bool reloadTail=side&&!holster&&!root_temporary.active&&DefaultSideTailOwns(skeleton,pose);
 bool align=side&&!prealigned&&!default_side.presentationOnly&&!holster&&!root_temporary.active&&progress>0&&
  equipment==default_side.weapon&&!DefaultSideMechanicalPresentation(default_side.contract.context)&&
  (reloadTail||!playing_reload(default_side.contract.context));
 if(tailOnly&&(!reloadTail||!align))return false;
 if(!align)default_side_root_display.state.valid=false;
 bool adjust=distance>0||horizontal!=0||angle!=0||holster||direction;
 if(!adjust&&!align)return false;
 PoseMatrix camera,root,gun;
 bool needGun=angle!=0||align;
 for(u32 j=0;j<16;j++){camera.a[j]=*(float*)(pose+j*4);root.a[j]=*(float*)(pose+72+j*4);if(needGun)gun.a[j]=*(float*)(pose+54*72+j*4);}
 if(!PoseRigid(camera)||!PoseRigid(root)||(needGun&&!PoseRigid(gun))){
  default_side_root_display.state.valid=false;if(holster)GenericHolsterDrawResult(false,0);return false;
 }
 PoseMatrix relative=PoseMul(root,PoseInv(camera)),displayRoot=root;
 DefaultSideRootDisplayHistory next{};
 bool recovered=align&&DefaultSideAlignedRoot(skeleton,pose,camera,root,gun,progress,reloadTail,relative,next);
 if(recovered){
  displayRoot=PoseMul(relative,camera);
  if(!holster&&PoseSafety::unsafe(camera,root,displayRoot,gun))return false;
 }
 else if(align)default_side_root_display.state.valid=false;
 if((tailOnly||requireAlignment||!adjust)&&!recovered)return false;
 auto& tail=default_side_tail;
 PoseMatrix localSightLine{};
 bool rememberSightLine=false;
 if(angle!=0){
  PoseMatrix line;
  if(DefaultSideSightLine(camera,displayRoot,gun,line)){
   if(tail.sampledSerial==display_scope.serial&&!tail.exiting&&DefaultSideTailLive(skeleton,pose)){
    localSightLine=PoseMul(line,PoseInv(PoseMul(gun,relative)));
    rememberSightLine=PoseRigid(localSightLine);
   }
   relative=DefaultSideAroundLine(relative,line,angle);
  }else if(recovered){
   // Keep the last proved roll axis in the same weapon's local coordinates.
   // Without it, the base Root1 transition still has a valid output.
   if(reloadTail&&tail.hasSightLine&&tail.sightAnimation==default_side.contract.animation){
    line=PoseMul(tail.localSightLine,PoseMul(gun,relative));
    if(PoseRigid(line))relative=DefaultSideAroundLine(relative,line,angle);
   }
  }else{
   if(holster)GenericHolsterDrawResult(false,0);
   return false;
  }
 }
 // Apply screen-right/down in camera space AFTER the sight-line roll.
 // Root1 moves the entire hand/gun hierarchy; no camera/physics/aim writes.
 relative.a[12]+=horizontal;relative.a[13]-=distance;
 if(direction){PoseMatrix line,swing;
  if(DefaultSideBaselineDirection(line)&&DefaultSideDirectionSwing(line,lowering,RuntimeConfig.defaultSideDirectionLimitMilliDegrees,swing)){
   relative=DefaultSideDirectionApply(relative,swing);
  }else ++DefaultSideDebug.invalid;
 }
 if(recovered&&DefaultSideVisualLatched()&&default_side_pass.anchor.valid){
  const auto& frame=default_side_pass;
  void* renderer=field<void*>(equipment,0x38);
  if(renderer&&method<u32 (__thiscall*)(void*)>(renderer,0x7c)(renderer)==frame.anchor.lod){
   const float remaining=DefaultSidePolicy::SourceBlendRemaining(frame.source);
   const PoseMatrix target=PoseMul(gun,relative);
   relative=PoseMul(PoseInv(gun),RootArmInterpolate(target,frame.anchor.gun,remaining));
  }
 }
 float phase=0;bool transformed=holster&&GenericHolsterTransform(skeleton,actor,relative,phase);
 if(holster&&!transformed){GenericHolsterDrawResult(false,phase);return false;}
 PoseMatrix output=PoseMul(relative,camera);
 bool published=(!side||DefaultSideLive())&&DisplayLowerPublish(skeleton,pose,field<void*>(skeleton,8),root,output);
 if(published&&recovered){
  if(aligned)*aligned=true;
  default_side_root_display=next;
  if(reloadTail)DefaultSideTailRefreshRootCache(skeleton,actor,next.state.displayed);
 }
 if(published&&rememberSightLine){
  tail.localSightLine=localSightLine;tail.sightAnimation=default_side.contract.animation;tail.hasSightLine=true;
 }
 if(published&&side)++DefaultSideDebug.lowered;
 if(holster)GenericHolsterDrawResult(transformed&&published,phase);
 return published;
}
static bool DefaultSideTailTakeOver(void* skeleton,void* actor,u32 caller){
 if(!skeleton)return false;
 void* pose=field<void*>(skeleton,4);
 if(!DefaultSideTailOwns(skeleton,pose))return false;
 if(default_side_tail.fullSerial==display_scope.serial&&side_temporary.active&&
    side_temporary.firstBone==1&&(side_temporary.boneCount==1||side_temporary.boneCount==69||side_temporary.boneCount==FirstPersonRig::Equipment)&&
    side_temporary.skeleton==skeleton&&side_temporary.pose==pose&&
    side_temporary.definition==field<void*>(skeleton,8)&&side_temporary.thread==DisplayPoseThread())return true;
 return DefaultSideApplyDisplay(skeleton,actor,caller,true);
}
static bool DefaultSideDisplay(void* skeleton,void* actor,u32 caller,bool requireAlignment=false,bool prealigned=false){
 bool aligned=false;DefaultSideApplyDisplay(skeleton,actor,caller,false,&aligned,requireAlignment,prealigned);return aligned;
}
static bool DefaultSideModelMatrices(u8* pose,PoseMatrix& camera,PoseMatrix& root,PoseMatrix& gun){
 for(u32 i=0;i<16;++i){
  camera.a[i]=field<float>(pose,i*4);
  root.a[i]=field<float>(pose,72+i*4);
  gun.a[i]=field<float>(pose,54*72+i*4);
 }
 return PoseRigid(camera)&&PoseRigid(root)&&PoseRigid(gun);
}
static bool DefaultSideHoldModelPose(void* skeleton,void* actor,bool full,bool allowNativeReference){
 auto& saved=default_side_model_pose;
 u8* pose=field<u8*>(skeleton,4);
 void* definition=field<void*>(skeleton,8);
 void* renderer=field<void*>(default_side.weapon,0x38);
 if(!pose||!definition||!renderer||!RootSkeletonProfile(skeleton))return false;
 PoseMatrix camera,root,gun;
 if(!DefaultSideModelMatrices(pose,camera,root,gun))return false;
 PoseMatrix reference;
 if(saved.actor==actor&&saved.full==full&&DefaultSideSavedModel(saved,skeleton,pose,DisplayPoseThread())){
  reference=saved.gunRelative;
 }else{
  if(!allowNativeReference)return false;
  if(full){if(!DefaultSideHipReference(default_side.contract.context,&reference))return false;}
  else if(!DefaultSideActiveAimReference(reference))return false;
 }
 const PoseMatrix heldRoot=PoseMul(PoseMul(PoseInv(gun),reference),camera);
 return DisplayLowerPublish(skeleton,pose,definition,root,heldRoot);
}
static void DefaultSideRememberModelPose(void* skeleton,void* actor,bool sidePoseReady){
 if(actor!=default_side.actor||!DefaultSideGraphCurrent()||SlideSideDefaultOwns()||
    default_side.presentationOnly||GenericHolsterDisplayOwns(actor,default_side.weapon))return;
 void* weapon=default_side.weapon;
 void* z=DefaultSideZoomComponent(weapon);
 void* renderer=field<void*>(weapon,0x38);
 if(!z||!renderer||!SideZoomDistinctLod(z,renderer))return;
 const u32 zoom=DefaultSideConsumerZoom(z);
 const bool full=SideZoomLodHasDisplayedFullModel(actor);
 if(full?!(sidePoseReady||(!zoom&&!lower_temporary.active&&!side_temporary.active)):
    !(zoom==1&&SideZoomLodHasDisplayedScopeModel(actor)&&(!default_side.owns||DefaultSidePresentationKeepsScope())))return;
 u8* pose=field<u8*>(skeleton,4);
 void* definition=field<void*>(skeleton,8);
 PoseMatrix camera,root,gun;
 if(!pose||!definition||!RootSkeletonProfile(skeleton)||!DefaultSideModelMatrices(pose,camera,root,gun))return;
 const PoseMatrix relative=PoseMul(PoseMul(gun,root),PoseInv(camera));
 if(!PoseRigid(relative))return;
 const u32 lod=method<u32 (__thiscall*)(void*)>(renderer,0x7c)(renderer);
 default_side_model_pose={actor,weapon,default_side.contract.context,renderer,skeleton,pose,definition,
                          DisplayPoseThread(),default_side.generation,clock_ms(),lod,full,relative};
}
static void DefaultSideRememberSource(void* actor,bool sidePoseReady){
 const auto& p=default_side_pass;
 if(actor!=default_side.actor||!DefaultSideVisualLatched()||p.slide||p.mechanical||GestureOwnsPresentation()||
    GenericHolsterDisplayOwns(actor,default_side.weapon))return;
 const bool full=SideZoomLodHasDisplayedFullModel(actor);
 if(sidePoseReady){
  if(p.failed||(p.modelHandoff&&!full))return;
 }else if(p.owns){
  if(p.phase!=0&&!(p.nativeScope&&SideZoomLodHasDisplayedScopeModel(actor)))return;
 }
 auto source=p.source;
 if(!sidePoseReady)source={source.phase,source.target,0,source.phase,source.phase,0,true,false,false};
 default_side_source={source,field<void*>(default_side.weapon,0x38),p.generation,p.thread,clock_ms(),p.lowering,p.offset,full,
                      sidePoseReady?p.anchor:DefaultSideSourceAnchor{}};
}
