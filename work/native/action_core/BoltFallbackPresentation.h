#pragma once
#include "AdsActionDepth.h"
#include "BoltFallbackBlend.h"
#include "GripSpace.h"
// Missing-ADS-shift fallback. Native normal32 still owns time, events, priority
// and the one animation instance. Only the synchronous displayed locals borrow
// an aim-space baseline. No weapon name, asset mutation, or gameplay clock.
struct BoltFallbackCache {
 ActionOwnerSession owner;void *actor,*weapon,*context,*skeleton,*pose,*defs,*trigger,*bundle,*callback,*hipAsset,*aimAsset;
 void* shift;GripSpace::Layout hipStorage,aimStorage,shiftStorage;bool rootOnly;
 u32 valid;PoseMatrix hip[70],aim[70];u8 bones[70];
};
struct BoltFallbackShown {
 void *actor,*weapon,*context,*skeleton,*pose,*defs;u32 valid,at,serial,rawHash,pending,last,interval;PoseMatrix previousRoot,bone[69];
};
struct BoltFallbackReceipt {
 ActionOwnerSession owner;void *actor,*weapon,*context,*skeleton,*pose,*defs,*trigger,*bundle,*instance;
 u32 sightProof,sightSerial,sightSince;int sightEntry,sightStatus;bool sightPending,holdGrip,routeKnown,lastSide;
 bool armsChecked,hiddenHands;u32 armsStance;
 ActionInertia::Tangent tangent;
 u32 valid,hasEntry,entryLast;float elapsed,aimPhase,aimFrom,aimTarget;PoseMatrix entry[69];PresentationTime::State entryClock,aimClock;BoltFallbackLift entryLift;
};
static BoltFallbackCache bolt_fallback_cache={0};
static BoltFallbackShown bolt_fallback_shown={0},bolt_fallback_pending={0};
static BoltFallbackReceipt bolt_fallback_receipt={0};
static PoseMatrix bolt_fallback_output[69];static BoltFallbackLift bolt_fallback_next_lift;
static void BoltFallbackCopyEntry(BoltFallbackReceipt& r){
 r.entryLast=bolt_fallback_shown.last;
 r.tangent.capture(bolt_fallback_shown.previousRoot,bolt_fallback_shown.bone[0],
                   bolt_fallback_shown.interval,(float)RootReloadBlendMs());
 for(u32 i=0;i<r.entryLast;i++){
  r.entry[i]=bolt_fallback_shown.bone[i];r.entryLift.valid[i]=0;
 }
}
static void BoltFallbackAbort(){bolt_fallback_receipt.valid=bolt_fallback_receipt.hasEntry=0;bolt_fallback_shown.valid=0;bolt_fallback_pending.pending=0;bolt_fallback_cache.valid=0;}
static bool BoltFallbackOwner(void* actor,void* weapon,void* context,bool aiming){
 if(RuntimeConfig.aimMode>2||!actor||local_actor()!=actor||!weapon||inspect_weapon(actor)!=weapon||!AdsReloadEnabledFor(weapon)||
    !LocalInfantryAccess::aliveAndControlled(actor)||!field<u8>(weapon,0x1cc)||field<void*>(actor,0x1f4)||field<u32>(actor,0x2b8)||
    EquipmentReloadBlockedFor(actor,weapon))return false;
 void* ac=field<void*>(weapon,0x1a4);void* z=field<void*>(weapon,0x18c);void* ammo=reload_ammo(weapon);
 if(!ac||field<void*>(ac,0)!=engine<void*>(0x8f6ca0)||field<void*>(ac,4)!=context||!z||field<void*>(z,0)!=engine<void*>(0x8f58f8)||
    !bolt_template(z)||!ammo||field<u32>(ammo,0x3c)>=2)return false;
 void* temp=field<void*>(ac,0x10);void* control=(u8*)actor+0x154;void* cv=field<void*>(control,0);
 if(!temp||!field<u8>(temp,0x10)||!field<u32>(temp,0x18)||!cv||!field<void*>(cv,0xf8)||method<BoolMethod>(control,0xf8)(control))return false;
 return !aiming||(have_input&&(!RuntimeConfig.aimMode||aim_held)&&field<u32>(z,0xc)==1);
}
static bool BoltFallbackGraph(const DefaultSideContract& cap,void*& shift,void*& bundle,void*& callback){
 shift=bundle=callback=0;u32 rb=0,rn=0;
 if(!DefaultSideVector(cap.root,0x18,rb,rn)||rn!=2)return false;
 void* zoom=((void**)rb)[0];void* normal=((void**)rb)[1];
 if(!zoom||field<void*>(zoom,0)!=engine<void*>(0x941c60)||!BoltShiftBranch(normal,shift,bundle)||!RootSingleAnimation(bundle)||bundle==cap.transition)return false;
 // Bounded recursive absence proof. An existing malformed/conditional32 is
 // not "missing". Dispatch reachability is narrower: a direct mounted
 // MessageTrigger is unconditionally visited by this zoom GenericTrigger.
 struct Work{void* node;u32 zoom;};Work todo[64];Work seen[64];u32 count=2,visited=0;todo[0]={zoom,1};todo[1]={normal,0};
 while(count){Work work=todo[--count];void* node=work.node;if(!node)return false;
  if(work.zoom&&node==shift)return false; // shared normal32 is already a mounted zoom32
  bool duplicate=false;
  for(u32 i=0;i<visited;i++)if(seen[i].node==node&&seen[i].zoom==work.zoom)duplicate=true;if(duplicate)continue;
  if(visited==64)return false;seen[visited++]=work;
  void* vt=field<void*>(node,0);
  if(vt!=engine<void*>(0x941408)&&vt!=engine<void*>(0x941610)&&vt!=engine<void*>(0x941c60)&&vt!=engine<void*>(0x941cb0)&&
     vt!=engine<void*>(0x9415c0)&&vt!=engine<void*>(0x941468)&&vt!=engine<void*>(0x941570))return false;
  if(node!=shift&&(vt==engine<void*>(0x941408)||vt==engine<void*>(0x941610))&&(field<u32>(node,0x30)&32))return false;
  u32 bb=0,bn=0;if(!DefaultSideVector(node,8,bb,bn))return false;
  for(u32 i=0;i<bn;i++)if(node!=shift&&((void**)bb)[i]==bundle)return false; // native Play reuses by bundle, retaining its old trigger
  u32 b=0,n=0;if(!DefaultSideVector(node,0x18,b,n)||count+n>64)return false;
  for(u32 i=0;i<n;i++){void* child=((void**)b)[i];if(node==zoom&&child&&field<void*>(child,0)==engine<void*>(0x941408)&&field<u32>(child,0x30)==1)callback=child;todo[count++]={child,work.zoom};}
 }
 return callback!=0;
}
static bool BoltFallbackClip(void* clip){
 // The native shift plays on its own; sparse tracks can retain their base pose.
 if(!clip||!field<u8>(clip,0)||field<int>(clip,0x24)!=-1)return false;
 const u32 count=field<u32>(clip,0x28);
 const auto* tracks=field<const unsigned short*>(clip,0x2c);
 constexpr u32 bones=70;
 if(!count||count>bones||!tracks)return false;
 bool present[bones]={};
 for(u32 i=0;i<count;i++){
  const u32 bone=tracks[i];
  if(bone>=bones||present[bone])return false;
  present[bone]=true;
 }
 return present[0]&&present[1]&&present[54];
}
static bool BoltFallbackPrepare(void* weapon){
 void* actor=local_actor();void* ac=weapon?field<void*>(weapon,0x1a4):0;void* context=ac?field<void*>(ac,4):0;
 if(!BoltFallbackOwner(actor,weapon,context,false)){BoltFallbackAbort();return false;}
 void* skeleton=field<void*>(actor,0x288);if(!skeleton||!RootSkeletonProfile(skeleton))return false;
 DefaultSideContract cap;if(!DefaultSideCapability(weapon,cap)||cap.context!=context)return false;
 void *trigger=0,*bundle=0,*callback=0;if(!BoltFallbackGraph(cap,trigger,bundle,callback))return false;
 void* aim=DefaultSideAnimation(cap.idle);
 if(!aim)aim=DefaultSideRepeatedAdsIdle(cap.idle,context);
 void* hip=cap.hipAnimation;void* clip=RootSingleAnimation(bundle);
 if(!DefaultSideQueueAssets(hip,aim,70)||!BoltFallbackClip(clip))return false;
 BoltFallbackCache& c=bolt_fallback_cache;
 if(c.valid&&c.actor==actor&&c.weapon==weapon&&c.context==context&&c.skeleton==skeleton&&c.pose==field<void*>(skeleton,4)&&c.defs==field<void*>(skeleton,8)&&
    c.trigger==trigger&&c.bundle==bundle&&c.callback==callback&&c.hipAsset==hip&&c.aimAsset==aim&&c.shift==clip&&
    c.hipStorage==GripSpace::layout(hip)&&c.aimStorage==GripSpace::layout(aim)&&
    c.shiftStorage==GripSpace::layout(clip)&&ActionOwnerLive(c.owner,actor,weapon))return true;
 BoltFallbackAbort();
 if(!ActionOwnerCapture(c.owner,actor,weapon))return false;
 c.actor=actor;c.weapon=weapon;c.context=context;c.skeleton=skeleton;c.pose=field<void*>(skeleton,4);c.defs=field<void*>(skeleton,8);
 c.trigger=trigger;c.bundle=bundle;c.callback=callback;c.hipAsset=hip;c.aimAsset=aim;
 c.hipStorage=GripSpace::layout(hip);c.aimStorage=GripSpace::layout(aim);
 c.shift=clip;c.shiftStorage=GripSpace::layout(clip);c.rootOnly=GripSpace::shortChain(c.defs);
 for(u32 bone=0;bone<70;bone++){
  bool h=RootReadAssetFrame(hip,bone,0,&c.hip[bone]);bool a=RootReadAssetFrame(aim,bone,0,&c.aim[bone]);c.bones[bone]=h&&a;
  if(bone>1&&bone<54&&h!=a)c.rootOnly=true;
  if(!c.rootOnly&&GripSpace::segment(bone)&&h&&a){
   PoseMatrix start;
   if(GripSpace::conflict(c.hip[bone],c.aim[bone])||
      (RootReadAssetFrame(clip,bone,0,&start)&&GripSpace::conflict(start,c.hip[bone])))c.rootOnly=true;
  }
 }
 if(!c.bones[0]||!c.bones[1]||!c.bones[54])return false;
 c.valid=1;return true;
}
static bool BoltFallbackCacheLive(){
 BoltFallbackCache& c=bolt_fallback_cache;
 if(!c.valid)return false;
 bool live=BoltFallbackOwner(c.actor,c.weapon,c.context,false)&&ActionOwnerLive(c.owner,c.actor,c.weapon)&&
  field<void*>(c.actor,0x288)==c.skeleton&&field<void*>(c.skeleton,4)==c.pose&&field<void*>(c.skeleton,8)==c.defs;
 if(!live)BoltFallbackAbort();return live;
}
static bool BoltFallbackFresh(){
 BoltFallbackCache& c=bolt_fallback_cache;BoltFallbackShown& s=bolt_fallback_shown;
 return BoltFallbackCacheLive()&&s.valid&&clock_ms()-s.at<=100&&s.actor==c.actor&&s.weapon==c.weapon&&s.context==c.context&&
  s.skeleton==c.skeleton&&s.pose==c.pose&&s.defs==c.defs;
}
static bool BoltFallbackContributes(void* context,float* weight=0){
 BoltFallbackReceipt& r=bolt_fallback_receipt;
 if(!r.valid||r.context!=context)return false;
 if(!BoltFallbackOwner(r.actor,r.weapon,context,false)||!ActionOwnerLive(r.owner,r.actor,r.weapon)||
    field<void*>(r.actor,0x288)!=r.skeleton||field<void*>(r.skeleton,4)!=r.pose||field<void*>(r.skeleton,8)!=r.defs){BoltFallbackAbort();return false;}
 void* actual=0;if(!RootPlayedMember(context,r.bundle,r.instance,actual)||actual!=r.trigger){r.valid=r.hasEntry=0;return false;}
 float elapsed=field<float>(r.instance,0x10),a=field<float>(r.instance,0x28),b=field<float>(r.instance,0x24),d=field<float>(r.instance,0x20),seconds=field<float>(r.bundle,0x1c);
 if(!(a>=0&&a<=1.01f&&b>0&&b<=1.01f&&d>0&&d<=1.01f))return false;float w=a*b*d;
 if(!(elapsed>=0&&elapsed<=seconds+.1f&&elapsed+.001f>=r.elapsed&&w>=0&&w<=1.01f)){r.valid=r.hasEntry=0;return false;}
 if(!(w>.00001f||(elapsed<seconds&&field<u8>(r.instance,0x34)))){r.valid=r.hasEntry=0;return false;}
 r.elapsed=elapsed;if(weight)*weight=w>1?1:w;return true;
}
static bool BoltFallbackKeepZoom(void* weapon){
 if(!BoltFallbackPrepare(weapon))return false;BoltFallbackCache& c=bolt_fallback_cache;
 void* ac=field<void*>(weapon,0x1a4);
 bool cycle=field<u8>(ac,0x14)||field<u32>(ac,0x18)||(field<u32>(c.context,0x10)&32)||BoltFallbackContributes(c.context);
 return cycle&&BoltFallbackOwner(c.actor,weapon,c.context,true)&&BoltFallbackFresh();
}
static bool BoltFallbackContextEligible(void* context){
 BoltFallbackCache& c=bolt_fallback_cache;
 return context&&c.context==context&&BoltFallbackCacheLive();
}
static bool BoltFallbackRouteTarget(void* incoming,void* context,void*& trigger,void*& bundle){
 BoltFallbackCache& c=bolt_fallback_cache;
 if(incoming!=c.callback||context!=c.context||!(field<u32>(context,8)&4)||!BoltFallbackKeepZoom(c.weapon))return false;
 trigger=c.trigger;bundle=c.bundle;return true;
}
static void BoltFallbackObservePlayback(void* context,void* trigger,void* bundle){
 BoltFallbackCache& c=bolt_fallback_cache;void* head=field<void*>(context,0x60);u32 count=field<u32>(context,0x64);
 if(!head||count>128||!BoltFallbackFresh())return;
 void* node=field<void*>(head,0);void* instance=0;
 for(u32 i=0;i<count;i++){if(!node||node==head)return;void* p=field<void*>(node,8);node=field<void*>(node,0);
  if(p&&field<void*>(p,8)==bundle&&field<void*>(p,0xc)==trigger){if(instance)return;instance=p;}}
 if(node!=head||!instance)return;
 void* actual=0;if(!RootPlayedMember(context,bundle,instance,actual)||actual!=trigger)return;
 float elapsed=field<float>(instance,0x10);if(!(elapsed>=0&&elapsed<field<float>(bundle,0x1c)))return;
 BoltFallbackReceipt& r=bolt_fallback_receipt;
 // Native may keep the same still-running member without restarting it.
 // Do not turn that into a second visual entrance or invent a new event epoch.
 if(r.valid&&r.instance==instance&&r.context==context&&r.trigger==trigger&&r.bundle==bundle&&r.skeleton==c.skeleton&&r.pose==c.pose&&r.defs==c.defs&&elapsed>=r.elapsed&&ActionOwnerLive(r.owner,c.actor,c.weapon))return;
 r.valid=0;r.holdGrip=false;r.routeKnown=false;r.armsChecked=r.hiddenHands=false;if(!ActionOwnerCapture(r.owner,c.actor,c.weapon))return;
 r.actor=c.actor;r.weapon=c.weapon;r.context=context;r.skeleton=c.skeleton;r.pose=c.pose;r.defs=c.defs;
 r.trigger=trigger;r.bundle=bundle;r.instance=instance;r.elapsed=elapsed;r.hasEntry=1;
 r.sightProof=r.sightSerial=0;r.sightEntry=r.sightStatus=0;r.sightPending=true;r.sightSince=clock_ms();
 BoltFallbackCopyEntry(r);
 PresentationTime::Begin(r.entryClock,clock_ms());r.aimPhase=r.aimFrom=r.aimTarget=1;PresentationTime::Begin(r.aimClock,clock_ms());r.valid=1;
}
#include "BoltFallbackRoute.h"
static bool BoltFallbackMechanical(void* context){return BoltFallbackContributes(context);}
static bool BoltFallbackApply(void* skeleton,void* actor,u32 caller,bool* sideSample=0,GunParts::Align alignParts=nullptr){
 if(sideSample)*sideSample=false;
 BoltFallbackCache& c=bolt_fallback_cache;BoltFallbackReceipt& r=bolt_fallback_receipt;float weight=0;
 if(!DisplayPoseCanEvaluate()||display_scope.skeleton!=skeleton||caller!=(u32)RootHierarchyReturnAddress||actor!=r.actor||skeleton!=r.skeleton||
    !RootSkeletonProfile(skeleton)||!BoltFallbackCacheLive()||c.context!=r.context||!BoltFallbackContributes(r.context,&weight)||GestureOwnsPresentation())return false;
 u8* pose=(u8*)c.pose;bool side=DefaultSideGraphCurrent()&&DefaultSideVisualZoomReady()&&default_side.owns&&default_side.weapon==c.weapon&&!DefaultSidePresentationKeepsScope();
 if(side&&(!DefaultSideMechanicalBatchReady(skeleton,pose)||!DefaultSideBasis()))return false;
 u32 hash=RootBytesHash(pose,70*72);PoseMatrix camera;for(u32 j=0;j<16;j++)camera.a[j]=field<float>(pose,j*4);if(!PoseRigid(camera))return false;
 // Reuse the guarded, unpublished output slots for targets, then replace
 // each slot with its shown result below. Keep only camera0 on the stack:
 // a 70-matrix local array requires the unavailable CRT stack-probe helper.
 // DisplayPoseCanEvaluate admits only the locked outer owner thread; nested
 // or foreign-thread evaluations cannot touch this existing scratch buffer.
 const bool rootOnly=r.holdGrip||c.rootOnly||GripSpace::shortChain(c.defs)||GripSpace::anchorMismatch(c.hip,c.bones,pose);
 u32 last=rootOnly?54:69;
 PoseMatrix targetCamera;for(u32 bone=0;bone<=last;bone++){
  PoseMatrix& target=bone?bolt_fallback_output[bone-1]:targetCamera;
  if(!c.bones[bone]||(rootOnly&&bone>1&&bone<54))continue;
  target=c.aim[bone];
  if(side&&!DefaultSideCachedBone(bone,target)){
   if(bone<=54)return false;
   last=54;break;
  }
 }
 // Explicit user unADS stays native. Its authored transition is never held:
 // presentation follows the live current level, not a retained aim flag.
 bool aimed=field<u32>(field<void*>(c.weapon,0x18c),0xc)!=0;
 const bool switched=r.routeKnown&&side!=r.lastSide;
 // A SIDE switch need not generate a zoom edge. Rebase the existing single
 // entrance from the last restored contribution rather than adding a filter.
 if(switched||(!side&&(aimed?1.f:0.f)!=r.aimTarget)){
  r.hasEntry=BoltFallbackFresh()?1:0;
  if(r.hasEntry){BoltFallbackCopyEntry(r);PresentationTime::Begin(r.entryClock,clock_ms(),display_scope.serial,true);}
 }
 if(!side){
  float desired=aimed?1.0f:0.0f;
  if(desired!=r.aimTarget){
   r.aimFrom=r.aimPhase;r.aimTarget=desired;PresentationTime::Begin(r.aimClock,clock_ms(),display_scope.serial,true);
  }
  r.aimPhase=r.aimFrom+(r.aimTarget-r.aimFrom)*RootSmooth(PresentationTime::Elapsed(r.aimClock,clock_ms(),display_scope.serial,true)/(float)RootReloadBlendMs());
  for(u32 bone=0;bone<=last;bone++)if(c.bones[bone]&&(!rootOnly||bone<=1||bone==54)){PoseMatrix& target=bone?bolt_fallback_output[bone-1]:targetCamera;target=RootArmInterpolate(c.hip[bone],c.aim[bone],r.aimPhase);}
 }
 PoseMatrix baseRoot=PoseMul(c.hip[1],PoseInv(c.hip[0])),baseGun=c.hip[54];
 PoseMatrix aimRoot=PoseMul(bolt_fallback_output[0],PoseInv(targetCamera));
 if(!side){PoseMatrix baseCamera=RootArmInterpolate(targetCamera,c.hip[0],weight);
  baseRoot=PoseMul(RootArmInterpolate(bolt_fallback_output[0],c.hip[1],weight),PoseInv(baseCamera));baseGun=RootArmInterpolate(bolt_fallback_output[53],baseGun,weight);}
 const PoseMatrix targetGun=PoseMul(bolt_fallback_output[53],aimRoot);
 PoseMatrix correction=PoseMul(PoseInv(PoseMul(baseGun,baseRoot)),targetGun);
 bolt_fallback_next_lift=r.entryLift;
 const float age=PresentationTime::Elapsed(r.entryClock,clock_ms(),display_scope.serial,true);
 const float entry=ActionInertia::ease(age/(float)RootReloadBlendMs());
 GunParts::Basis parts;
 for(u32 bone=1;bone<=last;bone++){
  if(rootOnly&&bone!=1&&bone!=54)continue;
  PoseMatrix raw;for(u32 j=0;j<16;j++)raw.a[j]=field<float>(pose,bone*72+j*4);if(!PoseRigid(raw)){if(bone<=54)return false;last=54;break;}
  PoseMatrix shown=bone==1?PoseMul(PoseMul(PoseMul(raw,PoseInv(camera)),correction),camera):raw;
  if(bone==54&&!rootOnly)parts.bind(raw,c.hip[54],bolt_fallback_output[53]);
  const bool bridge=entry<1&&r.hasEntry&&bone<=r.entryLast;
  if(bone>54&&(side||(entry<1&&r.hasEntry&&r.entryLast>=54))){
   const auto relative=parts.local(raw);
   shown=relative;
   if(side&&c.bones[bone]){
    const auto adapted=parts.transfer(relative,c.hip[bone],bolt_fallback_output[bone-1]);
    shown=RootArmInterpolate(adapted,relative,weight);
   }
   if(bridge){
    const auto from=PoseMul(r.entry[bone-1],PoseInv(r.entry[53]));
    if(!BoltFallbackBridge(from,shown,entry,bone-1,bolt_fallback_next_lift,shown)){last=54;break;}
   }
   shown=PoseMul(shown,bolt_fallback_output[53]);
   if(!PoseRigid(shown)){last=54;break;}
   bolt_fallback_output[bone-1]=shown;
   continue;
  }
  if(side&&c.bones[bone]){
   PoseMatrix adapted=bone==1?PoseMul(DefaultSideChangeBasis(PoseMul(raw,PoseInv(camera)),PoseMul(c.hip[1],PoseInv(c.hip[0])),aimRoot),camera):DefaultSideChangeBasis(raw,c.hip[bone],bolt_fallback_output[bone-1]);
   shown=RootArmInterpolate(adapted,shown,weight);
  }
  if(bridge){
   PoseMatrix from=bone==1?PoseMul(r.entry[0],camera):r.entry[bone-1];
   if(!BoltFallbackBridge(from,shown,entry,bone-1,bolt_fallback_next_lift,shown)){
    if(bone<=54)return false;
    last=54;break;
   }
   if(bone==1&&age<r.tangent.span){
    PoseMatrix relative=PoseMul(shown,PoseInv(camera));
    if(r.tangent.offset(relative,age))shown=PoseMul(relative,camera);
   }
  }
  bolt_fallback_output[bone-1]=shown;
 }
 // Carry the same camera-relative gun endpoint through Root1. Keep the
 // live bolt, attachments and both hands, including through the entry fade.
 if(rootOnly){
  if(!GripSpace::follow(field<PoseMatrix>(pose,54*72),bolt_fallback_output[53],bolt_fallback_output[0]))return false;
  last=1;
 }
 const float depthGain=(side?1.f:r.aimPhase)*(r.hasEntry?entry:1.f);
 if(depthGain>0)AdsActionDepth::constrain(bolt_fallback_output[0],last==1?field<PoseMatrix>(pose,54*72):bolt_fallback_output[53],camera,targetGun.a[14],depthGain);
 if(!GripSpace::guard(pose,camera,bolt_fallback_output,last,side))return false;
 if(alignParts&&aimed&&!side&&!default_side.owns)
  alignParts(actor,c.weapon,r.instance,r.sightSince,bolt_fallback_output,last);
 bool published=BoltFallbackCacheLive()&&BoltFallbackContributes(r.context)&&
  (last==69?DisplaySidePublish(skeleton,pose,c.defs,hash,bolt_fallback_output):
            DisplayLocalsPublish(skeleton,pose,c.defs,hash,1,last,bolt_fallback_output));
 if(published){
  // Do not carry an unsubmitted attachment arc into the next frame.
  if(!rootOnly&&r.hasEntry&&last<r.entryLast)r.entryLast=last;
  r.routeKnown=true;r.lastSide=side;
  r.holdGrip=last==1;r.entryLift=bolt_fallback_next_lift;
  if(sideSample)*sideSample=side;
 }
 return published;
}
// Native zoom_shift and missing-shift fallback are mutually exclusive.
// Both sample before SIDE's common lower/roll stage and commit on restore.
static void BoltAimRemember(void*,void*,u32);
static void BoltAimCommit(void*,u32);
static PoseMatrix BoltPreLowerRoot(void* skeleton,void* pose,void* defs){
 PoseMatrix m=field<PoseMatrix>(pose,72);
 if(lower_temporary.active&&lower_temporary.skeleton==skeleton&&lower_temporary.pose==pose&&
    lower_temporary.definition==defs&&lower_temporary.thread==DisplayPoseThread())
  for(u32 j=0;j<16;j++)m.a[j]=lower_temporary.original[j];
 return m;
}
// Stage only the pose actually submitted by this hierarchy. Commit it only
// after the same scope restores its raw matrices. No raw cache is called ADS.
static u32 BoltFallbackRawHash(void* skeleton,void* actor,u32 caller){
 if(!skeleton||!actor||actor!=local_actor()||field<void*>(actor,0x288)!=skeleton||!DisplayPoseCanEvaluate()||display_scope.skeleton!=skeleton||
    caller!=(u32)RootHierarchyReturnAddress||!RootSkeletonProfile(skeleton))return 0;
 return RootBytesHash(field<u8*>(skeleton,4),70*72);
}
static void BoltFallbackRemember(void* skeleton,void* actor,u32 caller,u32 rawHash){
 BoltFallbackShown& p=bolt_fallback_pending;p.pending=0;
 if(!rawHash||!actor||!DisplayPoseCanEvaluate()||display_scope.skeleton!=skeleton||caller!=(u32)RootHierarchyReturnAddress||actor!=local_actor())return;
 BoltAimRemember(skeleton,actor,display_scope.serial);
 if(!BoltFallbackPrepare(inspect_weapon(actor))||!BoltFallbackCacheLive())return;
 BoltFallbackCache& c=bolt_fallback_cache;if(skeleton!=c.skeleton)return;
 PoseMatrix camera;for(u32 j=0;j<16;j++)camera.a[j]=field<float>(c.pose,j*4);if(!PoseRigid(camera))return;
 // The SIDE roll/lower writer consumes the bolt pose later. Record its
 // input instead of applying that correction a second time on the next entry.
 p.last=69;
 for(u32 bone=1;bone<=p.last;bone++){
  PoseMatrix m=bone==1?BoltPreLowerRoot(skeleton,c.pose,c.defs):field<PoseMatrix>(c.pose,bone*72);
  if(!PoseRigid(m)){if(bone<=54)return;p.last=54;break;}
  p.bone[bone-1]=bone==1?PoseMul(m,PoseInv(camera)):m;
 }
 p.actor=actor;p.weapon=c.weapon;p.context=c.context;p.skeleton=skeleton;p.pose=c.pose;p.defs=c.defs;p.at=clock_ms();p.serial=display_scope.serial;p.rawHash=rawHash;p.pending=1;p.valid=1;
}
static void BoltFallbackCommit(void* skeleton,u32 serial){
 BoltAimCommit(skeleton,serial);
 BoltFallbackShown& p=bolt_fallback_pending;
 if(!p.pending||p.skeleton!=skeleton||p.serial!=serial||!BoltFallbackCacheLive()||
    field<void*>(skeleton,4)!=p.pose||field<void*>(skeleton,8)!=p.defs||RootBytesHash((u8*)p.pose,70*72)!=p.rawHash)return;
 // Cache invalidation retires the last sample on every owner, rig or
 // asset change. Never estimate velocity from a failed/foreign scope.
 p.interval=bolt_fallback_shown.valid?p.at-bolt_fallback_shown.at:0;
 if(p.interval)p.previousRoot=bolt_fallback_shown.bone[0];
 bolt_fallback_shown=p;p.pending=0;
}
