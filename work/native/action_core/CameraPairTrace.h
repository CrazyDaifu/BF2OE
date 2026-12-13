#pragma once
// C1 observation only: own fixed memory, no pose/identity/input writes.
// passId is one hierarchy invocation. It is never a game/render frame ID.
extern "C" long __cdecl _InterlockedCompareExchange(long volatile*,long,long);
extern "C" long __cdecl _InterlockedExchange(long volatile*,long);
extern "C" long __cdecl _InterlockedIncrement(long volatile*);
extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_InterlockedCompareExchange,_InterlockedExchange,_InterlockedIncrement,_ReadWriteBarrier)
extern "C" void* RootHierarchyReturnAddress;

namespace CameraPair {
enum {Magic=0x31445043u,Capacity=2048,ScopeSlots=8,MaxDepth=4};
enum Event {Enter=1,BeforeApply=2,AfterApply=3,BeforeRestore=4,AfterRestore=5,CameraSource=6,CameraOutput=7};
enum Flag {ProfileValid=1,HierarchyMatrices=2,ActiveScope=4,NestedScope=8,
 LastCompletedHint=16,ScopeUnknown=32,SourceMatchesLocal=64,ActorUnknown=128,
 ScopeOverflow=256,LostObservation=512,ClockThreadKnown=1024,ClockQpcKnown=2048};
enum Reason {Okay=0,NullSkeleton=1,BonesNot70=2,MissingPointers=3,PointerOverflow=4,
 OutsideScope=5,NoScopeSlot=6,ScopeMismatch=7,DepthLimit=8,MissingSource=9,
 MissingAuxOrInput=10,MiniTopologyMismatch=11,SourceMismatch=12};
struct Row {
 volatile u32 sequence;
 u32 event,clockMs,threadId,passId,depth,flags,reason,caller,actor,weapon;
 u32 interfacePointer,skeleton,pose,definition,hierarchy,bones,selector;
 u32 source,target,input,auxMatrix,output,relatedPass,rootBorrowActive;
 u32 qpcLow,qpcHigh,arg0,arg1,reserved0,reserved1,matrixMask;
 u32 matrix0[16],matrix1[16],matrix54[16],auxMatrixWords[16],inputWords[16],outputWords[16];
};
struct Trace {
 u32 magic,version,headerBytes,rowBytes,capacity;
 volatile u32 publishedSequence,busyDrops,invalidProfile,writerBusy;
 volatile u32 overwriteCount,sequenceWraps,passSequence;
 u32 reserved0,reserved1,reserved2,reserved3;
 Row rows[Capacity];
};
static_assert(sizeof(Row)==512,"C1 row ABI");
static_assert(sizeof(Trace)==64+Capacity*512,"C1 trace ABI");
struct Frame {u32 pass,skeleton,pose,definition,actor,caller;};
struct Scope {u32 thread,depth,lossToken;Frame frames[MaxDepth];u32 lastPass,lastSkeleton,lastPose,lastDefinition,typedSkeleton;u32 cameraFrame,cameraInterface,cameraSequence,cameraEpoch,cameraSkeleton,cameraPose,cameraDefinition,cameraLoss;};
struct Profile {u32 pose,definition,hierarchy,bones,reason;};
static Scope scopes[ScopeSlots]={0};
}
extern "C" volatile CameraPair::Trace CameraPairTrace={CameraPair::Magic,2,64,sizeof(CameraPair::Row),CameraPair::Capacity};
extern "C" volatile u32 CameraPairResumeAddress=0;
extern "C" volatile u32 CameraPairOutputResumeAddress=0;

