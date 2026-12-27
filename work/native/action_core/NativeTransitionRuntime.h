#pragma once
#include "NativeTransitionWeightPolicy.h"
static void* DefaultSideWeightSource(void*);

extern "C" volatile unsigned int NativeTransitionContextApplyResumeAddress=0;
extern "C" volatile unsigned int NativeTransitionEventSampleResumeAddress=0;
extern "C" volatile unsigned int NativeTransitionPoseSampleResumeAddress=0;

// N1 uses a synchronous local context-apply scope. Installation and sampler
// ABI are checked by the existing build contract; no ownership survives Leave.
namespace NativeTransitionRuntime {
enum {ScopeSlots=8,ScopeDepth=4};
struct ApplyScope {
    volatile long thread;
    unsigned int depth,next,ids[ScopeDepth],admitted,reentered,closing;
    OwnedMotion::Input input;
    ActionOwnerSession owner;
};
static ApplyScope applyScopes[ScopeSlots]={0};
static bool SelectedContext(void* context,const OwnedMotion::Input* expected=0) {
    void* actor=local_actor();
    if(!actor||!LocalInfantryAccess::aliveAndControlled(actor)||field<unsigned int>(actor,0x2b8))return false;
    void* weapon=inspect_weapon(actor);
    if(!weapon||!field<unsigned char>(weapon,0x1cc))return false;
    void* component=field<void*>(weapon,0x1a4);
    if(!component||field<void*>(component,0)!=engine<void*>(0x8f6ca0)||field<void*>(component,4)!=context)return false;
    if(!expected)return true;
    void* skeleton=field<void*>(actor,0x288);
    return actor==expected->actor&&weapon==expected->weapon&&skeleton==expected->skeleton&&
           skeleton&&field<void*>(skeleton,4)==expected->pose&&field<void*>(skeleton,8)==expected->definition;
}
static ApplyScope* FindScope(unsigned int thread,bool create) {
    for(unsigned int i=0;i<ScopeSlots;++i)
        if((unsigned int)applyScopes[i].thread==thread)return &applyScopes[i];
    if(create)for(unsigned int i=0;i<ScopeSlots;++i)
        if(!_InterlockedCompareExchange(&applyScopes[i].thread,(long)thread,0))return &applyScopes[i];
    return 0;
}
static bool SameInput(const OwnedMotion::Input& a,const OwnedMotion::Input& b) {
    return (a.proof&OwnedMotion::Required)==OwnedMotion::Required&&
           (b.proof&OwnedMotion::Required)==OwnedMotion::Required&&
           a.actor==b.actor&&a.weapon==b.weapon&&a.context==b.context&&
           a.skeleton==b.skeleton&&a.pose==b.pose&&a.definition==b.definition&&
           a.thread==b.thread;
}
static bool ListContains(void* context,void* instance) {
    void* head=field<void*>(context,0x60);
    unsigned int count=field<unsigned int>(context,0x64);
    if(!head||!count||count>256||!instance)return false;
    void* node=field<void*>(head,0);
    unsigned int matches=0;
    for(unsigned int i=0;i<count;++i) {
        if(!node||node==head)return false;
        if(field<void*>(node,8)==instance)++matches;
        node=field<void*>(node,0);
    }
    return node==head&&matches==1;
}
static bool MovementTriggerAllowed(void* trigger) {
    // The same exact MovementTrigger class already used by Crawl's dispatcher
    // (X316/E220). This is not a semantic fire predicate or a gun whitelist.
    return trigger&&field<void*>(trigger,0)==engine<void*>(0x941468);
}
}

