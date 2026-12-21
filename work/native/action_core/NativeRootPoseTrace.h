#pragma once
extern "C" long __cdecl _InterlockedIncrement(long volatile*);
#pragma intrinsic(_InterlockedIncrement)
enum RootPoseReason {
 RootPoseUnused=0,RootPoseDisabled=1,RootPoseProfile=2,RootPoseWeaponContext=3,
 RootPoseReferenceUnavailable=4,RootPoseRawInvalid=5,RootPoseAlphaZero=6,
 RootPoseRollInvalid=7,RootPoseSolveInvalid=8,RootPoseFinalOwner=9,RootPoseFinalTuple=10,
 RootPoseOutputInvalid=11,RootPoseBorrowBusy=12,RootPoseWritten=13,
 RootPoseRestored=14,RootPoseRestoreMismatch=15,RootPoseAcceptOwner=16,
 RootPoseAcceptPrepare=17,RootPoseAcceptTimer=18,RootPoseAcceptDispatch=19,
 RootPoseAcceptCapture=20,RootPoseAccepted=21,RootPoseElapsedRollback=22,
 RootPoseMemberMissing=23,RootPoseListInvalid=24,RootPoseWeightInvalid=25,
 RootPoseDurationInvalid=26,RootPoseAssetReference=27,RootPoseNoBoundOwner=28,
 RootPoseAcceptedDuplicate=29,RootPoseAfterWriters=30,RootPoseBeforeRestore=31
};
enum RootPoseFlags {
 RootPoseOwnerReady=1,RootPoseMemberRead=2,RootPoseReferenceValid=4,RootPoseRawRigid=8,
 RootPoseOutputWritten=16,RootPoseExiting=32,RootPoseSegmented=64,RootPoseSyncMarked=128,
 RootPoseAntiClipOn=256,RootPoseBorrowAtEntry=512,RootPoseMechanicalAccepted=1024
};
struct RootPoseRow {
 volatile u32 sequence;
 u32 clockMs,reason,actor,weapon,context,instance,elapsedBits,lastElapsedBits,weightBits;
 u32 ammoState,zoomLevel,flags,alphaBits,referenceSource,rootBorrowActive;
 PoseMatrix reference,rawRelative,shownRelative;
 u32 thread,call,pass,depth,skeleton,pose,start,end,bundle,trigger,began,zoomKeep,borrowThread,rootHash,mechanicalHash,borrowCall;
};
struct RootPoseTraceData {
 u32 magic,version,headerBytes,rowBytes,capacity;
 volatile u32 sequence,busy,dropped,reasons[32];
 RootPoseRow rows[256];
};
static_assert(sizeof(RootPoseRow)==320,"Root pose journal row");
static_assert(sizeof(RootPoseTraceData)==160+320*256,"Root pose journal");
extern "C" RootPoseTraceData NativeRootPoseDebug={0x3950524eu,2,160,320,256};
static void RootPoseCount(u32 reason){if(reason<32)_InterlockedIncrement((volatile long*)&NativeRootPoseDebug.reasons[reason]);}
// Only private bounded memory; no engine getter, allocation or file I/O.
static void RootPosePublish(RootPoseRow& row,u32 reason){
 row.start=root_reload.start;row.end=root_reload.end;row.bundle=(u32)root_reload.bundle;row.trigger=(u32)root_reload.trigger;
 row.began=root_reload.began;row.zoomKeep=root_reload.zoomKeep;row.borrowThread=root_temporary.thread;row.borrowCall=root_temporary.traceCall;
 typedef u32 (__stdcall* TraceThread)();row.thread=(*engine<TraceThread*>(0x87f104))();
 RootPoseCount(reason);
 if(_InterlockedCompareExchange((volatile long*)&NativeRootPoseDebug.busy,1,0)){
  _InterlockedIncrement((volatile long*)&NativeRootPoseDebug.dropped);return;
 }
 u32 next=NativeRootPoseDebug.sequence+1;if(!next)next=1;
 volatile RootPoseRow& dest=NativeRootPoseDebug.rows[(next-1)&255];
 dest.sequence=0;row.reason=reason;
 for(u32 i=1;i<80;i++)((volatile u32*)&dest)[i]=((const u32*)&row)[i];
 _InterlockedExchange((volatile long*)&dest.sequence,(long)next);
 _InterlockedExchange((volatile long*)&NativeRootPoseDebug.sequence,(long)next);
 _InterlockedExchange((volatile long*)&NativeRootPoseDebug.busy,0);
}

static volatile long root_pose_calls=0;
// Read only an already validated current/borrowed pose tuple; never call engine
// gameplay getters or acquire an animation receipt merely to observe it.
static void RootPoseBoundarySnapshot(void* skeleton,u32 reason,u32 pass,u32 depth,const u32* restored=nullptr){
 const auto& rig=root_cache.rig;
 if(!skeleton||skeleton!=root_cache.skeleton||!root_cache.pose||field<void*>(skeleton,4)!=root_cache.pose||
    !root_cache.definition||field<void*>(skeleton,8)!=root_cache.definition||field<u32>(skeleton,0x14)!=rig.count||
    rig.count<3||rig.count>SemanticRig::MaxBones||rig.mesh>=rig.count)return;
 RootPoseRow row={0};row.clockMs=clock_ms();row.pass=pass;row.depth=depth;
 row.skeleton=(u32)skeleton;row.pose=(u32)root_cache.pose;row.actor=(u32)root_cache.actor;row.weapon=(u32)root_cache.weapon;
 row.context=(u32)root_reload.context;row.instance=(u32)root_reload.instance;row.call=root_temporary.active?root_temporary.traceCall:0;
 row.rootBorrowActive=(u32)root_temporary.active;row.reference=root_cache.relative;row.referenceSource=root_cache.valid?1:0;
 if(root_cache.valid)row.flags|=RootPoseReferenceValid;
 if(root_temporary.active)row.flags|=RootPoseBorrowAtEntry;
 const u8* p=(const u8*)root_cache.pose;PoseMatrix c,r,m;
 for(u32 j=0;j<16;j++){c.a[j]=field<float>((void*)p,j*4);r.a[j]=field<float>((void*)p,72+j*4);m.a[j]=field<float>((void*)p,rig.mesh*72+j*4);}
 if(PoseRigid(c)&&PoseRigid(r)&&PoseRigid(m)){row.flags|=RootPoseRawRigid;row.rawRelative=row.shownRelative=PoseMul(PoseMul(m,r),PoseInv(c));}
 row.rootHash=restored?restored[0]:RootBytesHash(p+72,64);row.mechanicalHash=restored?restored[1]:RootBytesHash(p+144,(rig.count-2)*72);
 RootPosePublish(row,reason);
}
