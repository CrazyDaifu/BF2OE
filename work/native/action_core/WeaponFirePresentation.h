#pragma once
#include "BafLocalPose.h"
#include "GripSpace.h"
#include "WeaponUnusedAttachmentTracks.h"
// The live native fire instance owns the selected clip, priority, time, fades,
// events and completion. Transport its pose to a different optic baseline only
// when needed, without choosing or restarting a fire instance here.
struct WeaponFireDebugData {u32 samples,shared,hip,main,rejected,poolFull,lastProfile,lastSlot,lastVariant,lastReason;};
extern "C" WeaponFireDebugData WeaponFireDebug={0};
static bool WeaponFireAsset(void* asset){
 if(!asset||!field<u8>(asset,0)||field<int>(asset,0x24)!=-1)return false;
 u32 tracks=field<u32>(asset,0x28),frames=field<unsigned short>(asset,0x3c);
 if(!tracks||tracks>70||frames<2||frames>10000||field<u32>(asset,0x34)>=70||!field<void*>(asset,0x2c)||!field<void*>(asset,0x30)||!field<void*>(asset,0x40)||field<u8>(asset,0x3f)>15)return false;
 float length=field<float>(asset,8),inverse=field<float>(asset,12);return length>.001f&&length<=60&&inverse>0&&inverse<=1000;
}
// A BAF enumerates the bone IDs to enqueue and indexes compressed tracks
// via a separate inverse map. Both must describe the same channel.
static bool WeaponFireTrackMatches(void* asset,u32 bone,u32 track){
 return bone<=field<u32>(asset,0x34)&&track<field<u32>(asset,0x28)&&
        field<unsigned short*>(asset,0x30)[bone]==track&&field<unsigned short*>(asset,0x2c)[track]==bone;
}
static bool WeaponFireMissing(void* asset,u32 bone){
 // Only the rare sparse path needs a scan. A declared but broken reference
 // must not be mistaken for a legitimately absent attachment.
 if(!WeaponFireAsset(asset)||(bone<=field<u32>(asset,0x34)&&field<unsigned short*>(asset,0x30)[bone]!=65535))return false;
 const auto* ids=field<unsigned short*>(asset,0x2c);
 for(u32 i=0;i<field<u32>(asset,0x28);i++)if(ids[i]==bone)return false;
 return true;
}
static bool WeaponFireQueueCurrent(void* skeleton,u32 before,u8* queue,void* asset,float time){
 u32 count=0;
 return !display_scope.locked&&DefaultSideQueueCount(skeleton,count)&&count==before+1&&
        field<u8*>(skeleton,0x3c)+before*28==queue&&field<void*>(queue,4)==asset&&
        !field<void*>(queue,0x14)&&field<float>(queue,8)==time;
}
// 7FCD10 caches time/frame indices in its animation header. Give that original
// native sampler a private HEADER copy: source resources and tracks stay read-only.
// Do not consume camera-noise RNG here; the final native mixer owns that once.
static bool WeaponFireRead(void* asset,u32 bone,float time,PoseMatrix& out){
 if(!WeaponFireAsset(asset)||bone>field<u32>(asset,0x34)||!WeaponFireTrackMatches(asset,bone,field<unsigned short*>(asset,0x30)[bone]))return false;
 u32 header[20];for(u32 i=0;i<20;i++)header[i]=field<u32>(asset,i*4);
 ((float*)header)[5]=-2.0f;header[0x44/4]=0;
 PoseQuat q;float position[3];typedef void (__thiscall* Sample)(void*,u32,float,void*,void*,float);
 engine<Sample>(0x7fcd10)(header,bone,time,&q,position,1.0f);
 return BafLocalPose::decode(q,position,out);
}
static void WeaponFireFinishView(WeaponFirePose::View& view,void* source,u32 tracks,u32 precision){
 for(u32 n=0;n<20;n++)view.asset[n]=0;
 *(u8*)view.asset=1;((float*)view.asset)[2]=1.0f;((float*)view.asset)[3]=1.0f;((float*)view.asset)[5]=-2.0f;
 view.asset[0x24/4]=0xffffffffu;view.asset[0x28/4]=tracks;view.asset[0x2c/4]=(u32)view.ids;view.asset[0x30/4]=(u32)view.map;view.asset[0x34/4]=69;
 *(unsigned short*)((u8*)view.asset+0x3c)=2;*((u8*)view.asset+0x3e)=(u8)tracks;*((u8*)view.asset+0x3f)=(u8)precision;view.asset[0x40/4]=(u32)view.tracks;
 view.asset[0x44/4]=field<u32>(source,0x44);view.asset[0x48/4]=field<u32>(source,0x48);
}
// Joint tracks apply their rotation delta in the parent's axes. With row
// vectors this is target * (base.R^T * raw.R), not raw * base.R^T * target.
// Reuse each row of the rest-frame change for the authored offset vector.
// This retains moving part trajectories, including long hidden offsets.
static PoseMatrix WeaponFireLocalDelta(const PoseMatrix& raw,const PoseMatrix& base,const PoseMatrix& target){
 PoseMatrix out=PoseIdentity();
 for(u32 i=0;i<3;i++){
  const float* t=target.a+4*i;
  const float x=t[0]*base.a[0]+t[1]*base.a[1]+t[2]*base.a[2];
  const float y=t[0]*base.a[4]+t[1]*base.a[5]+t[2]*base.a[6];
  const float z=t[0]*base.a[8]+t[1]*base.a[9]+t[2]*base.a[10];
  for(u32 j=0;j<3;j++)out.a[4*i+j]=x*raw.a[j]+y*raw.a[4+j]+z*raw.a[8+j];
  out.a[12+i]=target.a[12+i]+x*(raw.a[12]-base.a[12])+y*(raw.a[13]-base.a[13])+z*(raw.a[14]-base.a[14]);
 }
 return out;
}
static bool WeaponFireBuildView(WeaponFirePose::View& view,void* source,void* from,void* to,float time,bool completeBases=false,const PoseMatrix* opticBasis=0,void* weapon=0){
 if(!WeaponFireAsset(source)||!WeaponFireAsset(from)||!WeaponFireAsset(to)||!(time>=0&&time<=60))return false;
 PoseMatrix camera,fromCamera,toCamera;float rotations[70][4],positions[70][3];
 if(!WeaponFireRead(source,0,time,camera)||!WeaponFireRead(from,0,0,fromCamera)||!WeaponFireRead(to,0,0,toCamera))return false;
 PoseMatrix outputCamera=opticBasis?toCamera:PoseMul(PoseMul(camera,PoseInv(fromCamera)),toCamera);
 u32 tracks=field<u32>(source,0x28);unsigned short* ids=field<unsigned short*>(source,0x2c);u32 precision=14,partLimit=~0u;
 for(u32 bone=0;bone<70;bone++)view.map[bone]=65535;
 for(u32 n=0;n<tracks;n++){
  u32 bone=ids[n];if(bone>=70||view.map[bone]!=65535||!WeaponFireTrackMatches(source,bone,n))return false;view.ids[n]=(unsigned short)bone;view.map[bone]=(unsigned short)n;
  PoseMatrix raw,base,target,pose;
  if(bone==0)pose=outputCamera; // All three camera samples already validated above.
  else if(!WeaponFireRead(source,bone,time,raw)){
   // mesh6/7 are leaf slots in the verified 1P skeleton. Ignore the source
   // only when the live mesh never uses the slot and the whole rotation is
   // empty. Keep the target pose, including its authored hidden offset.
   if(!weapon||(bone!=59&&bone!=60)||!WeaponEmptyRotationTrack(source,n))return false;
   if(partLimit==~0u)partLimit=WeaponFirstPersonPartLimit(weapon);
   if(!partLimit||bone-54<partLimit||!WeaponFireRead(to,bone,0,pose))return false;
  }else{
   bool haveBase=WeaponFireRead(from,bone,0,base),haveTarget=WeaponFireRead(to,bone,0,target);
   if(completeBases&&(!haveBase||!haveTarget))return false;
   if((bone==1||bone==54)&&(!haveBase||!haveTarget))return false;
   // A private view replaces this whole queue contribution. Preserve the
   // original contribution if any carried arm segment changes scale.
   if(GripSpace::segment(bone)&&((haveBase&&GripSpace::conflict(raw,base))||
                                (haveTarget&&GripSpace::conflict(raw,target))))return false;
   if(opticBasis&&bone==57)pose=PoseMul(raw,*opticBasis);
   else if(haveBase&&haveTarget){
    if(bone==1)pose=PoseMul(PoseMul(PoseMul(PoseMul(raw,PoseInv(camera)),PoseInv(PoseMul(base,PoseInv(fromCamera)))),PoseMul(target,PoseInv(toCamera))),outputCamera);
    else pose=WeaponFireLocalDelta(raw,base,target);
   }else{
    if((!haveBase&&!WeaponFireMissing(from,bone))||(!haveTarget&&!WeaponFireMissing(to,bone)))return false;
    pose=raw; // Keep the current native track when its rest basis is absent.
   }
  }
  if(!PoseRigid(pose))return false;
  BafLocalPose::rotation(pose,rotations[n]);
  for(u32 j=0;j<3;j++){positions[n][j]=pose.a[12+j];while(precision>1&&(positions[n][j]*(float)((1u<<precision)-1u)>32767.0f||positions[n][j]*(float)((1u<<precision)-1u)<-32767.0f))--precision;}
 }
 if(view.map[0]==65535||view.map[1]==65535||view.map[54]==65535||(opticBasis&&view.map[57]==65535))return false;
 for(u32 n=0;n<tracks;n++){
  if(!WeaponFirePose::Encode(view,n,rotations[n],positions[n],precision))return false;
 }
 WeaponFireFinishView(view,source,tracks,precision);
 return true;
}
static void* WeaponFireIdle(void* context,u32 slot,u32 variant,const char* baseline){
 int index=WeaponProfileContextIndex(context);if(index<0)return 0;
 const WeaponProfile::Reference& ref=WeaponProfiles[index].profile.actions[slot];
 return ref.mode==WeaponProfile::Explicit&&!WeaponProfile::SharedPose(WeaponProfiles[index].profile,slot)?WeaponProfileBundle(context,slot,variant,baseline):mcx_named(context,baseline);
}
static bool WeaponFireApplyOwned(void* instance,void* skeleton){
 // GLOBAL lock, not CanEvaluate(): after 7F4D80 clears the input queue its
 // per-bone copies still borrow the view throughout the entire hierarchy.
 if(display_scope.locked||GestureOwnsPresentation()||!instance||!RootSkeletonProfile(skeleton))return false;
 void* actor=local_actor();void* weapon=actor?inspect_weapon(actor):0;void* ac=weapon?field<void*>(weapon,0x1a4):0;
 if(!actor||!weapon||!LocalInfantryAccess::aliveAndControlled(actor)||field<u32>(actor,0x2b8)||field<void*>(actor,0x288)!=skeleton||!field<u8>(weapon,0x1cc)||!ac||field<void*>(ac,0)!=engine<void*>(0x8f6ca0))return false;
 void* context=field<void*>(ac,4);int index=WeaponProfileBinding(weapon,context);
 if(index!=WeaponProfileIdMcx&&index!=WeaponProfileIdMk47)return false;
 if(!DefaultSideMember(context,instance))return false;
 bool mcx=index==WeaponProfileIdMcx;void* bundle=field<void*>(instance,8);void* nativeAsset=DefaultSideNativeAnimation(bundle);
 if(!nativeAsset||field<u8>(bundle,0x29)||field<u8>(bundle,0x2b)||field<u8>(bundle,0x2c)||field<u8>(bundle,0x2d))return false;
 WeaponDedicatedFireRoutes routes={};
 if(!WeaponDedicatedFireMessages(context,routes))return false;
 void* trigger=field<void*>(instance,0xc);
 bool hip=WeaponNativeFireOwns(routes.hip,trigger,bundle),main=WeaponNativeFireOwns(routes.main,trigger,bundle);
 const bool carrier=WeaponNativeFireOwns(routes.side,trigger,bundle);
 if(!hip&&!main&&(!carrier||!WeaponDedicatedFireSharesClip(routes)))return false;
 const u32 posture=field<u32>(context,8)&20;
 const bool side=carrier||(hip&&posture==20);
 void* record=field<void*>(field<void*>(bundle,4),0);if(field<float>(record,8)!=0)return false;
 const u32 slot=main?WeaponProfile::FireMain:WeaponProfile::FireHip;
 const bool live=mcx&&mcx_live(context);
 u32 generation=WeaponProfiles[index].generation,variant=live?mcx_variant(context):0;
 const char* fromName=main?(mcx?"zoom_still":"zoom_normal_still"):"still";
 u32 fromSlot=main?WeaponProfile::IdleMain:WeaponProfile::IdleHip;
 void* from=DefaultSideAnimation(WeaponFireIdle(context,fromSlot,0,fromName));
 u32 targetSlot=side?WeaponProfile::IdleSide:main?WeaponProfile::IdleMain:WeaponProfile::IdleHip;
 const char* targetName=side?(mcx?(variant?"ac_MCXSE_zoom_stand_side_alt":"ac_MCXSE_zoom_stand_side_base"):"zoom_still"):main?(mcx?(variant?"ac_MCXSE_zoom_stand_alt":"zoom_still"):"zoom_normal_still"):(mcx&&variant?"ac_CQ300_stand_alt":"still");
 void* to=DefaultSideAnimation(WeaponFireIdle(context,targetSlot,variant,targetName));
 if(!from||!to||(!carrier&&from==to))return false;
 u32 before=0;if(!DefaultSideQueueCount(skeleton,before))return false;
 typedef void (__thiscall* NativeSample)(void*,void*);engine<NativeSample>(0x7fe200)(instance,skeleton);
 ++WeaponFireDebug.samples;WeaponFireDebug.lastProfile=(u32)index;WeaponFireDebug.lastSlot=slot;WeaponFireDebug.lastVariant=variant;WeaponFireDebug.lastReason=1;
 u32 after=0;if(!DefaultSideQueueCount(skeleton,after)||after!=before+1){++WeaponFireDebug.rejected;return true;}
 u8* queue=field<u8*>(skeleton,0x3c)+before*28;
 float duration=field<float>(bundle,0x1c),time=field<float>(queue,8);
 if(field<void*>(queue,4)!=nativeAsset||field<void*>(queue,0x14)||!(duration>.001f&&duration<=60&&time>=0&&time<=duration+1)||display_scope.locked||
    local_actor()!=actor||inspect_weapon(actor)!=weapon||WeaponProfiles[index].generation!=generation||WeaponProfileBinding(weapon,context)!=index||
    (field<u32>(context,8)&20)!=posture||(mcx&&(mcx_live(context)!=live||(live&&mcx_variant(context)!=variant)))){++WeaponFireDebug.rejected;return true;}
 WeaponFireDebug.lastReason=2;WeaponFirePose::View* view=WeaponFirePose::Acquire(skeleton);
 if(!view){++WeaponFireDebug.poolFull;return true;}
 // Normally sample the native queue time as-is. The dedicated singleton
 // carrier retains its shorter native instance clock and runs the shared HIP
 // body across that interval, exactly as before.
 float sampleTime=time;
 if(carrier){float phase=time/duration;sampleTime=(phase>1?1:phase)*field<float>(nativeAsset,8);}
 if(!WeaponFireBuildView(*view,nativeAsset,from,to,sampleTime,false,0,weapon)||
    local_actor()!=actor||inspect_weapon(actor)!=weapon||WeaponProfiles[index].generation!=generation||
    WeaponProfileBinding(weapon,context)!=index||(field<u32>(context,8)&20)!=posture||
    (mcx&&(mcx_live(context)!=live||(live&&mcx_variant(context)!=variant)))||
    !WeaponFireQueueCurrent(skeleton,before,queue,nativeAsset,time)){
  WeaponFirePose::Cancel(view);++WeaponFireDebug.rejected;return true;
 }
 // Atomic publication within this single-thread sampler transaction: all
 // samples and bounds passed. Priority, weight, factor and ordering stay exact.
 *(void**)(queue+4)=view->asset;*(float*)(queue+8)=0;
 ++WeaponFireDebug.shared;if(slot==WeaponProfile::FireMain)++WeaponFireDebug.main;else ++WeaponFireDebug.hip;WeaponFireDebug.lastReason=0;return true;
}
