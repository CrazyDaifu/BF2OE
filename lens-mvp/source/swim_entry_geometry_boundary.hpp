#pragma once

#include <windows.h>
#include <cstdint>
#include <cstring>
#include "swim_entry_holster_render.hpp"

namespace bf2oe_swim_entry_boundary {
constexpr unsigned Site=0x3098d;
constexpr unsigned QueueGlobal=0x23e408;
constexpr unsigned BundledMeshTable=0x21b350;
constexpr unsigned BundledMeshDraw=0x105550;
constexpr unsigned PrimaryDrawer=0x5c0;
constexpr unsigned Parts=0x25c;
constexpr unsigned GeomBones=0x1d8;
constexpr unsigned MaxParts=16;

static const BYTE* imageBase;
static void** queueGlobal;
static void __cdecl submit(void* renderer);

struct Submission {
    void* mesh;
    const float** originalBones;
    unsigned originalCount;
    const float* matrices[MaxParts];
    alignas(16) float storage[MaxParts][16];
};
static thread_local Submission submission{};

template<class T> static T& field(void* object,unsigned offset) {
    return *reinterpret_cast<T*>(static_cast<BYTE*>(object)+offset);
}

static void finish() {
    auto* mesh=submission.mesh;
    submission.mesh=nullptr;
    if(!mesh||field<const float**>(mesh,GeomBones)!=submission.matrices)return;
    field<const float**>(mesh,GeomBones)=submission.originalBones;
    field<unsigned>(mesh,GeomBones+4)=submission.originalCount;
}

static bool draw(void* renderer,const bf2oe_swim_entry::Draw& sample) {
    if(submission.mesh||sample.size!=sizeof(sample)||!sample.item||!sample.mesh||
       !sample.worldMatrices||!sample.maxParts||sample.maxParts>MaxParts)return false;
    auto* drawer=field<void*>(renderer,PrimaryDrawer);
    auto* mesh=sample.mesh;
    const auto table=field<const BYTE*>(mesh,0);
    if(!drawer||table!=imageBase+BundledMeshTable||
       field<void*>(sample.item,0x38)!=mesh||!(field<BYTE>(sample.item,4)&1)||
       field<void*>(mesh,0x2ac)!=sample.item||field<unsigned>(mesh,0x28c)!=0)return false;

    const float fov=field<float>(mesh,0x268);
    const auto meshTemplate=field<void*>(mesh,0x258);
    const auto lod=field<void*>(mesh,0x284);
    const auto originalParts=field<const float**>(mesh,Parts);
    if(!(fov>0.f&&fov<3.15f)||!meshTemplate||!field<BYTE>(meshTemplate,0x4c)||
       !lod||!originalParts)return false;
    const unsigned capacity=field<unsigned>(meshTemplate,0x120);
    const unsigned count=field<unsigned>(lod,0);
    if(!count||count>capacity||capacity>sample.maxParts)return false;
    memcpy(submission.storage,sample.worldMatrices,capacity*sizeof(submission.storage[0]));
    for(unsigned part=0;part<capacity;++part)submission.matrices[part]=submission.storage[part];

    // The native 1P queues borrow GeomBones through their last flush. The
    // mesh's regular parts array can be returned as soon as queueing finishes.
    submission.mesh=mesh;
    submission.originalBones=field<const float**>(mesh,GeomBones);
    submission.originalCount=field<unsigned>(mesh,GeomBones+4);
    field<const float**>(mesh,Parts)=submission.matrices;
    using Draw=void (__thiscall*)(void*,void*,void*,int);
    __try {
        reinterpret_cast<Draw>(const_cast<BYTE*>(imageBase+BundledMeshDraw))(
            mesh,field<void*>(drawer,0x28),field<void*>(drawer,0x2c),1);
    } __finally {
        field<const float**>(mesh,Parts)=originalParts;
    }
    return field<const float**>(mesh,GeomBones)==submission.matrices;
}

static __declspec(naked) void after_drawer() {
    __asm {
        pushfd
        pushad
        mov ebp,esp
        sub esp,528
        and esp,-16
        fxsave [esp]
        fninit
        push 01f80h
        ldmxcsr [esp]
        add esp,4
        push esi
        call submit
        add esp,4
        fxrstor [esp]
        mov esp,ebp
        popad
        popfd
        mov eax,queueGlobal
        mov eax,[eax]
        ret
    }
}

static bool matches(const BYTE* base) {
    if(!base)return false;
    constexpr BYTE drawerTail[]={0x8b,0x8e,0xc0,0x05,0x00,0x00,0x8b,0x54,
        0x24,0x14,0x8b,0x01,0x52,0xff,0x50,0x18,0xa1};
    constexpr BYTE drawStart[]={0x55,0x8b,0xec,0x81,0xec,0x4c,0x01,0x00,0x00,0x53,0x8b,0xd9};
    constexpr BYTE bonesQueue[]={0x8b,0x8b,0x5c,0x02,0x00,0x00,0x8b,0x93,0x84,0x02,0x00,0x00,
        0x89,0x8b,0xd8,0x01,0x00,0x00,0x8b,0x0a,0x89,0x8b,0xdc,0x01,0x00,0x00};
    __try {
        const auto dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        if(dos->e_magic!=IMAGE_DOS_SIGNATURE||dos->e_lfanew<=0||dos->e_lfanew>4096)return false;
        const auto pe=reinterpret_cast<const IMAGE_NT_HEADERS32*>(base+dos->e_lfanew);
        return pe->Signature==IMAGE_NT_SIGNATURE&&pe->FileHeader.Machine==IMAGE_FILE_MACHINE_I386&&
            pe->OptionalHeader.Magic==IMAGE_NT_OPTIONAL_HDR32_MAGIC&&
            pe->OptionalHeader.SizeOfImage>=QueueGlobal+sizeof(void*)&&
            !memcmp(base+Site-16,drawerTail,sizeof(drawerTail))&&
            !memcmp(base+BundledMeshDraw,drawStart,sizeof(drawStart))&&
            !memcmp(base+0x106029,bonesQueue,sizeof(bonesQueue))&&
            *reinterpret_cast<const BYTE* const*>(base+Site+1)==base+QueueGlobal&&
            *reinterpret_cast<const BYTE* const*>(base+BundledMeshTable+0x18)==base+BundledMeshDraw;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}

static bool install(HMODULE renderer) {
    auto* base=reinterpret_cast<BYTE*>(renderer);
    if(imageBase)return imageBase==base;
    if(!matches(base))return false;

    auto* site=base+Site;
    BYTE old[5];memcpy(old,site,sizeof(old));
    BYTE patch[5]={0xe8,0,0,0,0};
    const auto displacement=std::uint32_t(reinterpret_cast<std::uintptr_t>(&after_drawer)-
        reinterpret_cast<std::uintptr_t>(site+5));
    memcpy(patch+1,&displacement,sizeof(displacement));
    DWORD protection=0,ignored=0;
    if(!VirtualProtect(site,sizeof(patch),PAGE_EXECUTE_READWRITE,&protection))return false;
    queueGlobal=reinterpret_cast<void**>(base+QueueGlobal);
    memcpy(site,patch,sizeof(patch));
    const bool flushed=FlushInstructionCache(GetCurrentProcess(),site,sizeof(patch))!=FALSE;
    const bool protectedAgain=VirtualProtect(site,sizeof(patch),protection,&ignored)!=FALSE;
    if(flushed&&protectedAgain){imageBase=base;return true;}
    if(VirtualProtect(site,sizeof(patch),PAGE_EXECUTE_READWRITE,&ignored)) {
        memcpy(site,old,sizeof(old));
        FlushInstructionCache(GetCurrentProcess(),site,sizeof(old));
        VirtualProtect(site,sizeof(patch),protection,&ignored);
    }
    return false;
}
}
