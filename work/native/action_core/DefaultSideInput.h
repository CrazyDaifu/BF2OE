#pragma once
#include "DefaultSideTypes.h"
#include "DefaultSideGraph.h"
#include "DefaultSideClock.h"
struct DefaultSideRuntime {DefaultSideContract contract;DefaultSidePolicy::State motion;ActionOwnerSession owner;void *actor,*weapon;u32 valid,owns,generation,presentationOnly,referenceProfile,referenceGeneration;float entryRate;DefaultSideTime::State visualClock;bool nativeOnly,graphReady,needsSync,hudRefresh;};
static DefaultSideRuntime default_side={0};
static void DefaultSideStamp(){default_side.motion.stamp=clock_ms();DefaultSideTime::Anchor(default_side.visualClock,default_side.motion.stamp);}
static void* DefaultSideZoomComponent(void* weapon){
 void* z=weapon?field<void*>(weapon,0x18c):0;
 return z&&field<void*>(z,0)==engine<void*>(0x8f58f8)?z:0;
}
static u32 DefaultSideConsumerZoom(void* z){
 return unified_zoom_request&&unified_zoom_request->complete==(u8*)z-0x10?
  unified_zoom_request->level:field<u32>(z,0xc);
}
// FB-03: temporary main ADS level saved while SIDE runs at level 1. The key
// follows the live weapon instance and actor/player/kit; it is cleared when
// ADS is left, the owner changes, or the restore commits. Kept in this header
// so WeaponMultiZoom's memory observer can protect mainLevel without owning
// the side state machine.
struct DefaultSideMainState {void* weapon;u32 weaponId;void* actor;void* player;void* kit;u32 mainLevel;bool pendingEntry,pendingRestore;};
static DefaultSideMainState default_side_main={0};
static void DefaultSideMainClear(){default_side_main=DefaultSideMainState();}
static bool DefaultSideMainSync(void* actor,void* weapon){
 if(!actor||!weapon){DefaultSideMainClear();return false;}
 void* player=LocalInfantryAccess::currentLocalPlayer();if(!player){DefaultSideMainClear();return false;}
 const u32 id=field<u32>(weapon,0x10);void* kit=field<void*>(actor,0x1f0);
 if(default_side_main.actor||default_side_main.weapon){
  if(default_side_main.actor!=actor||default_side_main.player!=player||default_side_main.kit!=kit||
     default_side_main.weapon!=weapon||default_side_main.weaponId!=id)DefaultSideMainClear();
 }
 if(!default_side_main.actor){default_side_main.actor=actor;default_side_main.player=player;default_side_main.kit=kit;default_side_main.weapon=weapon;default_side_main.weaponId=id;}
 return true;
}
static bool DefaultSideSavedMainLevel(void* weapon,u32& level){
 level=0;if(!weapon||!default_side_main.mainLevel)return false;
 void* actor=local_actor();void* player=LocalInfantryAccess::currentLocalPlayer();
 if(!actor||!player||default_side_main.actor!=actor||default_side_main.player!=player||
    default_side_main.kit!=field<void*>(actor,0x1f0)||default_side_main.weapon!=weapon||
    default_side_main.weaponId!=field<u32>(weapon,0x10))return false;
 level=default_side_main.mainLevel;return level>0;
}
static bool DefaultSideTemporaryMainActive(){
 if(!default_side_main.mainLevel)return false;
 u32 level=0;return DefaultSideSavedMainLevel(default_side_main.weapon,level);
}
// FB-04 bridge: the first packet after the temporary downgrade has already
// committed level 1, but SIDE motion.side is not set until the next packet.
// LensSideAimActive should treat this pre-entry state as SIDE before its
// !nativeOnly / DefaultSideLive checks. Requires live identity and level 1.
static bool DefaultSideEntryPending(void* actor,void* weapon){
 if(!actor||!weapon||!default_side_main.mainLevel||!default_side_main.pendingEntry)return false;
 if(default_side_main.actor!=actor||default_side_main.weapon!=weapon||
    default_side_main.weaponId!=field<u32>(weapon,0x10)||default_side_main.kit!=field<void*>(actor,0x1f0))return false;
 void* player=LocalInfantryAccess::currentLocalPlayer();
 void* z=DefaultSideZoomComponent(weapon);
 return player&&default_side_main.player==player&&z&&field<u32>(z,0xc)==1;
}
static bool DefaultSideSetMainLevel(void* weapon,void* z,u32 target){
 if(!weapon||!z||!target)return false;
 const u32 before=field<u32>(z,0xc);
 if(before==target)return false;
 engine<SetZoomMethod>(0x606c20)((u8*)z-0x10,target,false);
 const u32 after=field<u32>(z,0xc);
 if(after!=before){void* animation=field<void*>(weapon,0x190);if(animation)method<VoidMethod>(animation,0x88)(animation);}
 return after==target;
}
// FB-03 level policy: level 0/1 keeps every existing path. A higher main ADS
// level is admitted only for click/hold aim (not hybrid) and only where the
// caller explicitly asks for the temporary SIDE downgrade.
static bool DefaultSideLevelEligible(u32 level,u32 aimMode,bool allowHigherLevels){
 if(level<=1)return true;
 return allowHigherLevels&&aimMode<=1;
}
// A multi-level main sight without an explicit side FOV uses 1x (hip FOV).
// Single-level weapons keep their existing inherit/ratio fallback.
static bool DefaultSideMultiLevelHipFov(u32 configured,u32 levelCount){
 return levelCount>=3&&(configured==WeaponProfile::SideZoomFovInherit||configured==WeaponProfile::SideZoomFovUnconfigured);
}
static bool DefaultSideVisualZoomReady(){
 void* z=DefaultSideZoomComponent(default_side.weapon);return z&&DefaultSideConsumerZoom(z)<=1;
}
static void* DefaultSideSingle(void* trigger,void* context=0,void** leaf=0){
 // B420 PoseTrigger::accept (7FEF20) indexes children by context+4,
 // clamping out-of-range poses to the final authored child. Bound depth only.
 for(u32 depth=0;trigger&&depth<4;depth++){
  if(void* bundle=AuthoredAimSingleBundle(trigger)){
   if(leaf)*leaf=trigger;
   return bundle;
  }
  // Repeated declarations can append the same idle bundle more than once.
  // Accept only an unconditional leaf with one distinct looping reference.
  // Keep random choices and message-driven playback on their original paths.
  if(field<void*>(trigger,0)==engine<void*>(0x941c60)){
   u32 begin,count;
   if(!DefaultSideVector(trigger,8,begin,count)||count<2)return 0;
   void** bundles=(void**)begin;
   void* idle=bundles[0];if(!idle)return 0;
   for(u32 i=1;i<count;++i)if(bundles[i]!=idle)return 0;
   if(!field<u8>(idle,0x2b)||field<u8>(idle,0x29))return 0;
   if(leaf)*leaf=trigger;
   return idle;
  }
  if(!context||field<void*>(trigger,0)!=engine<void*>(0x941570))return 0;
  u32 cb,n;if(!DefaultSideVector(trigger,0x18,cb,n)||!n)return 0;
  u32 pose=field<u32>(context,4);if(pose>=n)pose=n-1;trigger=((void**)cb)[pose];
 }
 return 0;
}
// A base idle must be an unconditional child, or a native pose selector
// whose current leaf supplies one looping bundle.
static void* DefaultSideIdleTrigger(void* branch,void* context){
 u32 begin=0,count=0;
 if(!branch||!DefaultSideVector(branch,0x18,begin,count))return 0;
 void* found=0;
 for(u32 i=0;i<count;++i){
  void* child=((void**)begin)[i];
  void* type=child?field<void*>(child,0):0;
  if(type!=engine<void*>(0x941c60)&&type!=engine<void*>(0x941570))continue;
  void* leaf=0;
  void* bundle=DefaultSideSingle(child,context,&leaf);
  if(!bundle||field<void*>(leaf,0)!=engine<void*>(0x941c60)||!field<u8>(bundle,0x2b)||field<u8>(bundle,0x29))continue;
  if(found&&found!=child)return 0;
  found=child;
 }
 return found;
}
// A missing addChild can leave the idle trigger in the same factory while
// the mounted ADS branch contains only movement and fire. Borrow its pose
// without attaching a trigger or changing the native animation graph.
static void* DefaultSideAdsIdleTrigger(void* branch,void* context,bool* detached=nullptr){
 if(void* mounted=DefaultSideIdleTrigger(branch,context))return mounted;
 if(!branch||!context||field<void*>(branch,0)!=engine<void*>(0x941c60))return 0;
 u32 begin,count;
 if(!DefaultSideVector(branch,8,begin,count)||count||
    !DefaultSideVector(branch,0x18,begin,count)||count!=2)return 0;
 bool move=false,fire=false;
 for(u32 i=0;i<count;++i){
  void* child=((void**)begin)[i];if(!child)return 0;
  void* type=field<void*>(child,0);
  if(type==engine<void*>(0x941468))move=true;
  if(type==engine<void*>(0x941408)&&field<u32>(child,0x30)==1)fire=true;
 }
 if(!move||!fire)return 0;
 void* factory=field<void*>(context,0x48);if(!factory)return 0;
 void* triggers=field<void*>(factory,4);
 if(aim_mode_named_object(triggers,"zoom_still"))return 0;
 void* idle=aim_mode_named_object(triggers,"zoom_still_t");
 if(!idle||field<void*>(idle,0)!=engine<void*>(0x941c60)||
    !DefaultSideVector(idle,0x18,begin,count)||count)return 0;
 void* bundle=DefaultSideSingle(idle,context);
 if(!bundle||!field<u8>(bundle,0x2b)||field<u8>(bundle,0x29)||
    bundle!=aim_mode_named_object(field<void*>(factory,8),"zoom_still"))return 0;
 if(detached)*detached=true;
 return idle;
}
// SwitchMessageTrigger appends duplicate bundles (B420 7FFD80 -> 7FFD20),
// but its accept path uses only the first, forward/reverse (7FF2F1..7FF318).
// Recognize one distinct reference without mutating native vectors;
// unrelated/malformed multi-bundle graphs remain outside this contract.
static void* DefaultSideRootTransition(void* root){
 u32 begin=0,count=0;
 if(!root||field<void*>(root,0)!=engine<void*>(0x941610)||field<u32>(root,0x30)!=4||
  !DefaultSideVector(root,8,begin,count)||!begin||!count)return 0;
 void* first=((void**)begin)[0];
 for(u32 i=1;i<count;i++)if(((void**)begin)[i]!=first)return 0;
 return first;
}
static void* DefaultSideNativeAnimation(void* bundle){
 void* h=bundle?field<void*>(bundle,4):0;if(!h||field<u32>(bundle,8)!=1)return 0;
 void* n=field<void*>(h,0);return n&&n!=h&&field<void*>(n,0)==h&&field<void*>(h,4)==n?field<void*>(n,12):0;
}
static void* McxSideReferenceAnimation(void*,void*);
static void* DefaultSideAnimation(void* bundle){
 return McxSideReferenceAnimation(bundle,DefaultSideNativeAnimation(bundle));
}
// Reference sampling only. Never collapse timed or distinct playback records.
static void* DefaultSideRepeatedClip(void* bundle){
 if(!bundle||field<u8>(bundle,0x29))return 0;
 u32 count=field<u32>(bundle,8);
 if(count<2||count>32)return 0;
 void* head=field<void*>(bundle,4);if(!head)return 0;
 void* prev=head;void* clip=0;
 for(u32 i=0;i<count;i++){
  void* record=field<void*>(prev,0);
  if(!record||record==head||field<void*>(record,4)!=prev||field<float>(record,8)!=0)return 0;
  void* current=field<void*>(record,12);
  if(!current||(i&&current!=clip))return 0;
  clip=current;prev=record;
 }
 return field<void*>(prev,0)==head&&field<void*>(head,4)==prev?clip:0;
}
static void* DefaultSideTransitionAnimation(void* bundle){
 if(void* clip=DefaultSideAnimation(bundle))return clip;
 return DefaultSideRepeatedClip(bundle);
}
static void* DefaultSideRepeatedAdsIdle(void* bundle,void* context){
 if(!bundle||!context||!field<u8>(bundle,0x2b))return 0;
 void* factory=field<void*>(context,0x48);
 if(!factory||bundle!=aim_mode_named_object(field<void*>(factory,8),"zoom_still"))return 0;
 return DefaultSideRepeatedClip(bundle);
}
// Endpoint-only resources may use the bundles' own cross-fade instead of
// a Trigger fade. B420 7FFA1F defaults trigger+28 to zero; 7FE634/7FE68E
// consume bundle+20/+24. Each direction ends after both native layers
// finish their respective fades. No changes to bundle playback or weights.
static bool DefaultSideEndpointDurations(void* hip,void* aim,float& entry,float& exit,float zoomFade=0,float hipFade=0){
 if((zoomFade!=0&&!(zoomFade>.001f&&zoomFade<=30))||
    (hipFade!=0&&!(hipFade>.001f&&hipFade<=30)))return false;
 if(zoomFade&&hipFade){entry=zoomFade;exit=hipFade;return true;}
 if(!hip||!aim||!field<u8>(hip,0x2b)||field<u8>(hip,0x29)||
    !field<u8>(aim,0x2b)||field<u8>(aim,0x29))return false;
 const float hipIn=field<float>(hip,0x20),hipOut=field<float>(hip,0x24);
 const float aimIn=field<float>(aim,0x20),aimOut=field<float>(aim,0x24);
 if(!(hipIn>.001f&&hipIn<=30&&hipOut>.001f&&hipOut<=30&&
      aimIn>.001f&&aimIn<=30&&aimOut>.001f&&aimOut<=30))return false;
 entry=zoomFade?zoomFade:(hipOut>aimIn?hipOut:aimIn);
 exit=hipFade?hipFade:(aimOut>hipIn?aimOut:hipIn);
 return true;
}
// Fixed-size passive diagnosis; no I/O, process polling or unbounded log.
struct DefaultSideEligibilityData {volatile u32 sequence;u32 stage,actor,weapon,context,pose,root,transition,still,hipStill,hipIdle,animation,hipAnimation,rootType,stillType,hipType,hipMax,aimMax,hipTracks,aimTracks,referenceOnly,hipSource;};
extern "C" DefaultSideEligibilityData DefaultSideEligibilityDebug={0};
static bool DefaultSideCapability(void* weapon,DefaultSideContract& out,bool dedicatedAlreadyRejected=false,bool allowHigherLevels=false){
 ++DefaultSideEligibilityDebug.sequence;struct FinishEligibility {~FinishEligibility(){++DefaultSideEligibilityDebug.sequence;}} finishEligibility;
 for(u32 k=1;k<22;k++)((u32*)&DefaultSideEligibilityDebug)[k]=0;
 DefaultSideEligibilityDebug.stage=1;DefaultSideEligibilityDebug.weapon=(u32)weapon;
 AimModeContract dedicated;if(!dedicatedAlreadyRejected&&aim_mode_capability(weapon,dedicated))return false;
 void* actor=local_actor();void* skeleton=actor?field<void*>(actor,0x288):0;
 if(!actor||inspect_weapon(actor)!=weapon||!skeleton||field<u32>(actor,0x2b8)||!RootSkeletonProfile(skeleton))return false;
 DefaultSideEligibilityDebug.actor=(u32)actor;DefaultSideEligibilityDebug.stage=2;
 void* ac=weapon?field<void*>(weapon,0x1a4):0;
 if(!ac||field<void*>(ac,0)!=engine<void*>(0x8f6ca0))return false;
 void* c=field<void*>(ac,4);void* factory=c?field<void*>(c,0x48):0;
 DefaultSideEligibilityDebug.context=(u32)c;DefaultSideEligibilityDebug.pose=c?field<u32>(c,4):0xffffffffu;DefaultSideEligibilityDebug.stage=3;
 void* root=NativeAimRoot(c);void** branches=AuthoredAimPair(root,4);
 if(!branches||!branches[0]||!branches[1]||branches[0]==branches[1]||
    branches[0]==root||branches[1]==root||NativeAimSwitch(branches[0],16))return false;
 void* zoom=branches[0];void* normal=branches[1];
 bool detached=false;
 void* still=DefaultSideAdsIdleTrigger(zoom,c,&detached);
 DefaultSideEligibilityDebug.root=(u32)root;DefaultSideEligibilityDebug.still=(u32)still;DefaultSideEligibilityDebug.rootType=root?field<u32>(root,0):0;DefaultSideEligibilityDebug.stillType=still?field<u32>(still,0):0;
 if(!still)return false;
 DefaultSideEligibilityDebug.stage=4;
 void* transition=DefaultSideRootTransition(root);
 void* idle=DefaultSideSingle(still,c);
 // An unresolved addAnimation may leave a real, empty transition list.
 // Use the existing guarded endpoint cross-fade only for a proven empty list.
 bool emptyTransition=false;
 if(transition&&!field<u32>(transition,8)&&!field<u8>(transition,0x29)&&!field<u8>(transition,0x2b)){
  void* head=field<void*>(transition,4);
  if(head&&field<void*>(head,0)==head&&field<void*>(head,4)==head){emptyTransition=true;transition=nullptr;}
 }
 // Some valid native ADS graphs (M9) cross-fade static endpoints and author
 // no root transition at all. Do not treat a malformed/multi-bundle root as
 // missing, and do not reinterpret an idle loop as a tozoom animation.
 u32 rootBegin=0,rootCount=0;
 bool endpoint=!transition&&DefaultSideVector(root,8,rootBegin,rootCount)&&
  (!rootCount||emptyTransition);
 void* animation=endpoint?DefaultSideAnimation(idle):DefaultSideTransitionAnimation(transition);
 if(endpoint&&!animation)animation=DefaultSideRepeatedAdsIdle(idle,c);
 DefaultSideEligibilityDebug.transition=(u32)transition;DefaultSideEligibilityDebug.animation=(u32)animation;
 if((!transition&&!endpoint)||!idle||!animation||
    (!DefaultSideAnimation(idle)&&!DefaultSideRepeatedAdsIdle(idle,c)))return false;
 // Animation looping defaults true (B420 7FCC36); the non-looping bundle
 // still ends at its authored duration (7FE491 -> 7FE4F8). SIDE reads bounded
 // frames directly, so an asset-level default is not a looping transition.
 // A Switch root may leave its single bundle looping by default while the
 // authored asset is explicitly non-looping. SIDE reads that finite reference
 // directly; native bundle playback remains unchanged and may still loop.
 // This exception requires a non-looping asset with a bounded frame range;
 // normalized bundles and the duration/record/skeleton guards stay unchanged.
 if(!endpoint&&(field<u8>(transition,0x29)||(field<u8>(transition,0x2b)&&
  (field<u8>(animation,1)||field<unsigned short>(animation,0x3c)<2||field<unsigned short>(animation,0x3c)>10000))))return false;
 if(endpoint)DefaultSideEligibilityDebug.referenceOnly=2;
 DefaultSideEligibilityDebug.stage=5;
 void* record=field<void*>(field<void*>(endpoint?idle:transition,4),0);
 if(field<float>(record,8)!=0)return false; // other record offsets remain native, not a false midpoint
 float recordFade=field<float>(animation,0x10);if(!(recordFade>=0&&recordFade<=60))return false;
 // B420 animationTrigger.fadeInTime writes trigger+0x28 (7F1D73).
 // Its native accept path consumes that blend (7FEECB -> 7F61C0).
 float duration=endpoint?field<float>(zoom,0x28):field<float>(transition,0x1c),length=field<float>(animation,8);
 const float hipFade=endpoint?field<float>(normal,0x28):0;
 const bool bundleBlend=endpoint&&(!duration||!hipFade);
 float exitDuration=duration;
 void* z=DefaultSideZoomComponent(weapon);if(!z)return false;
 const u32 level=DefaultSideConsumerZoom(z);
 if(!DefaultSideLevelEligible(level,RuntimeConfig.aimMode,allowHigherLevels))return false;
 float difference=duration-length;if(difference<0)difference=-difference;if(!endpoint&&difference>.001f)return false;
 if((!bundleBlend&&!(duration>.001f&&duration<=30))||!(length>.001f&&length<=30)||!field<u8>(animation,0))return false;
 DefaultSideEligibilityDebug.stage=6;
 void* hipStill=DefaultSideIdleTrigger(normal,c);
 void* hipIdle=DefaultSideSingle(hipStill,c);DefaultSideEligibilityDebug.hipSource=1;
 if(!hipStill){
  // Older graphs can mount a PoseTrigger with a missing leaf while keeping
  // their standalone idle bundle. Preserve that authored fallback only when
  // the marker actually belongs to the mounted HIP branch.
  void* legacy=aim_mode_named_object(field<void*>(factory,4),"still");
  u32 begin=0,count=0;
  if(!legacy||field<void*>(legacy,0)!=engine<void*>(0x941570)||
     DefaultSideSingle(legacy,c)||!DefaultSideVector(normal,0x18,begin,count))return false;
  for(u32 i=0;i<count;++i)if(((void**)begin)[i]==legacy){hipStill=legacy;break;}
  if(!hipStill)return false;
  hipIdle=aim_mode_named_object(field<void*>(factory,8),"still");DefaultSideEligibilityDebug.hipSource=2;
 }
 if(bundleBlend&&field<float>(root,0x28)!=0)return false;
 void* hipAnimation=DefaultSideAnimation(hipIdle);
 DefaultSideEligibilityDebug.hipStill=(u32)hipStill;DefaultSideEligibilityDebug.hipType=hipStill?field<u32>(hipStill,0):0;DefaultSideEligibilityDebug.hipIdle=(u32)hipIdle;DefaultSideEligibilityDebug.hipAnimation=(u32)hipAnimation;
 if(!hipAnimation||!field<u8>(hipAnimation,0))return false;
 if(endpoint){float hipLength=field<float>(hipAnimation,8);void* hipRecord=field<void*>(field<void*>(hipIdle,4),0);if(!(hipLength>.001f&&hipLength<=30)||field<float>(hipRecord,8)!=0)return false;}
 if(endpoint&&!DefaultSideEndpointDurations(hipIdle,idle,duration,exitDuration,duration,hipFade))return false;
 // Standard 70-bone skeleton does not imply every clip has 70 tracks.
 // Match ADS reload's necessary camera/Root/gun reads; sparse auxiliaries
 // retain native output, and never read a mapping beyond maxBone.
 DefaultSideEligibilityDebug.stage=7;DefaultSideEligibilityDebug.hipMax=field<u32>(hipAnimation,0x34);DefaultSideEligibilityDebug.aimMax=field<u32>(animation,0x34);DefaultSideEligibilityDebug.hipTracks=field<u32>(hipAnimation,0x28);DefaultSideEligibilityDebug.aimTracks=field<u32>(animation,0x28);
 const u32 necessary[3]={0,1,54};
 for(u32 asset=0;asset<2;asset++){
  void* clip=asset?animation:hipAnimation;unsigned short* mapping=field<unsigned short*>(clip,0x30);u32 tracks=field<u32>(clip,0x28);
  if(!mapping||!tracks||tracks>256)return false;
  for(u32 k=0;k<3;k++){u32 bone=necessary[k];if(field<u32>(clip,0x34)<bone||mapping[bone]==65535||mapping[bone]>=tracks)return false;}
 }
 out.genericGrip=WeaponProfileIndex(weapon)<0;out.detachedIdle=detached;out.endpointReference=endpoint?1:0;out.context=c;out.root=root;out.still=still;out.transition=transition;out.idle=idle;out.animation=animation;out.duration=duration;out.exitDuration=exitDuration;
 out.pose=field<u32>(c,4);out.factory=factory;out.hipIdle=hipIdle;out.hipAnimation=hipAnimation;
 DefaultSideEligibilityDebug.stage=8;bool graph=DefaultSideBuildGraph(out,normal,zoom,hipStill);
 // Only the two direct branch overrides were accounted for above.
 if(graph&&bundleBlend)for(u32 i=0;i<out.nodeCount;i++){
  void* node=out.nodes[i];
  if(node!=normal&&node!=zoom&&field<float>(node,0x28)!=0)return false;
 }
 if(graph)DefaultSideEligibilityDebug.stage=0;return graph;
}
#include "SlidePoseReference.h"
static void DefaultSideReset(){++default_side.generation;default_side.valid=default_side.owns=default_side.presentationOnly=default_side.referenceProfile=default_side.referenceGeneration=0;DefaultSidePolicy::Reset(default_side.motion);default_side.visualClock=DefaultSideTime::State();default_side.nativeOnly=default_side.graphReady=default_side.needsSync=default_side.hudRefresh=false;ActionOwnerClear(default_side.owner);default_side.actor=default_side.weapon=0;}
// Switching blocks input before the holster starts. Keep the existing
// SIDE pose alive through the outgoing weapon's verified zoom-out only.
static bool DefaultSideSwitchDisplay(void* actor,void* weapon){
 if(GenericHolsterDisplayOwns(actor,weapon))return true;
 if(default_side.presentationOnly||!default_side.owns||!default_side.motion.side)return false;
 void* zoom=DefaultSideZoomComponent(weapon);
 return zoom&&EquipmentAdsSwitchBlocks(zoom);
}
static bool DefaultSideCanonical(){
 if(!default_side.valid)return false;
 if(default_side.presentationOnly&&!RuntimeConfig.slideEnabled)return false;
 void* a=local_actor();void* w=a?inspect_weapon(a):0;
 if(a!=default_side.actor||w!=default_side.weapon||!a||!w||!LocalInfantryAccess::aliveAndControlled(a)||
  !field<u8>(w,0x1cc)||(EquipmentReloadBlockedFor(a,w)&&!DefaultSideSwitchDisplay(a,w))||!NativeIdentityLive(default_side.owner.actor,a)||!NativeIdentityLive(default_side.owner.weapon,w))return false;
 if(default_side.presentationOnly&&default_side.referenceProfile){
  u32 index=default_side.referenceProfile-1;
  if(index>=WeaponProfileCount||WeaponProfiles[index].generation!=default_side.referenceGeneration||WeaponProfileBinding(w,default_side.contract.context)!=(int)index)return false;
 }
 return true;
}
static bool DefaultSideLive(){
 if(!DefaultSideCanonical()||(!default_side.presentationOnly&&mcx_live(default_side.contract.context)))return false;
 void* a=default_side.actor;void* ac=field<void*>(default_side.weapon,0x1a4);
 if(field<u32>(a,0x2b8)||!ac||field<void*>(ac,0)!=engine<void*>(0x8f6ca0)||
  field<void*>(ac,4)!=default_side.contract.context||!ActionOwnerLive(default_side.owner,a,default_side.weapon)||
  field<void*>(default_side.contract.context,0x48)!=default_side.contract.factory)return false;
 return !default_side.presentationOnly||DefaultSideSlideAssets(default_side.contract);
}
static bool DefaultSideGraphCurrent(){
 return DefaultSideLive()&&(default_side.presentationOnly||field<u32>(default_side.contract.context,4)==default_side.contract.pose);
}
static void DefaultSideRefreshPose(){
 if(default_side.presentationOnly||field<u32>(default_side.contract.context,4)==default_side.contract.pose)return;
 DefaultSideContract next;if(DefaultSideCapability(default_side.weapon,next)&&next.context==default_side.contract.context&&next.factory==default_side.contract.factory)
  default_side.contract=next; // motion, entry rate, owner generation and intent survive
 // Keep the last contract for retry and same-owner continuity only. Its
 // mappings are inactive until they describe the current native pose.
}
static bool DefaultSideFovBinding(void*& p,void*& a,void*& w,void*& c,void*& z){if(default_side.presentationOnly||!DefaultSideLive())return false;p=LocalInfantryAccess::currentLocalPlayer();a=default_side.actor;w=default_side.weapon;c=default_side.contract.context;z=DefaultSideZoomComponent(w);return z!=0;}
static float DefaultSideDuration(float target=.5f){
 float rate=default_side.entryRate;if(!(rate>0&&rate<=20))rate=1;
 const auto& c=default_side.contract;
 const float duration=c.endpointReference&&target<default_side.motion.phase?c.exitDuration:c.duration;
 float seconds=duration/rate;return seconds>.001f&&seconds<=30?seconds:duration;
}
static void DefaultSideRestoreNativeZoom(bool aimed){
 auto& d=default_side;
 if(!d.nativeOnly){++d.generation;d.nativeOnly=true;}
 // End the visual lease without replacing the player's remembered sight.
 // Returning to level one will start from the current native MAIN pose.
 auto& m=d.motion;
 m.phase=m.target=aimed?1.0f:0.0f;m.initialized=aimed;
 m.lowering=m.lowerPerPhase=m.offset=m.offsetPerEase=0;
 d.needsSync=d.hudRefresh=false;DefaultSideStamp();
}
static void DefaultSideObserveZoom(void* complete){
 if(!complete||!default_side.valid||!DefaultSideLive())return;
 void* z=DefaultSideZoomComponent(default_side.weapon);
 if(z&&complete==(u8*)z-0x10&&field<u32>(z,0xc)>1)DefaultSideRestoreNativeZoom(true);
}
static bool SideZoomLodHasFullModelPair(void* actor);
static bool SideZoomLodMechanicalHud(void* actor);
static bool SideZoomLodHasDisplayedScopeModel(void* actor);
static bool DefaultSideAdvance(){
 if(!DefaultSideCanonical()){DefaultSideReset();return false;}
 if(!DefaultSideLive()){DefaultSideStamp();return false;}
 void* z=DefaultSideZoomComponent(default_side.weapon);
 if(!z||field<u32>(z,0xc)>1){DefaultSideRestoreNativeZoom(z!=0);return false;}
 if(DefaultSideConsumerZoom(z)>1)return false; // native request not yet committed
 if(default_side.presentationOnly)return true;
 const bool ads=field<u32>(z,0xc)!=0;
 if(default_side.nativeOnly&&!ads){DefaultSideRestoreNativeZoom(false);return true;}
 default_side.nativeOnly=false;
 DefaultSideRefreshPose();
 const bool graphReady=field<u32>(default_side.contract.context,4)==default_side.contract.pose;
 if(graphReady!=default_side.graphReady){
  default_side.graphReady=graphReady;
  default_side.needsSync=ads&&default_side.motion.side;
 }
 u32 now=clock_ms();float elapsed=DefaultSideTime::Elapsed(default_side.visualClock,now,default_side.motion.stamp);
 const float target=ads?(default_side.motion.side&&graphReady?.5f:1.f):0.f;
 bool ok=DefaultSidePolicy::Advance(default_side.motion,now,ads,DefaultSideDuration(target),elapsed,graphReady);
 if(!default_side.motion.side&&default_side.motion.lowering==0&&
    (default_side.motion.phase==0||(default_side.motion.phase==1&&!SideZoomLodHasFullModelPair(default_side.actor))))
  default_side.owns=0;
 return ok;
}
static bool DefaultSideTrackNative(){
 if(!DefaultSideGraphCurrent()||default_side.owns||default_side.contract.endpointReference)return false;
 void* c=default_side.contract.context;void* h=field<void*>(c,0x60);u32 n=field<u32>(c,0x64);
 if(!h||n>256)return false;void* node=field<void*>(h,0);bool found=false;float phase=0;
 for(u32 i=0;i<n;i++){
  if(!node||node==h)return false;void* inst=field<void*>(node,8);node=field<void*>(node,0);
  if(!inst||field<void*>(inst,8)!=default_side.contract.transition||field<void*>(inst,12)!=default_side.contract.root)continue;
  float t=field<float>(inst,0x10),length=default_side.contract.duration;
  if(!(t>=0&&t<=length))continue;
  if(found)return false;found=true;float rate=field<float>(inst,0x38);if(!field<u8>(default_side.contract.transition,0x2c)&&rate>0&&rate<=20)default_side.entryRate=rate;phase=t/length;if(field<u8>(default_side.contract.transition,0x2c))phase=1-phase;
 }
 if(node!=h||!found)return false;
 default_side.motion.phase=phase;DefaultSideStamp();return true;
}
static bool DefaultSideFreshMelee(bool held,bool observed){
 static bool known=false,previous=false;
 const bool fresh=known&&observed&&held&&!previous;
 known=observed;previous=held;return fresh;
}
static void SideZoomLodAdoptDisplayedFull(void* z);
static void BoltAimBeforeSideSwitch(void* context);
static void DefaultSideEnterSide(void* weapon,bool trackingNative){
 BoltAimBeforeSideSwitch(default_side.contract.context);
 SlideSideDefaultUserEdge();
 default_side.motion.side=true;
 // The native level can commit before its scoped model. Use the model
 // still on screen when SIDE takes over an entry in progress.
 if(!default_side.owns&&(trackingNative||default_side.motion.phase<.5f))
  SideZoomLodAdoptDisplayedFull(DefaultSideZoomComponent(weapon));
 default_side.owns=1;
 AimModeMemorySlot* remembered=aim_memory_store_slot(weapon);
 if(remembered){remembered->side=1;remembered->defaultSide=1;}
 default_side_main.pendingEntry=false;
 default_side_main.pendingRestore=false;
 AimModeFovHandover();AimModeNotifyGuiIndex();
}
static void DefaultSideExitSide(void* weapon){
 BoltAimBeforeSideSwitch(default_side.contract.context);
 SlideSideDefaultUserEdge();
 default_side.motion.side=false;
 default_side.owns=1;
 AimModeMemorySlot* remembered=aim_memory_store_slot(weapon);
 if(remembered){remembered->side=0;remembered->defaultSide=1;}
 AimModeFovHandover();AimModeNotifyGuiIndex();
}
static bool DefaultSideInput(void* ring,void* packet,void* actor,void* weapon,bool down,bool edge,bool freshEdge=false){
 const bool mainIdentity=DefaultSideMainSync(actor,weapon);
 void* sideZoom=actor&&weapon?DefaultSideZoomComponent(weapon):0;
 u32 currentLevel=sideZoom?field<u32>(sideZoom,0xc):0;
 // Leaving ADS or changing the live weapon/actor drops the temporary main
 // level. The frame that commits the exit already ran its memory observer
 // while this value was still saved; clearing here is one packet later.
 if(!currentLevel&&default_side_main.mainLevel>1&&mainIdentity&&weapon){
  // High-level SIDE is not sticky across an ADS exit: the next ADS entry
  // follows the remembered main level (N-03a memory), not level-1 SIDE.
  // Level-1 SIDE keeps its existing sticky behaviour because no main value
  // above 1 was saved for it.
  AimModeMemorySlot* remembered=aim_memory_find(weapon);
  if(remembered){remembered->side=0;remembered->defaultSide=1;}
  default_side.motion.side=false;
 }
 if(!mainIdentity||!currentLevel)DefaultSideMainClear();
 if(default_side_main.pendingEntry&&down&&packet)*((float*)packet+14)=0;
 // The slide-only provider owns no key, FOV, HUD or permanent mode. Keep its
 // live lease intact while the manual dispatcher independently returns native.
 if(default_side.presentationOnly){if(DefaultSideCanonical())return false;DefaultSideReset();}
 // Suppress the toggle, but do not re-anchor the visual clock on every
 // packet: the display pass must advance from SIDE to HIP during selection.
 if(actor&&weapon&&EquipmentReloadBlockedFor(actor,weapon)){
  if(actor!=default_side.actor||weapon!=default_side.weapon||!DefaultSideCanonical()||!DefaultSideVisualZoomReady()){
   DefaultSideReset();return false;
  }
  if(down&&packet)*((float*)packet+14)=0;
  return true;
 }
 if(!actor||!weapon||!LocalInfantryAccess::aliveAndControlled(actor)||!field<u8>(weapon,0x1cc)){
  DefaultSideReset();return false;
 }
 AimModeContract dedicated;if(aim_mode_capability(weapon,dedicated)){DefaultSideReset();return false;}
 bool keep=DefaultSideCanonical();if(default_side.valid&&!keep)DefaultSideReset();
 void* ac=field<void*>(weapon,0x1a4);void* context=ac&&field<void*>(ac,0)==engine<void*>(0x8f6ca0)?field<void*>(ac,4):0;
 // A temporary downgrade that was refused by the native setter is retried
 // only while the main level is still above 1. The key stays consumed.
 if(default_side_main.pendingEntry&&default_side_main.mainLevel>1&&currentLevel>1){
  if(DefaultSideSetMainLevel(weapon,sideZoom,1))currentLevel=field<u32>(sideZoom,0xc);
  else{if(down&&packet)*((float*)packet+14)=0;return true;}
 }
 // FB-03: SIDE can be entered from any main ADS level in click/hold aim.
 // The native level is lowered to 1 first; pendingEntry hands over to SIDE
 // on the next packet through the ordinary level-1 state machine. Hybrid
 // aim keeps its previous behaviour (capability rejects level>1 there).
 if(currentLevel>1&&DefaultSideLevelEligible(currentLevel,RuntimeConfig.aimMode,true)&&!default_side.presentationOnly&&
    !EquipmentReloadBlockedFor(actor,weapon)&&!other_selection(packet,14)&&!SlideBlocksAim(actor)&&
    !(context&&(field<u32>(context,8)&16))){
  DefaultSideContract highContract;
  if(DefaultSideCapability(weapon,highContract,true,true)){
   if(edge){
    default_side_main.mainLevel=currentLevel;
    default_side_main.pendingEntry=true;
    default_side_main.pendingRestore=false;
    DefaultSideSetMainLevel(weapon,sideZoom,1);
   }
   if(down&&packet)*((float*)packet+14)=0;
   return true;
  }
 }
 // After SIDE has finished returning to MAIN, restore the saved main level.
 // Reload sessions are allowed to finish at level 1 first; their own keep
 // logic must not be interrupted by a level jump.
 if(default_side_main.pendingRestore&&!edge){
  if(currentLevel==0||currentLevel>1)DefaultSideMainClear();
  else if(!default_side.motion.side&&!default_side.owns&&!SlideSideDefaultOwns()&&
          !ReloadReentrySession(actor,weapon)&&!playing_reload(context)){
   u32 saved=0;
   if(DefaultSideSavedMainLevel(weapon,saved)&&saved>1&&DefaultSideSetMainLevel(weapon,sideZoom,saved)){
    DefaultSideMainClear();return true;
   }
  }
 }
 if(!default_side.valid||context!=default_side.contract.context||!DefaultSideLive()){
  DefaultSideContract contract;
  if(!DefaultSideCapability(weapon,contract,true)){if(default_side.valid)DefaultSideStamp();return default_side.valid!=0;}
  ActionOwnerSession owner={0};if(!ActionOwnerCapture(owner,actor,weapon))return default_side.valid!=0;
  bool side=keep&&default_side.motion.side;
  if(!keep){
   AimModeMemorySlot* remembered=aim_memory_find(weapon);
   side=remembered&&remembered->defaultSide&&remembered->side;
  }
  ActionOwnerClear(default_side.owner);default_side.owner=owner;
  default_side.actor=actor;default_side.weapon=weapon;default_side.contract=contract;default_side.valid=1;default_side.presentationOnly=0;default_side.entryRate=1;
  ++default_side.generation;DefaultSidePolicy::Reset(default_side.motion);default_side.motion.side=side;default_side.owns=side;
  default_side.graphReady=true;default_side.nativeOnly=default_side.hudRefresh=false;default_side.needsSync=side;DefaultSideStamp();
  // The dispatcher may rebase its logical edge on owner changes. The
  // already observed physical edge is what allows a first-packet handover.
  edge=edge&&freshEdge;
 }
 if(!ring||!packet||field<u32>(ring,0x38)){DefaultSideStamp();return true;}
 if(!default_side.visualClock.mode)DefaultSideTime::Anchor(default_side.visualClock,default_side.motion.stamp);
 if(!DefaultSideAdvance())return false;
 const bool graphReady=DefaultSideGraphCurrent();
 const bool admitted=graphReady&&aim_mode_input_allowed(actor,weapon,packet);
 if(default_side.needsSync||default_side.hudRefresh){
  const bool syncFov=default_side.needsSync;
  default_side.needsSync=default_side.hudRefresh=false;
  if(!admitted||!edge){if(syncFov)DefaultSideFovHandover();AimModeNotifyGuiIndex();}
 }
 if(!graphReady)return false;
 const bool trackingNative=DefaultSideTrackNative();
 if(!admitted)return true;
 if(down)*((float*)packet+14)=0;
 if(default_side_main.pendingEntry&&default_side_main.mainLevel>1){
  if(!default_side.motion.side)DefaultSideEnterSide(weapon,trackingNative);
  else{
   default_side.owns=1;
   AimModeMemorySlot* remembered=aim_memory_store_slot(weapon);
   if(remembered){remembered->side=1;remembered->defaultSide=1;}
   default_side_main.pendingRestore=false;
   AimModeFovHandover();AimModeNotifyGuiIndex();
  }
  default_side_main.pendingEntry=false;
  return true;
 }
 if(edge){
  if(!default_side.motion.side)DefaultSideEnterSide(weapon,trackingNative);
  else DefaultSideExitSide(weapon);
  if(!default_side.motion.side&&default_side_main.mainLevel>1)default_side_main.pendingRestore=true;
 }
 return true;
}
// The HUD has already tested the dedicated capability in this input packet.
static bool DefaultSideAvailable(void* weapon){DefaultSideContract c;return DefaultSideCapability(weapon,c,true,true);}
static bool DefaultSideVisualOwns(){return default_side.owns||SlideSideDefaultOwns();}
static float DefaultSideVisualPhase(){return SlideSideDefaultPhase(default_side.motion.phase);}
static float DefaultSideVisualLowering(){return SlideSideDefaultLowering(default_side.motion.lowering);}
static bool DefaultSideHud(){void* z=!default_side.presentationOnly&&DefaultSideGraphCurrent()?DefaultSideZoomComponent(default_side.weapon):0;return z&&DefaultSideConsumerZoom(z)==1&&default_side.motion.side;}
static bool DefaultSidePendingScopeHandoff(){
 return default_side.motion.side&&SideZoomLodHasDisplayedScopeModel(default_side.actor);
}
// HUD selection can run between the native posture change and the SIDE pose
// rebind. Keep the same owner's reticle while the existing SIDE offset is
// still returning toward MAIN. Bone sampling and model selection stay strict.
static bool DefaultSideReticleHud(){
 if(default_side.presentationOnly)return false;
 if(!default_side.motion.side&&!default_side.owns)return SideZoomLodMechanicalHud(default_side.actor);
 if(!DefaultSideLive())return false;
 void* z=DefaultSideZoomComponent(default_side.weapon);
 if(!z||DefaultSideConsumerZoom(z)!=1)return false;
 // An authored 2D scope can hide the outgoing animation. Keep the SIDE
 // HUD while the verified complete model is still returning to MAIN.
 if(!default_side.motion.side)return SideZoomLodHasFullModelPair(default_side.actor);
 // A late or rejected first SIDE sample leaves the original scope paired
 // with its HUD and lens role until the complete model actually commits.
 if(DefaultSidePendingScopeHandoff())return false;
 if(field<u32>(default_side.contract.context,4)==default_side.contract.pose)return true;
 return !default_side.nativeOnly&&default_side.owns&&field<u32>(z,0xc)==1&&default_side.motion.lowering>0;
}
struct WeaponDedicatedFireRoutes {void *hip,*main,*side;};
static bool WeaponDedicatedFireMessages(void* context,WeaponDedicatedFireRoutes& routes){
 void* root=mcx_named(context,"root",true);u32 children,count;
 if(!root||field<void*>(root,0)!=engine<void*>(0x941610)||field<u32>(root,0x30)!=4||
    !DefaultSideVector(root,0x18,children,count)||count!=2)return false;
 void* mode=((void**)children)[0];void* hip=((void**)children)[1];
 if(!mode||field<void*>(mode,0)!=engine<void*>(0x941610)||field<u32>(mode,0x30)!=16||
    !DefaultSideVector(mode,0x18,children,count)||count!=2)return false;
 routes={WeaponNativeFireMessage(hip,context),WeaponNativeFireMessage(((void**)children)[1],context),
         WeaponNativeFireMessage(((void**)children)[0],context)};
 return routes.hip&&routes.main&&routes.side&&routes.hip!=routes.main&&routes.hip!=routes.side&&routes.main!=routes.side;
}
// Keep the verified dedicated singleton carrier clock and replay rule where
// it already plays the same original HIP asset. Multiple native candidates
// must run the actual HIP message, not a substitute for its selected bundle.
static bool WeaponDedicatedFireSharesClip(const WeaponDedicatedFireRoutes& routes){
 void* hip=DefaultSideNativeAnimation(WeaponNativeSingleFireBundle(routes.hip));
 return hip&&hip==DefaultSideNativeAnimation(WeaponNativeSingleFireBundle(routes.side));
}
static void* WeaponNativeFireRoute(void* trigger,void* context){
 if(!trigger||!context||field<u32>(trigger,0x30)!=1||(field<u32>(context,8)&5)!=5)return trigger;
 const DefaultSideContract& binding=default_side.contract;
 if(binding.context==context&&DefaultSideHud()&&!DefaultSidePendingScopeHandoff())
  return binding.hipFire&&binding.adsFire==trigger?binding.hipFire:trigger;
 if((field<u32>(context,8)&16)==0||aim_mode_switch_state.context!=context||!aim_mode_switch_state.actor||!aim_mode_switch_state.weapon||
    local_actor()!=aim_mode_switch_state.actor||inspect_weapon(aim_mode_switch_state.actor)!=aim_mode_switch_state.weapon||
    !ActionOwnerLive(aim_switch_owner,aim_mode_switch_state.actor,aim_mode_switch_state.weapon))return trigger;
 // Authored profiles own the original side branch and its fire sequence.
 if(AuthoredAimCurrent(aim_mode_switch_state.weapon,context))return trigger;
 WeaponDedicatedFireRoutes routes={};
 return WeaponDedicatedFireMessages(context,routes)&&routes.side==trigger&&!WeaponDedicatedFireSharesClip(routes)?routes.hip:trigger;
}
// The SCAR-H ships one native ADS level. A generic SIDE presentation can
// still be selected while that same ZoomComp level stays nonzero.
static u32 ScarLensSight(u32 player,u32 actor,u32 weapon){
 void* a=LensLocalActor();void* p=LocalInfantryAccess::currentLocalPlayer();
 void* w=0;void* z=0;
 if(!player||!actor||!weapon||p!=(void*)player||a!=(void*)actor||
    !LensSelectedContext(a,p,w,z,true)||w!=(void*)weapon)return 0;
 static const char scar[]="vc_bf4_scarh";
 u32 length=0;const char* name=WeaponProfileTemplateName(w,length);
 if(!name||length!=sizeof(scar)-1)return 0;
 for(u32 i=0;i<length;++i)if(WeaponProfile::Fold(name[i])!=scar[i])return 0;
 u32 sight=1;
 if(DefaultSideGraphCurrent()&&DefaultSideVisualZoomReady()&&!default_side.presentationOnly&&default_side.actor==a&&default_side.weapon==w&&
    (default_side.motion.side||default_side.motion.lowering>0)&&!DefaultSidePendingScopeHandoff()){
  if(!DefaultSideLive()||!default_side.motion.side)return 0;
  sight=2;
 }
 return p==LocalInfantryAccess::currentLocalPlayer()&&a==LensLocalActor()&&inspect_weapon(a)==w&&
        field<void*>(w,0x18c)==z&&field<u32>(z,0xc)?sight:0u;
}
static float DefaultSideVisualMovementScale(void* context){
 if(default_side.presentationOnly||default_side.nativeOnly||!DefaultSideGraphCurrent()||!DefaultSideVisualZoomReady()||!default_side.owns||!default_side.motion.side||default_side.motion.phase<=0||SlideP1::state.mode==SlideP1::Active||context!=default_side.contract.context)return 1.0f;
 float scale=default_side.contract.movementVisualScale;return scale>0&&scale<=100?scale:1.0f;
}
static bool DefaultSideHipConsumers(void* actor){return !default_side.presentationOnly&&!default_side.nativeOnly&&SlideP1::state.mode!=SlideP1::Active&&actor&&actor==default_side.actor&&DefaultSideGraphCurrent()&&DefaultSideVisualZoomReady()&&default_side.owns&&default_side.motion.side&&default_side.motion.phase>0;}
static float DefaultSideRatio(float base,float aimed){
 if(!(base>.05f&&base<3&&aimed>.05f&&aimed<3))return 0;
 float baseHalf=base*.5f,aimHalf=aimed*.5f,b,a;
 __asm {fld baseHalf
  fptan
  fstp st(0)
  fstp b
  fld aimHalf
  fptan
  fstp st(0)
  fstp a
 }
 return a>0?b/a:0;
}
static bool DefaultSideMapFov(void* player,float& target,float& duration){
 if(default_side.presentationOnly||!DefaultSideGraphCurrent())return false;
 void* p=LocalInfantryAccess::currentLocalPlayer();if(player!=p||!PlayerFovAccess::validPlayerFovPath(p))return false;
 void* z=DefaultSideZoomComponent(default_side.weapon);if(!z)return false;
 const u32 level=DefaultSideConsumerZoom(z);if(level>1)return false;
 if(!level){if(default_side.nativeOnly)return false;if(default_side.owns)duration=DefaultSideDuration(0)*default_side.motion.phase*2;return true;}
 // Retain the main FOV alongside the displayed native scope. As with the
 // weapon HUD, an input edge alone does not exchange the visible models.
 if(!default_side.motion.side||DefaultSidePendingScopeHandoff())return true;
 float native;if(!AimFovFactor(z,level,native))return true;
 float mapped;
 const u32 configured=WeaponProfileSideZoomFovMilli(default_side.weapon);
 if(DefaultSideMultiLevelHipFov(configured,zoom_level_count(z))){
  // FB-03: a multi-level main sight without an explicit side FOV returns to
  // 1x (hip FOV) in generic SIDE instead of inheriting the current main FOV.
  if(!target)return true;
  mapped=PlayerFovAccess::resolveNativeFov(p,0);
  if(!(mapped>0))return true;
 }else if(AimProfileSideFov(default_side.weapon,native,mapped)){
  if(!target)return true;
 }else{
  float base=PlayerFovAccess::resolveNativeFov(p,0),main=PlayerFovAccess::resolveNativeFov(p,native);
  float ratio=DefaultSideRatio(base,main);if(!(ratio>0&&ratio<=1000))return true;
  mapped=UnifiedMagnifiedFov(base,DefaultSidePolicy::Magnification(ratio,RuntimeConfig.defaultSideMaxMagnificationPermille));
  if(!(mapped>0))return true;
 }
 target=mapped;float left=.5f-default_side.motion.phase;if(left<0)left=-left;duration=DefaultSideDuration()*left*2;
 return true;
}
static bool DefaultSideFovHandover(){
 if(default_side.presentationOnly||!DefaultSideLive())return false;
 void* z=DefaultSideZoomComponent(default_side.weapon);void* p=LocalInfantryAccess::currentLocalPlayer();float native;
 if(z&&p&&PlayerFovAccess::validPlayerFovPath(p)&&DefaultSideConsumerZoom(z)==1&&AimFovFactor(z,1,native))
 {
   if(DefaultSidePendingScopeHandoff())return true;
  const float target=default_side.motion.side&&DefaultSideGraphCurrent()?.5f:1.f;
  float remaining=target-default_side.motion.phase;if(remaining<0)remaining=-remaining;
  SlideP1PlayerFov(p,0,native,DefaultSideDuration(target)*remaining*2);
 }
 return true;
}
