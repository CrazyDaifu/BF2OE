#pragma once
// Diagnostic ABI only. Host may write enabled (offset 20), never the other words.
// No RuntimeConfig change. All words are unsigned 32-bit, little endian.
#ifndef BF2OE_INPUT_TRACE_PORTABLE
extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)
extern "C" long _InterlockedCompareExchange(volatile long*,long,long);
extern "C" long _InterlockedExchange(volatile long*,long);
extern "C" long _InterlockedIncrement(volatile long*);
#pragma intrinsic(_InterlockedCompareExchange)
#pragma intrinsic(_InterlockedExchange)
#pragma intrinsic(_InterlockedIncrement)
#endif
namespace InputFocusDiag {
enum { Magic=0x31444649u, Version=1, Capacity=4096 };
enum Stage { Entry=1, Duplicate=2, Exit=3, ZoomReset=4 };
enum Reason {
 NoPacket=1u, NoActor=2u, Blocked=4u, ActorChanged=8u,
 AimRunCancel=16u, SprintNoMovement=32u, SprintAim=64u,
 SprintProne=128u, SprintCrouch=256u, SprintFire=512u,
 JumpSuppressed=1024u, QuickConflict=2048u, NonHybrid=4096u,
 ZoomChanged=8192u, CrouchCancel=16384u
};
struct Row {
 unsigned int sequence,call,stage,reasons,now,ring,packet,serial,block,filters;
 unsigned int actor,lastActor,validLow,validHigh;
 // Native action order: strafe, forward, fire, jump, sprint, aim, prone, crouch.
 unsigned int actions[8];
 // Hybrid order: down, latched, wasLatched, started.
 unsigned int aim[4],sprint[4],crouch[4];
 unsigned int aimHeld,lastZoom,currentStance,requestedStance,quickMask;
 unsigned int haveInput,rawAim,dedupMatch,aimMode,sprintMode,crouchMode,aimMs,sprintMs;
};
struct Trace {
 unsigned int magic,version,headerBytes,rowBytes,capacity;
 volatile unsigned int enabled,revision,writeSequence,overwritten,dropped,calls;
 unsigned int reserved[5];
 Row rows[Capacity];
};
typedef char RowSizeCheck[sizeof(Row)==188?1:-1];
typedef char HeaderSizeCheck[sizeof(Trace)-sizeof(Row)*Capacity==64?1:-1];
}
extern "C" { volatile InputFocusDiag::Trace InputFocusTrace={
 InputFocusDiag::Magic,InputFocusDiag::Version,64,sizeof(InputFocusDiag::Row),InputFocusDiag::Capacity,0,0,0,0,0,0,{},{}}; }
namespace InputFocusDiag {
static volatile long writer=0;
static bool enter(){
#ifdef BF2OE_INPUT_TRACE_PORTABLE
 return __sync_bool_compare_and_swap(&writer,0,1);
#else
 return _InterlockedCompareExchange(&writer,1,0)==0;
#endif
}
static void barrier(){
#ifdef BF2OE_INPUT_TRACE_PORTABLE
 __sync_synchronize();
#else
 _ReadWriteBarrier();
#endif
}
static void leave(){
#ifdef BF2OE_INPUT_TRACE_PORTABLE
 __sync_lock_release(&writer);
#else
 _InterlockedExchange(&writer,0);
#endif
}
// Non-blocking diagnostics: a concurrent/reentrant writer skips its record.
static unsigned int publish(Row& row){
 volatile Trace& t=InputFocusTrace;if(t.enabled!=1)return 0;
 if(!enter()){
#ifdef BF2OE_INPUT_TRACE_PORTABLE
  __sync_fetch_and_add(&t.dropped,1);
#else
  _InterlockedIncrement(reinterpret_cast<volatile long*>(&t.dropped));
#endif
  return 0;
 }
 if(t.enabled!=1){leave();return 0;}
 ++t.revision;barrier();
 unsigned int next=t.writeSequence+1;if(!next)next=1;
 if(row.stage==Entry){++t.calls;if(!t.calls)++t.calls;row.call=t.calls;}
 volatile Row& out=t.rows[(next-1)&(Capacity-1)];const bool occupied=out.sequence!=0;out.sequence=0;barrier();
 const unsigned int* src=reinterpret_cast<const unsigned int*>(&row);
 volatile unsigned int* dst=reinterpret_cast<volatile unsigned int*>(&out);
 for(unsigned int i=1;i<sizeof(Row)/4;++i)dst[i]=src[i];
 barrier();out.sequence=next;
 if(occupied&&t.overwritten!=0xffffffffu)++t.overwritten;
 t.writeSequence=next;barrier();++t.revision;leave();return row.call;
}
}