namespace CameraPair {
static u32 threadId(){typedef u32 (__stdcall* Thread)();return (*engine<Thread*>(0x87f104))();}
static bool range(u32 pointer,u32 bytes){return pointer>=0x10000u&&bytes&&pointer+bytes>=pointer;}
static bool lock(){
 if(_InterlockedCompareExchange((volatile long*)&CameraPairTrace.writerBusy,1,0)){
  _InterlockedIncrement((volatile long*)&CameraPairTrace.busyDrops);return false;
 }
 return true;
}
static void unlock(){_InterlockedExchange((volatile long*)&CameraPairTrace.writerBusy,0);}
static Scope* scope(u32 thread,u32& flags){
 Scope* empty=0;
 for(u32 i=0;i<ScopeSlots;i++){
  if(scopes[i].thread==thread){
   if(scopes[i].lossToken!=CameraPairTrace.busyDrops){
    scopes[i].depth=0;scopes[i].lastPass=scopes[i].lastSkeleton=scopes[i].lastPose=scopes[i].lastDefinition=scopes[i].typedSkeleton=0;
    scopes[i].lossToken=CameraPairTrace.busyDrops;flags|=LostObservation;
   }
   return &scopes[i];
  }
  if(!scopes[i].thread&&!empty)empty=&scopes[i];
 }
 if(empty&&thread){empty->thread=thread;empty->lossToken=CameraPairTrace.busyDrops;return empty;}
 flags|=ScopeUnknown|ScopeOverflow;return 0;
}
static Profile profile(u32 skeleton){
 Profile p={0,0,0,0,Okay};
 if(!range(skeleton,24)){p.reason=NullSkeleton;return p;}
 p.bones=*(const u32*)(skeleton+0x14);
 p.pose=*(const u32*)(skeleton+4);p.definition=*(const u32*)(skeleton+8);p.hierarchy=*(const u32*)(skeleton+0x10);
 if(p.bones!=70){p.reason=BonesNot70;return p;}
 if(!p.pose||!p.definition){p.reason=MissingPointers;return p;}
 if(!range(p.pose,70*72)||!range(p.definition,70*36)){p.reason=PointerOverflow;return p;}
 const u32 slots[3]={0,1,54};
 for(u32 n=0;n<3;n++){
  u32 i=slots[n],def=p.definition+i*36,pose=p.pose+i*72;
  if(*(const u32*)def!=i||*(const unsigned short*)(def+6)!=(i==54?1:65535)||
     *(const u32*)(pose+64)||*(const u8*)(pose+68)!=255||*(const u8*)(pose+69)!=1){
   p.reason=MiniTopologyMismatch;return p;
  }
 }
 return p;
}
static Profile knownProfile(u32 skeleton,const Scope* s){
 // Extra S fields/bones are read only after a typed selector0 camera sample.
 // Other native hierarchy callers remain opaque metadata observations.
 if(!s||s->typedSkeleton!=skeleton){Profile unknown={0,0,0,0,OutsideScope};return unknown;}
 return profile(skeleton);
}
static void clearReceipt(Scope* s){
 if(!s)return;s->depth=0;s->lastPass=s->lastSkeleton=s->lastPose=s->lastDefinition=0;
}
static volatile Row* open(u32 event,u32 thread,u32 flags){
 u32 next=CameraPairTrace.publishedSequence+1;
 if(!next){next=1;++CameraPairTrace.sequenceWraps;}
 if(CameraPairTrace.sequenceWraps||next>Capacity)++CameraPairTrace.overwriteCount;
 volatile Row* row=&CameraPairTrace.rows[(next-1)&(Capacity-1)];
 row->sequence=0;_ReadWriteBarrier();
 volatile u32* words=(volatile u32*)row;
 for(u32 i=1;i<sizeof(Row)/4;i++)words[i]=0;
 row->event=event;row->threadId=thread;row->clockMs=clock_ms();row->flags=flags|ClockThreadKnown;
 // QPF/QPC are existing B420 kernel32 IAT entries, NT6.1-compatible.
 // Store the frequency once under the writer lock, then one counter per row.
 typedef int (__stdcall* QueryCounter)(long long*);
 if(!CameraPairTrace.reserved1&&!CameraPairTrace.reserved2){
  long long frequency=0;
  if((*engine<QueryCounter*>(0x87f120))(&frequency)&&frequency>0){
   CameraPairTrace.reserved1=(u32)frequency;CameraPairTrace.reserved2=(u32)((unsigned long long)frequency>>32);
  }
 }
 if(CameraPairTrace.reserved1||CameraPairTrace.reserved2){
  long long ticks=0;
  if((*engine<QueryCounter*>(0x87f124))(&ticks)&&ticks>=0){
   row->qpcLow=(u32)ticks;row->qpcHigh=(u32)((unsigned long long)ticks>>32);row->flags|=ClockQpcKnown;
  }
 }
 row->selector=0xffffffffu;
 return row;
}
static void publish(volatile Row* row){
 u32 next=CameraPairTrace.publishedSequence+1;if(!next)next=1;
 _ReadWriteBarrier();_InterlockedExchange((volatile long*)&row->sequence,(long)next);
 _InterlockedExchange((volatile long*)&CameraPairTrace.publishedSequence,(long)next);
 unlock();
}
static void copy(volatile u32* output,u32 source){for(u32 i=0;i<16;i++)output[i]=((const u32*)source)[i];}
static void describe(volatile Row* row,u32 skeleton,const Profile& p){
 row->skeleton=skeleton;row->pose=p.pose;row->definition=p.definition;row->hierarchy=p.hierarchy;row->bones=p.bones;
 row->reason=p.reason;if(p.reason==Okay)row->flags|=ProfileValid;else ++CameraPairTrace.invalidProfile;
}
static void matrices(volatile Row* row,const Profile& p,bool hierarchy){
 if(p.reason!=Okay)return;
 u32 source=hierarchy?p.hierarchy:p.pose,stride=hierarchy?64:72;
 if(!range(source,70*stride)){if(row->reason==Okay)row->reason=MissingPointers;return;}
 copy(row->matrix0,source);copy(row->matrix1,source+stride);copy(row->matrix54,source+54*stride);
 row->matrixMask|=7u;if(hierarchy)row->flags|=HierarchyMatrices;
}
static Frame* active(Scope* s,u32 skeleton,u32& flags){
 if(!s||!s->depth){flags|=ScopeUnknown;return 0;}
 if(s->depth>1)flags|=NestedScope;
 if(s->depth>MaxDepth){flags|=ScopeUnknown|ScopeOverflow;return 0;}
 Frame* f=&s->frames[s->depth-1];
 if(f->skeleton!=skeleton){clearReceipt(s);flags|=ScopeUnknown;return 0;}
 flags|=ActiveScope;return f;
}
static Frame* verifyReceipt(Scope* s,Frame* f,const Profile& p,u32& flags){
 if(f&&(p.reason!=Okay||f->pose!=p.pose||f->definition!=p.definition)){
  // A new current allocation cannot refresh/revive an older pass receipt.
  clearReceipt(s);flags=(flags&~ActiveScope)|ScopeUnknown;return 0;
 }
 return f;
}
}

