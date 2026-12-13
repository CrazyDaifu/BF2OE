#pragma once

// B420 command interfaces, STATIC_VA. Only template declaration commands run
// through these wrappers; no postprocess shader, per-frame state or camera is
// intercepted. The original command always runs first, including its getter,
// argument handling and side effects.
namespace ModPostProcessZoom {
enum Command { Interference, Frequency, WeaponHudIndex };
static bool finiteNegative(float value) {
    union Word { float value; u32 bits; } word; word.value=value;
    return (word.bits&0x7f800000u)!=0x7f800000u && value<0.f;
}

template<class Access> static u32 execute(Command kind,void* command) {
    const u32 result=Access::original(kind,command);
    if(!Access::enabled() || Access::argumentCount(command)!=1)return result;
    void* postProcess=0;
    if(Access::currentWeaponPostProcess(postProcess) &&
       finiteNegative(Access::interference(postProcess)))
        Access::frequency(postProcess,1.f);
    return result;
}

#ifndef BF2OE_MOD_PP_ZOOM_TEST
struct NativeAccess {
    static u32 original(Command kind,void* command) {
        typedef u32 (__thiscall* Handler)(void*);
        const u32 address=kind==Interference?0x58479au:
            kind==Frequency?0x5849e0u:0x5896a9u;
        return ((Handler)address)(command);
    }
    static bool enabled() { return BF2OELensDisableModPostProcessZoomEnabled()!=0; }
    static u32 argumentCount(void* command) { return *(u32*)((u8*)command+0x20); }
    static bool currentWeaponPostProcess(void*& postProcess) {
        // Original 71AF10 -> 71D140 returns the active template, then calls
        // template vtable+58 with the component identifier. Fetch that template
        // once and query both components on the same owner synchronously.
        typedef void* (__thiscall* ActiveTemplate)(void*);
        void* active=((ActiveTemplate)0x71d140)(*(void**)0x91c1d0);
        if(!active)return false;
        typedef void* (__thiscall* Component)(void*,u32);
        const Component component=*(Component*)(*(u32*)active+0x58);
        if(!component(active,*(u32*)0x892edc))return false; // WeaponHud
        postProcess=component(active,*(u32*)0x892f2c);     // PostProcess
        return postProcess!=0;
    }
    static float interference(void* postProcess) {
        typedef float (__thiscall* Getter)(void*);
        return (*(Getter*)(*(u32*)postProcess+0x30))(postProcess);
    }
    static void frequency(void* postProcess,float value) {
        typedef void (__thiscall* Setter)(void*,float);
        (*(Setter*)(*(u32*)postProcess+0x3c))(postProcess,value);
    }
};
typedef NativeAccess ActiveAccess;
#else
typedef ModPostProcessZoomTestAccess ActiveAccess;
#endif
}

extern "C" __declspec(dllexport) u32 __fastcall ModPostProcessInterferenceCommand(void* command,void*) {
    return ModPostProcessZoom::execute<ModPostProcessZoom::ActiveAccess>(ModPostProcessZoom::Interference,command);
}
extern "C" __declspec(dllexport) u32 __fastcall ModPostProcessFrequencyCommand(void* command,void*) {
    return ModPostProcessZoom::execute<ModPostProcessZoom::ActiveAccess>(ModPostProcessZoom::Frequency,command);
}
extern "C" __declspec(dllexport) u32 __fastcall ModPostProcessWeaponHudCommand(void* command,void*) {
    return ModPostProcessZoom::execute<ModPostProcessZoom::ActiveAccess>(ModPostProcessZoom::WeaponHudIndex,command);
}
