#pragma once
#include "cache.hpp"

// B420's original blur/immunity prefix and its gas-present effect loop stay
// native. Only the all-zero classification is shared by one outer player pass.
namespace particle_gas {
static Cache cache{};
static u8* rendererBase;
static u32 rendererBytes;
static u32 threadId() { return __readfsdword(0x24); }
static bool imageRange(const void* address,u32 bytes) {
    const u32 base=reinterpret_cast<u32>(rendererBase),at=reinterpret_cast<u32>(address);
    return rendererBase&&at>=base&&at-base<=rendererBytes&&bytes<=rendererBytes-(at-base);
}
static bool tableRange(void* object,u32 bytes) {
    return object&&imageRange(field<void*>(object,0),bytes);
}
static bool memberGetter(const u8* code,u32& offset) {
    if(!imageRange(code,7))return false;
    if(code[0]==0x8b&&code[1]==0x41&&code[3]==0xc3) {
        if(code[2]&0x80)return false;
        offset=code[2];return true;
    }
    if(code[0]==0x8b&&code[1]==0x81&&code[6]==0xc3) {
        offset=*reinterpret_cast<const u32*>(code+2);
        return offset<=0x1000;
    }
    return false;
}
struct ReadLive {
    void* manager;
    Classification operator()() const {
        if(!tableRange(manager,0x3c)||field<u8*>(manager,0)!=rendererBase+0x219978||
           method<void*>(manager,0x38)!=rendererBase+0xd7ad0)return Classification::NativeRequired;
        // getInstances() is the verified LEA ECX+10; RET. Match the original
        // loop's repeated begin/end reads, without calling any virtual code.
        const u8* descriptor=static_cast<const u8*>(manager)+0x10;
        for(u32 index=0;;++index) {
            void* const* begin=*reinterpret_cast<void* const* const*>(descriptor+4);
            if(!begin)return Classification::Empty;
            void* const* end=*reinterpret_cast<void* const* const*>(descriptor+8);
            const u32 first=reinterpret_cast<u32>(begin),last=reinterpret_cast<u32>(end);
            if(last<first||((last-first)&3))return Classification::NativeRequired;
            if(index>=(last-first)/4)return Classification::Empty;
            void* instance=begin[index];u32 templateOffset=0;
            if(!tableRange(instance,0x90)||!memberGetter(method<const u8*>(instance,0x8c),templateOffset))
                return Classification::NativeRequired;
            void* objectTemplate=field<void*>(instance,templateOffset);
            if(!tableRange(objectTemplate,0x134))return Classification::NativeRequired;
            const u8* getter=method<const u8*>(objectTemplate,0x130);
            // These five native ABI getter/setter pairs cover the manager's
            // five particle kinds. No weapon, MOD, resource or gas-name list.
            static const u32 getterRva[5]={0x177890,0x17a250,0x181350,0x11fbf0,0x179150};
            static const u32 setterRva[5]={0x1791a0,0x17a240,0x181340,0x1870a0,0x179140};
            static const u32 gasOffset[5]={0x26c,0x21c,0x234,0x18c,0x260};
            bool known=false;
            for(u32 kind=0;kind<5;++kind)if(getter==rendererBase+getterRva[kind]) {
                if(method<const u8*>(objectTemplate,0x12c)!=rendererBase+setterRva[kind])
                    return Classification::NativeRequired;
                known=true;
                if(field<u32>(objectTemplate,gasOffset[kind]))return Classification::NativeRequired;
                break;
            }
            if(!known)return Classification::NativeRequired;
        }
    }
};
}
extern "C" void __cdecl BF2OEGasMutationBegin() { particle_gas::cache.mutationBegin(); }
extern "C" void __cdecl BF2OEGasMutationEnd() { particle_gas::cache.mutationEnd(); }
extern "C" void __cdecl BF2OEGasRendererState(void* module,u32 bytes) {
    particle_gas::cache.mutationBegin();
    particle_gas::rendererBase=static_cast<u8*>(module);particle_gas::rendererBytes=bytes;
    particle_gas::cache.mutationEnd();
}
extern "C" void __cdecl BF2OEGasPassBegin() {
    if(particle_gas::rendererBase&&BF2OEAIEnhancementEnabled())particle_gas::cache.beginPass(particle_gas::threadId());
}
extern "C" void __cdecl BF2OEGasPassEnd() { particle_gas::cache.endPass(particle_gas::threadId()); }
extern "C" u32 __cdecl BF2OEGasSkipEmpty(void* manager) {
    if(!particle_gas::rendererBase||!BF2OEAIEnhancementEnabled())return 0;
    return particle_gas::cache.query(particle_gas::threadId(),reinterpret_cast<u32>(manager),
        particle_gas::ReadLive{manager})==particle_gas::Decision::SkipEmpty;
}
extern "C" __declspec(naked) void ParticleGasPassBeginHook() { __asm {
    pushfd
    pushad
    call BF2OEGasPassBegin
    popad
    popfd
    mov ebx,eax
    mov eax,[ebx+4]
    push eax
    mov eax,fs:[30h]
    mov eax,[eax+8]
    lea eax,[eax+0d2d2h]
    xchg eax,[esp]
    ret
} }
extern "C" __declspec(naked) void ParticleGasPassEndHook() { __asm {
    pushfd
    pushad
    call BF2OEGasPassEnd
    popad
    popfd
    xor bl,bl
    cmp dword ptr [esi+0f4h],0
    push eax
    mov eax,fs:[30h]
    mov eax,[eax+8]
    lea eax,[eax+0d2f4h]
    xchg eax,[esp]
    ret
} }
extern "C" __declspec(naked) void ParticleGasEmptyHook() { __asm {
    pushfd
    pushad
    push esi
    call BF2OEGasSkipEmpty
    add esp,4
    test eax,eax
    jnz empty_scan
    popad
    popfd
    mov edx,[esi]
    push ebx
    mov ecx,esi
    push eax
    mov eax,fs:[30h]
    mov eax,[eax+8]
    lea eax,[eax+101dfah]
    xchg eax,[esp]
    ret
empty_scan:
    popad
    popfd
    push eax
    mov eax,fs:[30h]
    mov eax,[eax+8]
    lea eax,[eax+101f61h]
    xchg eax,[esp]
    ret
} }