extern "C" void __cdecl CameraPairObserveEnter(void* skeleton,u32 caller,u32 arg0,u32 arg1){
 using namespace CameraPair;
 if(!lock())return;
 u32 tid=threadId(),flags=0;Scope* s=scope(tid,flags);u32 pass=CameraPairTrace.passSequence+1;
 if(!pass)pass=1;CameraPairTrace.passSequence=pass;
 Profile p=knownProfile((u32)skeleton,s);
 if(s){
  ++s->depth;
  if(s->depth<=MaxDepth){Frame& f=s->frames[s->depth-1];f.pass=pass;f.skeleton=(u32)skeleton;f.pose=p.pose;f.definition=p.definition;f.actor=0;f.caller=caller;flags|=ActiveScope;}
  else flags|=ScopeUnknown|ScopeOverflow;
  if(s->depth>1)flags|=NestedScope;
 }
 volatile Row* row=open(Enter,tid,flags|ActorUnknown);row->caller=caller;row->arg0=arg0;row->arg1=arg1;
 row->passId=s&&s->depth<=MaxDepth?pass:0;row->depth=s?s->depth:0;
 describe(row,(u32)skeleton,p);matrices(row,p,false);publish(row);
}

extern "C" void __cdecl CameraPairObserveBoundary(u32 event,void* skeleton,void* actor,u32 caller,u32 rootBorrowActive){
 using namespace CameraPair;
 // The global 7F5370 producer hook also serves unrelated hierarchy callers.
 // Only this wrapper's private return proves it belongs to the selected route.
 if((event==BeforeApply||event==AfterApply)&&caller!=(u32)RootHierarchyReturnAddress)return;
 if(!lock())return;
 u32 tid=threadId(),flags=0;Scope* s=scope(tid,flags);Frame* f=active(s,(u32)skeleton,flags);
 Profile p=knownProfile((u32)skeleton,s);f=verifyReceipt(s,f,p,flags);
 if(f&&actor)f->actor=(u32)actor;
 volatile Row* row=open(event,tid,flags);row->caller=caller;row->actor=actor?(u32)actor:f?f->actor:0;
 if(!row->actor)row->flags|=ActorUnknown;
 row->passId=f?f->pass:0;row->depth=s?s->depth:0;row->rootBorrowActive=rootBorrowActive;
 describe(row,(u32)skeleton,p);
 if(!f&&row->reason==Okay)row->reason=s?ScopeMismatch:NoScopeSlot;
 matrices(row,p,event==BeforeRestore);publish(row);
}

