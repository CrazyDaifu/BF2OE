#pragma once
#include "WeaponFirePoseView.h"
// One synchronous hierarchy borrow for Root1 and the declared optic bone.
// Nested blends first return the outer raw locals and never acquire write rights.

static bool DisplayMatrixEqual(const u8* current,const PoseMatrix& raw){
 const auto* original=reinterpret_cast<const u8*>(raw.a);
 for(u32 i=0;i<sizeof(raw.a);++i)if(current[i]!=original[i])return false;
 return true;
}
#include "DisplayHistory.h"
struct DisplayPoseScope {volatile long locked;u32 thread,depth,serial;void *skeleton,*sideLodActor;float sideLodPhase;bool sideLodReady,sideLodCommitted;
 // One hierarchy only. Never retain a HUD or a drawing resource.
 void* mainHudWeapon;u32 mainHudGeneration;
};
static DisplayPoseScope display_scope={0};
static u32 DisplayPoseSerial(){return display_scope.serial;}
static u32 DisplayPoseThread(){typedef u32 (__stdcall* F)();return (*engine<F*>(0x87f104))();}
struct MirrorTemporaryPose {volatile long active;u32 thread,serial,bone;bool mcx;void *skeleton,*pose,*definition;float original[16];};
static MirrorTemporaryPose mirror_temporary={0};
// Last layer in the same hierarchy borrow: display-space lowering of Root1.
// Its snapshot is the current Root owner's output and is returned first.
struct LowerTemporaryPose {volatile long active;u32 thread;void *skeleton,*pose,*definition;float original[16];};
static LowerTemporaryPose lower_temporary={0};
struct SideTemporaryPose {volatile long active;u32 thread,firstBone,boneCount;void *skeleton,*pose,*definition;float original[69][16];};
static SideTemporaryPose side_temporary={0};
struct MirrorDisplayDebugData {volatile u32 published,restored,rejected,flipFrames,canonicalFrames,missing,lastInstance,lastFrame;};
extern "C" MirrorDisplayDebugData McxMirrorDebug={0};
static void RootLocalRestoreOwned(void*);
static void GestureRestore(void*);
static void DisplayMirrorRestore(void* skeleton){
 if(!mirror_temporary.active||mirror_temporary.thread!=DisplayPoseThread()||skeleton!=mirror_temporary.skeleton)return;
 if(field<void*>(skeleton,4)==mirror_temporary.pose&&field<void*>(skeleton,8)==mirror_temporary.definition&&field<u32>(skeleton,0x14)==70){
  u8* pose=(u8*)mirror_temporary.pose+mirror_temporary.bone*72;
  for(u32 j=0;j<16;j++)*(float*)(pose+j*4)=mirror_temporary.original[j];
  if(mirror_temporary.mcx)++McxMirrorDebug.restored;
 }else if(mirror_temporary.mcx)++McxMirrorDebug.rejected;
 _InterlockedExchange(&mirror_temporary.active,0);
}
static bool DisplayPoseCanEvaluate(){return display_scope.locked&&display_scope.thread==DisplayPoseThread()&&display_scope.depth==1;}
static void DisplayLowerRestore(void* skeleton){
 if(!lower_temporary.active||lower_temporary.thread!=DisplayPoseThread()||lower_temporary.skeleton!=skeleton)return;
 if(field<void*>(skeleton,4)==lower_temporary.pose&&field<void*>(skeleton,8)==lower_temporary.definition&&field<u32>(skeleton,0x14)==70)
  for(u32 j=0;j<16;j++)*(float*)((u8*)lower_temporary.pose+72+j*4)=lower_temporary.original[j];
 _InterlockedExchange(&lower_temporary.active,0);
}
static void DisplaySideRestore(void* skeleton){
 if(!side_temporary.active||side_temporary.thread!=DisplayPoseThread()||side_temporary.skeleton!=skeleton)return;
 if(field<void*>(skeleton,4)==side_temporary.pose&&field<void*>(skeleton,8)==side_temporary.definition&&field<u32>(skeleton,0x14)==70)
  for(u32 bone=0;bone<side_temporary.boneCount;bone++)for(u32 j=0;j<16;j++)
   *(float*)((u8*)side_temporary.pose+(bone+side_temporary.firstBone)*72+j*4)=side_temporary.original[bone][j];
 _InterlockedExchange(&side_temporary.active,0);
}
static bool DisplayNativeLocalMatrix(const PoseMatrix& matrix){
 const float* values=matrix.a;
 if(values[3]!=0.f||values[7]!=0.f||values[11]!=0.f)return false;
 if(values[15]==1.f){
  for(u32 i=0;i<15;++i)if(!(values[i]>=-10000.f&&values[i]<=10000.f))return false;
  return true;
 }
 // An unpopulated native attachment can be represented by a zero matrix.
 for(u32 i=0;i<16;++i)if(values[i]!=0.f)return false;
 return true;
}
static bool DisplayLocalsPublish(void* skeleton,u8* pose,void* definition,u32 rawHash,u32 firstBone,u32 boneCount,const PoseMatrix* output,bool nativeSnapshot=false){
 if(!firstBone||firstBone>=70||!boneCount||boneCount>70-firstBone||
    !DisplayPoseCanEvaluate()||display_scope.skeleton!=skeleton||field<void*>(skeleton,4)!=pose||
    field<void*>(skeleton,8)!=definition||field<u32>(skeleton,0x14)!=70||RootBytesHash(pose,70*72)!=rawHash)return false;
 for(u32 bone=0;bone<boneCount;bone++)
  if(!(nativeSnapshot?DisplayNativeLocalMatrix(output[bone]):PoseRigid(output[bone])))return false;
 if(_InterlockedCompareExchange(&side_temporary.active,1,0))return false;
 side_temporary.thread=DisplayPoseThread();side_temporary.skeleton=skeleton;side_temporary.pose=pose;side_temporary.definition=definition;
 side_temporary.firstBone=firstBone;side_temporary.boneCount=boneCount;
 for(u32 bone=0;bone<boneCount;bone++)for(u32 j=0;j<16;j++){
   float& value=*reinterpret_cast<float*>(pose+(bone+firstBone)*72+j*4);
   side_temporary.original[bone][j]=value;value=output[bone].a[j];
 }
 return true;
}
static bool DisplaySidePublish(void* skeleton,u8* pose,void* definition,u32 rawHash,const PoseMatrix* output){
 return DisplayLocalsPublish(skeleton,pose,definition,rawHash,1,69,output);
}
static bool DisplayLowerPublish(void* skeleton,u8* pose,void* definition,const PoseMatrix& raw,const PoseMatrix& output){
 if(!DisplayPoseCanEvaluate()||display_scope.skeleton!=skeleton||field<void*>(skeleton,4)!=pose||field<void*>(skeleton,8)!=definition||field<u32>(skeleton,0x14)!=70||!PoseRigid(raw)||!PoseRigid(output)||!DisplayMatrixEqual(pose+72,raw)||_InterlockedCompareExchange(&lower_temporary.active,1,0))return false;
 lower_temporary.thread=DisplayPoseThread();lower_temporary.skeleton=skeleton;lower_temporary.pose=pose;lower_temporary.definition=definition;
 for(u32 j=0;j<16;j++){lower_temporary.original[j]=raw.a[j];*(float*)(pose+72+j*4)=output.a[j];}return true;
}
static bool DisplayOpticPublish(void* skeleton,u8* pose,void* definition,u32 bone,const PoseMatrix& raw,const PoseMatrix& output,bool mcx=false){
 if(bone<55||bone>=70||!DisplayPoseCanEvaluate()||display_scope.skeleton!=skeleton||
    field<void*>(skeleton,4)!=pose||field<void*>(skeleton,8)!=definition||field<u32>(skeleton,0x14)!=70||
    (mcx&&!PoseRigid(raw))||!PoseRigid(output)||!DisplayMatrixEqual(pose+bone*72,raw)||
    _InterlockedCompareExchange(&mirror_temporary.active,1,0))return false;
 mirror_temporary.thread=DisplayPoseThread();mirror_temporary.serial=display_scope.serial;mirror_temporary.skeleton=skeleton;mirror_temporary.pose=pose;mirror_temporary.definition=definition;
 mirror_temporary.bone=bone;mirror_temporary.mcx=mcx;
 for(u32 j=0;j<16;j++){mirror_temporary.original[j]=raw.a[j];*(float*)(pose+bone*72+j*4)=output.a[j];}
 if(mcx)++McxMirrorDebug.published;
 return true;
}
static bool DisplayMirrorPublish(void* skeleton,u8* pose,void* definition,const PoseMatrix& raw,const PoseMatrix& output){
 return DisplayOpticPublish(skeleton,pose,definition,57,raw,output,true);
}
static void __cdecl DisplayPoseBegin(void* skeleton){
 u32 thread=DisplayPoseThread();
 if(_InterlockedCompareExchange(&display_scope.locked,1,0)){
  if(display_scope.thread!=thread)return;
  DisplayHistory::interrupt();
  ++display_scope.depth;
  if(display_scope.sideLodCommitted&&display_scope.sideLodReady&&display_scope.sideLodActor)
   SideZoomLodPresent(display_scope.sideLodActor,1.0f,false);
  display_scope.sideLodActor=0;
  display_scope.sideLodCommitted=false;display_scope.mainHudWeapon=0;
  GestureRestore(display_scope.skeleton);
  DisplayLowerRestore(display_scope.skeleton);DisplayMirrorRestore(display_scope.skeleton);RootLocalRestoreOwned(display_scope.skeleton);DisplaySideRestore(display_scope.skeleton);
 }else {DisplayHistory::begin();++display_scope.serial;display_scope.thread=thread;display_scope.depth=1;display_scope.skeleton=skeleton;display_scope.sideLodActor=0;display_scope.sideLodCommitted=false;display_scope.mainHudWeapon=0;}
}
static void __cdecl DisplayPoseEnd(void* skeleton){
 if(!display_scope.locked||display_scope.thread!=DisplayPoseThread())return;
 if(display_scope.depth>1){--display_scope.depth;return;}
 const bool observed=DisplayHistory::pending.active&&!DisplayHistory::pending.interrupted&&
                     skeleton==display_scope.skeleton&&DisplayHistory::matches(skeleton,DisplayHistory::pending.shownRoot);
 GestureRestore(display_scope.skeleton);
 DisplayLowerRestore(display_scope.skeleton);DisplayMirrorRestore(display_scope.skeleton);RootLocalRestoreOwned(display_scope.skeleton);DisplaySideRestore(display_scope.skeleton);
 DisplayHistory::finish(skeleton,observed);
 WeaponFirePose::Retire(display_scope.skeleton);
 display_scope.depth=0;display_scope.skeleton=0;_InterlockedExchange(&display_scope.locked,0);
}
