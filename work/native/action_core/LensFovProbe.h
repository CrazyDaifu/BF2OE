#pragma once
#include "../../../lens-mvp/source/fov_probe.hpp"
// Only raw observations. No unit/axis inference and no retained engine-object
// dereference. Capture the registered X544 getter source and E91 native setters.
extern "C" void* _ReturnAddress(void);
#pragma intrinsic(_ReturnAddress)
namespace LensFovProbe {
struct Trace {volatile u32 setterSerial,setterPlayer,setterCaller;volatile float target,duration;
    volatile u32 cameraSerial,cameraPlayer,cameraThread;volatile float current;};
static Trace trace={0};
static volatile long probeBusy;
static bool enter(){long before;
    __asm {
        xor eax,eax
        mov edx,1
        mov ecx,offset probeBusy
        lock cmpxchg dword ptr[ecx],edx
        mov before,eax
    }
    return before==0;
}
static void leave(){
    __asm {
        mov ecx,offset probeBusy
        xor eax,eax
        xchg dword ptr[ecx],eax
    }
}
static void setter(void* player,float target,float duration,u32 caller){
    if(!BF2OELensMagnificationPrototypeEnabled()||!enter())return;
    if(trace.setterSerial!=0xffffffffu){trace.setterPlayer=(u32)player;trace.setterCaller=caller;
        trace.target=target;trace.duration=duration;++trace.setterSerial;}
    leave();
}
static void camera(void* player,float raw,u32 caller){
    if(caller!=(u32)engine<void*>(0x453385)||!BF2OELensMagnificationPrototypeEnabled()||!enter())return;
    if(trace.cameraSerial!=0xffffffffu){typedef u32 (__stdcall* ThreadId)();
        trace.cameraPlayer=(u32)player;trace.current=raw;trace.cameraThread=(*engine<ThreadId*>(0x87f104))();++trace.cameraSerial;}
    leave();
}
}
extern "C" float __fastcall BF2OELensFovGetterProbe(void* player,void*){
    const float raw=field<float>(player,0xc4); // replay original FLD input exactly
    LensFovProbe::camera(player,raw,(u32)_ReturnAddress());
    return raw;
}