extern "C" void __cdecl CameraPairObserveLeave(void* skeleton,u32 caller,u32 rootBorrowActive){
 using namespace CameraPair;
 if(!lock())return;
 u32 tid=threadId(),flags=0;Scope* s=scope(tid,flags);Frame* f=active(s,(u32)skeleton,flags);
 Profile p=knownProfile((u32)skeleton,s);f=verifyReceipt(s,f,p,flags);
 volatile Row* row=open(AfterRestore,tid,flags);row->caller=caller;row->actor=f?f->actor:0;
 if(!row->actor)row->flags|=ActorUnknown;
 row->passId=f?f->pass:0;row->depth=s?s->depth:0;row->rootBorrowActive=rootBorrowActive;
 describe(row,(u32)skeleton,p);matrices(row,p,false);
 if(s){
  if(f){s->lastPass=f->pass;s->lastSkeleton=f->skeleton;s->lastPose=f->pose;s->lastDefinition=f->definition;}
  else if(row->reason==Okay)row->reason=ScopeMismatch;
  if(s->depth)--s->depth;
 }
 publish(row);
}

extern "C" void __cdecl CameraPairObserveCamera(u32 skeleton,u32 source,u32 interfacePointer,u32 consumerFrame){
 using namespace CameraPair;
 // Own adapter datum only. Initialize before try-lock/full paths can return.
 CameraPairResumeAddress=image_base()+0x21cbaau;
 if(!lock())return;
 u32 tid=threadId(),flags=0;Scope* s=scope(tid,flags);Frame* f=active(s,skeleton,flags);
 u32 selector=0xffffffffu,interfaceVptr=0,knownType=0;
 if(range(interfacePointer,0x168)){
  interfaceVptr=*(const u32*)interfacePointer;selector=*(const u32*)(interfacePointer+0x164);
  knownType=interfaceVptr==(u32)engine<void*>(0x8e7f80)&&selector==0;
 }
 Profile p={0,0,0,0,OutsideScope};
 if(knownType)p=profile(skeleton);
 if(s){s->typedSkeleton=knownType&&p.reason==Okay&&source==p.pose?skeleton:0;}
 f=verifyReceipt(s,f,p,flags);
 volatile Row* row=open(CameraSource,tid,flags|ActorUnknown);
 row->interfacePointer=interfacePointer;row->source=source;row->target=consumerFrame-0x80u;row->arg0=consumerFrame;row->arg1=interfaceVptr;row->selector=selector;
 if(range(consumerFrame,16)){row->input=*(const u32*)(consumerFrame+8);row->output=*(const u32*)(consumerFrame+12);}
 if(knownType){
  u32 auxObject=*(const u32*)(interfacePointer+0x10);if(range(auxObject,0x36c))row->auxMatrix=auxObject+0x32c;
 }
 row->depth=s?s->depth:0;row->passId=f?f->pass:0;describe(row,skeleton,p);
 if(f){row->actor=f->actor;if(row->actor)row->flags&=~ActorUnknown;}
 if(!f&&s&&s->lastPass&&s->lastSkeleton==skeleton&&s->lastPose==p.pose&&s->lastDefinition==p.definition){row->relatedPass=s->lastPass;row->flags|=LastCompletedHint;}
 else if(!f&&s&&s->lastPass&&(s->lastSkeleton!=skeleton||s->lastPose!=p.pose||s->lastDefinition!=p.definition))clearReceipt(s);
 if(range(source,64)){copy(row->matrix0,source);row->matrixMask|=1u;}
 else row->reason=MissingSource;
 if(p.reason==Okay&&source==p.pose){
  row->flags|=SourceMatchesLocal;copy(row->matrix1,p.pose+72);copy(row->matrix54,p.pose+54*72);row->matrixMask|=6u;
 }else if(p.reason==Okay&&row->reason==Okay)row->reason=SourceMismatch;
 if(range(row->auxMatrix,64)){copy(row->auxMatrixWords,row->auxMatrix);row->matrixMask|=8u;}
 if(knownType&&range(row->input,64)){copy(row->inputWords,row->input);row->matrixMask|=16u;}
 if((row->matrixMask&24u)!=24u&&row->reason==Okay)row->reason=MissingAuxOrInput;
 if(s){
  // This is a one-invocation receipt, never a latest-frame association.
  // An intervening source replaces it; only that actual frame may finish it.
  s->cameraFrame=consumerFrame;s->cameraInterface=interfacePointer;
  s->cameraSequence=0;
  if(row->reason==Okay&&(row->flags&(ProfileValid|SourceMatchesLocal))==(ProfileValid|SourceMatchesLocal)&&row->matrixMask==31u){
   s->cameraSequence=CameraPairTrace.publishedSequence+1;if(!s->cameraSequence)s->cameraSequence=1;
  }
  // open() has already advanced the wrap epoch for this source row.
  s->cameraEpoch=CameraPairTrace.sequenceWraps;
  s->cameraSkeleton=skeleton;s->cameraPose=p.pose;s->cameraDefinition=p.definition;
  s->cameraLoss=CameraPairTrace.busyDrops;
 }
 publish(row);
}

