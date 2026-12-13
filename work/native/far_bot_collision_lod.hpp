#pragma once
#include <intrin.h>

// Optional distant bot movement collision approximation. The 5 standing probes
// are reduced to the existing indices 0/2/4; crouch/prone remain native.
// This deliberately changes distant bot contact physics, not projectile rays.
extern "C" volatile u32 FarBotCollisionOwnerThread=0;
namespace far_bot_collision_lod {
static bool validCoordinateBits(u32 x) {
    // Finite, bounded coordinates; +/-1,000,000 world units are sufficient.
    return (x&0x7fffffffu)<=0x49742400u;
}
static bool validPosition(const float* p) {
    const u32* b=reinterpret_cast<const u32*>(p);
    return validCoordinateBits(b[0])&&validCoordinateBits(b[1])&&validCoordinateBits(b[2]);
}
static void recordReduction() {
    // Single writer already selected by the CBM1 collector. A first event
    // before owner selection and a stop's in-flight tail may be omitted.
    if(CollisionBatchMetrics.enabled!=1u ||
       CollisionBatchMetrics.ownerTid!=__readfsdword(0x24) ||
       (CollisionBatchMetrics.revision&1u))return;
    collision_batch_metrics::writeBegin();
    if(CollisionBatchMetrics.enabled==1u && CollisionBatchMetrics.ownerTid==__readfsdword(0x24))
        ++CollisionBatchMetrics.bins[1].reserved;
    collision_batch_metrics::writeEnd();
}
static __declspec(noinline) void __fastcall apply(u32 frame,void* actor) {
    if(RuntimeConfig.magic!=0x32434642u || RuntimeConfig.version!=RuntimeConfigVersion ||
       !RuntimeConfig.FarBotCollisionPrecisionEnabled || !frame || !actor)return;
    u32* count=reinterpret_cast<u32*>(frame-4u);
    u32* spacingBits=reinterpret_cast<u32*>(frame-0x1cu);
    if(*count!=5u)return;
    const u32 bits=*spacingBits,exponent=(bits>>23)&255u;
    if((bits>>31)||!exponent||exponent>=254u)return;

    // 2EE758's EBX has both verified Soldier interfaces. Do not infer Bot
    // status from being merely non-local; require a current Player backlink.
    if(field<void*>(actor,0)!=engine<void*>(0x8e80f8) ||
       field<void*>(actor,0x154)!=engine<void*>(0x8e7f80) ||
       field<void*>(actor,0x15c)!=engine<void*>(0x8e7ea0) ||
       (field<u32>(actor,4)&0x20u) || field<void*>(actor,0x28))return;
    void* response=*reinterpret_cast<void**>(frame-0x60u);
    if(!response || field<void*>(response,0x18)!=actor)return;
    void* proxy=field<void*>(actor,0x168);if(!proxy)return;
    void* player=field<void*>(proxy,4);if(!player || field<void*>(player,0)!=engine<void*>(0x8ac530) ||
       !field<u8>(player,0xd4) || !field<u8>(player,0xd5))return;
    const u32 team=field<u32>(player,0xd8);if(team<1u||team>2u)return;
    void* controlled=field<void*>(player,0x80);
    if(!controlled || field<void*>(controlled,4)!=actor)return;
    void* logic=*engine<void**>(0x99ef80);
    if(!logic || field<void*>(logic,0)!=engine<void*>(0x8aa9e8) || !field<u8>(logic,0x3a))return;
    void* localPlayer=LocalInfantryAccess::currentLocalPlayer();
    if(!localPlayer || localPlayer==player || field<void*>(localPlayer,0)!=engine<void*>(0x8ac530) ||
       field<u8>(localPlayer,0xd4) || !field<u8>(localPlayer,0xd5))return;
    void* local=local_actor();
    if(!local||local==actor||!LocalInfantryAccess::aliveAndControlled(local))return;
    if(field<void*>(local,0)!=engine<void*>(0x8e80f8) ||
       field<void*>(local,0x154)!=engine<void*>(0x8e7f80) ||
       field<void*>(local,0x15c)!=engine<void*>(0x8e7ea0))return;
    const u32 localFlags=field<u32>(local,4);
    // Never use the cached local transform while its position is dirty.
    if((localFlags&0x20u)||((localFlags&0x88000u)==0x80000u))return;
    const float* p=reinterpret_cast<const float*>(frame-0xa4u);
    const float* q=reinterpret_cast<const float*>(reinterpret_cast<const u8*>(local)+0xb8);
    if(!validPosition(p)||!validPosition(q))return;
    const float dx=p[0]-q[0],dy=p[1]-q[1],dz=p[2]-q[2];
    if(dx*dx+dy*dy+dz*dz<2500.0f)return;

    // For positive normal finite spacing, increasing its exponent is exactly
    // x2 with no FP instruction; index 0/1/2 equals original 0/2/4.
    *spacingBits=bits+0x00800000u;
    *count=3u;
    recordReduction();
}
}

static_assert(offsetof(Config,FarBotCollisionPrecisionEnabled)==676,"FarBot precision config offset");
#ifdef BF2OE_FAR_LOD_TEST
extern "C" u32 FarBotCollisionFixtureContinuation;
#endif
extern "C" __declspec(naked) void FarBotCollisionPrecisionHook() {
    __asm {
        pushfd
        cmp dword ptr [RuntimeConfig+676],0
        je resume
        cmp dword ptr [ebp-4],5
        jne resume
        cmp dword ptr [FarBotCollisionOwnerThread],0
        je resume
        push eax
        mov eax,fs:[24h]
        cmp eax,dword ptr [FarBotCollisionOwnerThread]
        pop eax
        jne resume
        pushad
        // Save the full per-thread x87/XMM/MXCSR state. Stack is realigned
        // before FXSAVE; EDI is nonvolatile across the __fastcall helper.
        mov edi,esp
        sub esp,544
        and esp,0xfffffff0
        fxsave [esp]
        mov eax,fs:[34h]
        mov [esp+512],eax
        // Use an empty private x87 stack for any native getters the helper
        // invokes; FXRSTOR restores the original registers/control/status.
        fninit
        stmxcsr dword ptr [esp+520]
        or dword ptr [esp+520],01f80h
        ldmxcsr dword ptr [esp+520]
        // Native/C++ callees assume the ABI's forward string direction.
        // The incoming EFLAGS (including DF) is restored at resume.
        cld
        mov ecx,ebp
        mov edx,ebx
        call far_bot_collision_lod::apply
        fxrstor [esp]
        mov eax,[esp+512]
        mov fs:[34h],eax
        mov esp,edi
        popad
    resume:
        popfd
        // B420 original six bytes at 2EE758.
        mov eax,dword ptr [ebx+15ch]
        push eax
#ifdef BF2OE_FAR_LOD_TEST
        mov eax,dword ptr [FarBotCollisionFixtureContinuation]
#else
        mov eax,fs:[30h]
        mov eax,[eax+8]
        lea eax,[eax+2ee75eh]
#endif
        xchg eax,[esp]
        ret
    }
}