extern "C" unsigned int __cdecl NativeTransitionApplyEnter(void* context) {
    DefaultSidePassBegin(context);
    using namespace NativeTransitionRuntime;
    NativeTransitionContextApplyResumeAddress=image_base()+0x3f6a87u;
    const unsigned int thread=MotionDiagnostic::Thread();
    ApplyScope* s=FindScope(thread,false);
    if(!s) {
        if(!NativeFirstPersonTransitionMode||!SelectedContext(context))return 0;
        s=FindScope(thread,true);
    }
    if(!s)return 0;
    if(!s->depth&&(!NativeFirstPersonTransitionMode||!SelectedContext(context)))return 0;
    if(s->closing||s->depth==ScopeDepth) {
        s->admitted=0;s->reentered=1;RecordReentry();return 0;
    }
    unsigned int id=++s->next;if(!id)id=++s->next;
    s->ids[s->depth++]=id;
    if(s->depth!=1) {
        s->admitted=0;s->reentered=1;RecordReentry();return id;
    }
    s->admitted=0;s->reentered=0;
    ActionOwnerClear(s->owner);
    s->input=MotionDiagnostic::Input(thread,context);
    if(!NativeFirstPersonTransitionMode||
       (s->input.proof&OwnedMotion::Required)!=OwnedMotion::Required||
       s->input.context!=context)return id;
    if(!ActionOwnerCapture(s->owner,s->input.actor,s->input.weapon))return id;
    OwnedMotion::Input fresh=MotionDiagnostic::Input(thread,context,s->input.skeleton);
    if(s->depth==1&&!s->reentered&&SameInput(s->input,fresh)&&
       ActionOwnerLive(s->owner,fresh.actor,fresh.weapon)&&s->owner.context==context)
        s->admitted=1;
    return id;
}
extern "C" void __cdecl NativeTransitionApplyLeave(unsigned int id) {
    DefaultSidePassEnd();
    using namespace NativeTransitionRuntime;if(!id)return;
    ApplyScope* s=FindScope(MotionDiagnostic::Thread(),false);
    if(!s||!s->depth||s->ids[s->depth-1]!=id) {
        if(s){s->admitted=0;s->reentered=1;}
        _InterlockedIncrement((volatile long*)&NativeTransitionDebug.invalid);return;
    }
    --s->depth;
    if(!s->depth) {
        s->admitted=0;s->closing=1;ActionOwnerClear(s->owner);
        s->input=OwnedMotion::Input();s->closing=0;
    }
}
extern "C" unsigned int __cdecl NativeTransitionChooseWeightBits(void* instance,unsigned int eventPath,unsigned int eventBits) {
    void* const sampled=instance;
    using namespace NativeTransitionRuntime;
    instance=DefaultSideWeightSource(instance);
    NativeTransitionEventSampleResumeAddress=image_base()+0x3fe02au;
    NativeTransitionPoseSampleResumeAddress=image_base()+0x3fe0bcu;
    // On every bypass return the untouched memory bits; the wrapper's final
    // FLD reproduces the original float load without a C float return.
    const unsigned int original=field<unsigned int>(instance,0x28);
    if(!NativeFirstPersonTransitionMode)return original;
    ApplyScope* s=FindScope(MotionDiagnostic::Thread(),false);
    if(!s||s->depth!=1||!s->admitted||s->reentered)return original;
    const OwnedMotion::Input& in=s->input;
    if(!SelectedContext(in.context,&in)||!ActionOwnerLive(s->owner,in.actor,in.weapon)||
       s->owner.context!=in.context||!ListContains(in.context,instance)) {
        s->admitted=0;
        _InterlockedIncrement((volatile long*)&NativeTransitionDebug.invalid);return original;
    }
    void* bundle=field<void*>(instance,8);
    void* trigger=field<void*>(instance,0xc);
    const float base=field<float>(instance,0x1c);
    const float effective=field<float>(instance,0x28);
    unsigned int decision=Bypass;
    float projected=effective;
    if(bundle&&trigger&&MovementTriggerAllowed(trigger)&&field<unsigned char>(bundle,0x2b))
        projected=SelectWeight(base,effective,true,true,field<unsigned char>(bundle,0x29),field<unsigned char>(bundle,0x2a),&decision);
    RecordSample(NativeFirstPersonTransitionMode,in.context,instance,bundle,base,effective,projected,decision);
    const unsigned int selected=decision==Applied?FloatBits(projected):original;
    if(MotionDiagnostic::scheduleActive)
        MotionDiagnostic::ScheduleWeight(in,s->ids[0],eventPath,sampled,instance,bundle,decision,original,selected,eventBits);
    return selected;
}

// Exact overwritten prologue: 55 8B EC 53 8B 5D 08. The original context
// function retains its output/class arguments and its native ret 8.
extern "C" __declspec(naked) void NativeTransitionContextApplyOriginal() {__asm {
    push ebp
    mov ebp,esp
    push ebx
    mov ebx,[ebp+8]
    push dword ptr [NativeTransitionContextApplyResumeAddress]
    ret
}}
extern "C" __declspec(naked) void NativeTransitionApplyHook() {__asm {
    push ebp
    mov ebp,esp
    push ecx
    push 0
    pushfd
    pushad
    mov ebp,esp
    sub esp,528
    and esp,-16
    fxsave [esp]
    fninit
    push dword ptr [ebp+24]
    call NativeTransitionApplyEnter
    add esp,4
    mov edx,[ebp+8]
    mov [edx-8],eax
    fxrstor [esp]
    mov esp,ebp
    popad
    popfd
    push dword ptr [ebp+12]
    push dword ptr [ebp+8]
    call NativeTransitionContextApplyOriginal
    pushfd
    pushad
    mov ebp,esp
    sub esp,528
    and esp,-16
    fxsave [esp]
    fninit
    mov eax,[ebp+8]
    push dword ptr [eax-8]
    call NativeTransitionApplyLeave
    add esp,4
    fxrstor [esp]
    mov esp,ebp
    popad
    popfd
    mov esp,ebp
    pop ebp
    ret 8
}}

// Both sampler windows are D9 41 28 D8 49 24. Replace only their first
// loaded scalar, replay the original +24 multiply, then continue with the
// original +20/event-factor operations. The instance is never written.
extern "C" __declspec(naked) void NativeTransitionEventWeightHook() {__asm {
    lea esp,[esp-4]
    pushfd
    pushad
    mov ebp,esp
    sub esp,528
    and esp,-16
    fxsave [esp]
    fninit
    mov eax,[ebp+8]
    push dword ptr [eax+14h]
    push 1
    push dword ptr [ebp+24]
    call NativeTransitionChooseWeightBits
    add esp,12
    mov [ebp+36],eax
    fxrstor [esp]
    mov esp,ebp
    popad
    popfd
    fld dword ptr [esp]
    lea esp,[esp+4]
    fmul dword ptr [ecx+24h]
    push dword ptr [NativeTransitionEventSampleResumeAddress]
    ret
}}
extern "C" __declspec(naked) void NativeTransitionDirectWeightHook() {__asm {
    lea esp,[esp-4]
    pushfd
    pushad
    mov ebp,esp
    sub esp,528
    and esp,-16
    fxsave [esp]
    fninit
    push 3f800000h
    push 0
    push dword ptr [ebp+24]
    call NativeTransitionChooseWeightBits
    add esp,12
    mov [ebp+36],eax
    fxrstor [esp]
    mov esp,ebp
    popad
    popfd
    fld dword ptr [esp]
    lea esp,[esp+4]
    fmul dword ptr [ecx+24h]
    push dword ptr [NativeTransitionPoseSampleResumeAddress]
    ret
}}