extern "C" void __cdecl CameraPairObserveOutput(u32 interfacePointer,u32 consumerFrame){
 using namespace CameraPair;
 CameraPairOutputResumeAddress=image_base()+0x21cbefu;
 if(!lock())return;
 u32 tid=threadId(),flags=0;Scope* s=scope(tid,flags);
 volatile Row* row=open(CameraOutput,tid,flags|ActorUnknown);
 row->interfacePointer=interfacePointer;row->arg0=consumerFrame;
 row->source=consumerFrame-0x80u;row->target=consumerFrame-0x40u;
 if(range(consumerFrame,16)){
  row->caller=*(const u32*)(consumerFrame+4);
  row->input=*(const u32*)(consumerFrame+8);row->output=*(const u32*)(consumerFrame+12);
 }
 u32 skeleton=0,vptr=0;Profile p={0,0,0,0,OutsideScope};
 if(range(interfacePointer,0x168)){
  vptr=*(const u32*)interfacePointer;row->arg1=vptr;row->selector=*(const u32*)(interfacePointer+0x164);
  if(vptr==(u32)engine<void*>(0x8e7f80)&&row->selector==0){
   skeleton=*(const u32*)(interfacePointer+0x134);p=profile(skeleton);
   u32 aux=*(const u32*)(interfacePointer+0x10);
   if(range(aux,0x36c))row->auxMatrix=aux+0x32c;
  }
 }
 describe(row,skeleton,p);
 bool paired=s&&s->cameraSequence&&s->cameraFrame==consumerFrame&&s->cameraInterface==interfacePointer&&
  s->cameraLoss==CameraPairTrace.busyDrops&&s->cameraEpoch==CameraPairTrace.sequenceWraps&&
  s->cameraSkeleton==skeleton&&s->cameraPose==p.pose&&s->cameraDefinition==p.definition&&p.reason==Okay;
 if(paired){row->reserved0=s->cameraSequence;row->reserved1=s->cameraEpoch;row->flags|=SourceMatchesLocal;}
 else {row->flags|=ScopeUnknown;if(row->reason==Okay)row->reason=ScopeMismatch;}
 if(s){s->cameraSequence=0;s->cameraFrame=0;}
 // Stack copies and output are supplied by this live normal-local call;
 // no stale receipt pointers are dereferenced and no game matrices are written.
 if(range(row->source,64)){copy(row->matrix0,row->source);row->matrixMask|=1u;}
 if(p.reason==Okay){copy(row->matrix1,p.pose+72);copy(row->matrix54,p.pose+54*72);row->matrixMask|=6u;}
 if(range(row->auxMatrix,64)){copy(row->auxMatrixWords,row->auxMatrix);row->matrixMask|=8u;}
 if(range(row->input,64)){copy(row->inputWords,row->input);row->matrixMask|=16u;}
 if(range(row->output,64)){copy(row->outputWords,row->output);row->matrixMask|=32u;}
 if((row->matrixMask&57u)!=57u&&row->reason==Okay)row->reason=MissingAuxOrInput;
 publish(row);
}

extern "C" __declspec(naked) void CameraPairOutputHook(){
 __asm {
  pushfd
  pushad
  mov ebp,esp
  sub esp,528
  and esp,-16
  fxsave [esp]
  push dword ptr [ebp+8]
  push dword ptr [ebp+4]
  call CameraPairObserveOutput
  add esp,8
  fxrstor [esp]
  mov esp,ebp
  popad
  popfd
  pop edi
  mov al,1
  pop esi
  mov esp,ebp
  pop ebp
  push dword ptr [CameraPairOutputResumeAddress]
  ret
 }
}

extern "C" __declspec(naked) void CameraPairSourceHook(){
 __asm {
  mov edx,dword ptr [ecx+4]
  pushfd
  pushad
  mov ebp,esp
  sub esp,528
  and esp,-16
  fxsave [esp]
  push dword ptr [ebp+8]
  push dword ptr [ebp+4]
  push dword ptr [ebp+20]
  push dword ptr [ebp+24]
  call CameraPairObserveCamera
  add esp,16
  fxrstor [esp]
  mov esp,ebp
  popad
  popfd
  push edx
  lea ecx,[ebp-80h]
  push dword ptr [CameraPairResumeAddress]
  ret
 }
}
