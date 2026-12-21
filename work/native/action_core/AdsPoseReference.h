#pragma once
// Mounted and detached idle clips share the same read-only sampling contract.
// Only generic reload may use a confirmed transition endpoint as a root basis.
namespace AdsPoseReference {
enum Source : u32 { None, Mounted, Detached, Repeated, ConfirmedEndpoint };
static u32 source,aimEpoch=1;
static void* idleClip(void* idle,void* context,u32& kind){
 void* clip=RootSingleAnimation(idle);
 if(clip){if(!kind)kind=Mounted;return clip;}
 clip=DefaultSideRepeatedAdsIdle(idle,context);
 kind=clip?Repeated:None;
 return clip;
}
static void* genericClip(void* context,bool side,void* overrideIdle,u32& kind,void** mounted=nullptr){
 void* idle=0;
 kind=None;
 if(!RootAuthoredAdsIdle(context,side,overrideIdle,idle)){
  bool detached=false;
  idle=RootMountedAdsIdle(context,&detached);
  if(detached)kind=Detached;
 }
 if(mounted)*mounted=idle;
 return idleClip(idle,context,kind);
}
static u32 sample(void* clip,u32 frame,PoseMatrix& camera,PoseMatrix& root,PoseMatrix& mesh,u32 meshSlot=54){
 u32 mask=0;
 if(RootReadAssetFrame(clip,0,frame,&camera))mask|=1;
 if(RootReadAssetFrame(clip,1,frame,&root))mask|=2;
 if(RootReadAssetFrame(clip,meshSlot,frame,&mesh))mask|=4;
 return mask;
}
struct Stable {
 void *actor,*weapon,*context,*skeleton,*pose,*definition,*transition,*storage,*renderer;
 u32 epoch,stance,level,actorEpoch,weaponEpoch,first,last,count,serial;
 PoseMatrix anchor;
};
static Stable stable={};
static void* pending=nullptr;
static void* lastProbeContext=nullptr;
static u32 lastProbeTime,lastProbeEpoch;
static bool nearPose(const PoseMatrix& a,const PoseMatrix& b){
 float delta=0,rotation=0;
 for(u32 i=0;i<3;i++){
  float x=a.a[12+i]-b.a[12+i];delta+=x*x;
  for(u32 j=0;j<3;j++){float y=a.a[4*i+j]-b.a[4*i+j];rotation+=y*y;}
 }
 return delta<=.000025f&&rotation<=.00060922f; // 5 mm, 1 degree
}
static bool same(void* actor,void* weapon,void* c,void* sk,void* z){
 auto& s=stable;
 void* renderer=field<void*>(weapon,0x38);
 return s.count&&s.epoch==aimEpoch&&s.actor==actor&&s.weapon==weapon&&s.context==c&&
  s.skeleton==sk&&s.pose==field<void*>(sk,4)&&s.definition==field<void*>(sk,8)&&
  s.stance==field<u32>(c,4)&&s.level==field<u32>(z,0xc)&&renderer&&s.renderer==renderer&&
  s.actorEpoch==ActionCoreFrame.facts.actorEpoch&&s.weaponEpoch==ActionCoreFrame.facts.weaponEpoch;
}
// Resolve only native reference records here. Profile substitutions cannot
// prove a match to the current, unmodified hierarchy.
static void* transitionClip(void* bundle){
 if(void* clip=RootSingleAnimation(bundle))return clip;
 return DefaultSideRepeatedClip(bundle);
}
static bool confirmed(void* actor,void* weapon,void* c,void* sk,void* z){
 if(stable.count<3||!same(actor,weapon,c,sk,z))return false;
 void* clip=transitionClip(DefaultSideRootTransition(NativeAimRoot(c)));
 return clip&&clip==stable.transition&&field<void*>(clip,0x40)==stable.storage;
}
// Called before presentation writers, only after a missing idle. No sampling
// during reload, motion layers, input transitions or authored secondary aim.
static void observe(void* actor,void* weapon,void* c,void* sk,void* z,void* ammo,u32 now){
 auto& s=stable;
 void* renderer=field<void*>(weapon,0x38);
 if(!renderer||!z||!ammo||!ActionCoreFrame.facts.actorEpoch||ActionCoreFrame.facts.actor!=(u32)actor||
    field<u32>(z,0xc)!=1||field<u8>(z,0x14)||field<u8>(z,0x16)||
    field<u32>(ammo,0x3c)||field<u32>(c,8)!=4||field<u32>(c,0x64)||DefaultSidePresentationOwns()){
  s.count=0;return;
 }
 if(!same(actor,weapon,c,sk,z)||now-s.last>100||now-s.first>300)s.count=0;
 if(s.count&&s.serial==display_scope.serial)return;
 // An absent or incompatible transition should not be sampled every frame.
 if(!s.count&&lastProbeContext==c&&lastProbeEpoch==aimEpoch&&now-lastProbeTime<100)return;
 auto* pose=field<u8*>(sk,4);
 if(!pose){s.count=0;return;}
 PoseMatrix camera,root,mesh;
 for(u32 j=0;j<16;j++){camera.a[j]=field<float>(pose,4*j);root.a[j]=field<float>(pose,72+4*j);mesh.a[j]=field<float>(pose,54*72+4*j);}
 if(!PoseRigid(camera)||!PoseRigid(root)||!PoseRigid(mesh)){s.count=0;return;}
 PoseMatrix live=PoseMul(PoseMul(mesh,root),PoseInv(camera));
 if(!s.count){
  lastProbeTime=now;lastProbeContext=c;lastProbeEpoch=aimEpoch;
  void* mounted=NativeAimRoot(c);
  void** branches=AuthoredAimPair(mounted,4);
  if(!branches||!branches[0]||!branches[1]||branches[0]==branches[1]||
     field<void*>(branches[0],0)!=engine<void*>(0x941c60))return;
  u32 children,n;if(!DefaultSideVector(branches[0],0x18,children,n)||!n)return;
  for(u32 i=0;i<n;i++){
   void* child=((void**)children)[i];if(!child)return;
   void* type=field<void*>(child,0);
   if(type!=engine<void*>(0x941468)&&type!=engine<void*>(0x941408))return;
  }
  void* bundle=DefaultSideRootTransition(mounted);
  void* clip=transitionClip(bundle);
  if(!clip||field<u8>(bundle,0x29)||field<u8>(bundle,0x2b)||
     field<float>(field<void*>(field<void*>(bundle,4),0),8)!=0)return;
  u32 frames=field<unsigned short>(clip,0x3c);
  if(frames<2||frames>10000||sample(clip,frames-1,camera,root,mesh)!=7)return;
  PoseMatrix target=PoseMul(PoseMul(mesh,root),PoseInv(camera));
  if(!PoseRigid(target)||!nearPose(target,live))return;
  lastProbeContext=nullptr;
  s.actor=actor;s.weapon=weapon;s.context=c;s.skeleton=sk;s.pose=pose;s.definition=field<void*>(sk,8);
  s.transition=clip;s.storage=field<void*>(clip,0x40);s.renderer=renderer;s.epoch=aimEpoch;
  s.stance=field<u32>(c,4);s.level=1;s.actorEpoch=ActionCoreFrame.facts.actorEpoch;s.weaponEpoch=ActionCoreFrame.facts.weaponEpoch;
  s.first=now;s.anchor=target;
 }
 if(!nearPose(s.anchor,live)){s.count=0;return;}
 s.serial=display_scope.serial;s.last=now;
 if(s.count<2)++s.count;else if(now-s.first>=50)s.count=3;
}
}
