#pragma once
// A transient message32 is accepted once per *native context Update*, not once
// per millisecond or animation busy tick. M40's 100 ms busy flag can expire
// before the queued transient is evaluated. No message/clock/ammo is written.
// Included after the fallback capability/receipt helpers have been declared.
struct BoltFallbackUpdateScope {
 volatile long locked;u32 thread,depth,failed,routed;void* context;
};
static BoltFallbackUpdateScope bolt_fallback_update={0};
static void BoltFallbackContextBegin(void* context){
 BoltFallbackUpdateScope& s=bolt_fallback_update;u32 thread=DisplayPoseThread();
 if(s.locked){if(s.thread==thread){++s.depth;s.failed=1;}return;}
 if(!BoltFallbackContextEligible(context))return;
 if(_InterlockedCompareExchange(&s.locked,1,0))return;
 s.thread=thread;s.depth=1;s.failed=s.routed=0;s.context=context;
}
static void BoltFallbackContextEnd(void*){
 BoltFallbackUpdateScope& s=bolt_fallback_update;
 if(!s.locked||s.thread!=DisplayPoseThread()||!s.depth)return;
 if(--s.depth)return;
 s.context=0;s.failed=s.routed=0;_InterlockedExchange(&s.locked,0);
}
static void BoltFallbackMessage(void* incoming,void* context){
 BoltFallbackUpdateScope& s=bolt_fallback_update;
 if(!s.locked||s.thread!=DisplayPoseThread()||s.depth!=1||s.failed||s.routed||s.context!=context||
    !(field<u32>(context,0x10)&32)||!(field<u32>(context,8)&32))return;
 void* trigger=0;void* bundle=0;
 if(!BoltFallbackRouteTarget(incoming,context,trigger,bundle))return;
 if(!s.locked||s.thread!=DisplayPoseThread()||s.depth!=1||s.failed||s.routed||s.context!=context||
    !(field<u32>(context,0x10)&32)||!(field<u32>(context,8)&32))return;
 // Mark before calling native: a reentrant trigger must not replay sound or
 // reset its event cursor. The incoming fire trigger is already evaluated by
 // ModernReloadMessage before this helper runs, with its original result.
 s.routed=1;
 typedef bool (__thiscall* Original)(void*,void*);
 bool accepted=engine<Original>(0x7ff240)(trigger,context);
 if(!s.failed&&s.depth==1&&s.context==context&&accepted)
  BoltFallbackObservePlayback(context,trigger,bundle);
}
