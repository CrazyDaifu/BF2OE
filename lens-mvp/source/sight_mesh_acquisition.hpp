#pragma once

#include <windows.h>
#include "renderer_layout.hpp"
#include <d3d9.h>
#include <intrin.h>
#include <cstdint>
#include <cstring>
#include "sight_probe_service.hpp"
#include "model_optic_cache.hpp"
#include "ads_part_binding.hpp"

namespace bf2oe_sight_mesh {
// BundledMeshTemplate with the checked upload layout. Its loader dispatches
// load -> material ranges -> vertex upload -> index upload, in that order.
constexpr uintptr_t TemplateTable=0x21a760;
constexpr uintptr_t Load=0x191e70, Upload=0xe8040, Destroy=0xef2e0;
constexpr uintptr_t LiveMeshTable=0x21b350;
static const BYTE* boundRenderer;
static volatile LONG live;
using LoadMethod=bool (__thiscall*)(void*,void*);
using UploadMethod=void (__thiscall*)(void*);
using DestroyMethod=void* (__thiscall*)(void*,unsigned);
static LoadMethod originalLoad;
static UploadMethod originalUpload;
static DestroyMethod originalDestroy;

template<class T> static T field(const void* object,unsigned offset) {
    T value;
    std::memcpy(&value,static_cast<const BYTE*>(object)+offset,sizeof(value));
    return value;
}

static bool declarationMatches(const void* mesh,bool& normal) {
    // The uploader uses this same CPU declaration via IDirect3DVertexDeclaration9
    // at E8081-E8098, before optional packed vertices replace the raw stream.
    const auto wrapper=field<const void*>(mesh,0xa0);
    auto* declaration=wrapper?field<IDirect3DVertexDeclaration9*>(wrapper,8):nullptr;
    if(!declaration)return false;
    D3DVERTEXELEMENT9 elements[MAXD3DDECLLENGTH+1];
    UINT count=MAXD3DDECLLENGTH+1;
    if(FAILED(declaration->GetDeclaration(elements,&count))||!count||count>MAXD3DDECLLENGTH+1)return false;
    bool position=false,part=false;
    for(UINT i=0;i<count;++i){
        const auto& e=elements[i];
        if(e.Stream==0xff)return i+1==count&&e.Type==D3DDECLTYPE_UNUSED&&position&&part;
        if(e.Stream!=0||e.Offset>=48)return false;
        if(e.Usage==D3DDECLUSAGE_NORMAL&&e.UsageIndex==0)
            normal=e.Offset==12&&e.Type==D3DDECLTYPE_FLOAT3&&e.Method==D3DDECLMETHOD_DEFAULT;
        if(e.Usage==D3DDECLUSAGE_POSITION&&e.UsageIndex==0){
            if(position||e.Offset!=0||e.Type!=D3DDECLTYPE_FLOAT3||e.Method!=D3DDECLMETHOD_DEFAULT)return false;
            position=true;
        }
        if(e.Usage==D3DDECLUSAGE_BLENDINDICES&&e.UsageIndex==0){
            if(part||e.Offset!=24||e.Type!=D3DDECLTYPE_D3DCOLOR||e.Method!=D3DDECLMETHOD_DEFAULT)return false;
            part=true;
        }
    }
    return false;
}

static bool range(const void* vector,unsigned stride,unsigned limit,uintptr_t& begin,unsigned& count) {
    begin=field<uintptr_t>(vector,4);
    const auto end=field<uintptr_t>(vector,8), capacity=field<uintptr_t>(vector,12);
    count=0;
    if(!begin)return !end&&!capacity;
    if((begin|end|capacity)&3u||end<begin||capacity<end||
       (end-begin)%stride||(capacity-begin)%stride||(end-begin)/stride>limit)return false;
    count=unsigned((end-begin)/stride);
    return true;
}

static bool describe(const void* mesh,bf2oe_sight::Borrowed& geometry,unsigned& opaque,bool& normal) {
    if(field<unsigned>(mesh,0xac)!=D3DPT_TRIANGLELIST||field<unsigned>(mesh,0xb0)!=48)return false;
    geometry.vb=field<const BYTE*>(mesh,0x90);
    geometry.ib=field<const BYTE*>(mesh,0x98);
    geometry.stride=48;
    geometry.vcount=field<unsigned>(mesh,0xb4);
    geometry.icount=field<unsigned>(mesh,0xb8);
    if(!geometry.vb||!geometry.ib||!geometry.vcount||geometry.vcount>2000000||
       !geometry.icount||geometry.icount>10000000)return false;

    // EB010 constructs a vector of geometry groups, each containing 16-byte
    // LOD material vectors. Range offsets below are the post-compaction ones
    // consumed by the native draw, never the original file offsets.
    unsigned groups=0;
    uintptr_t groupList=0,lodList=0;
    if(!range(static_cast<const BYTE*>(mesh)+0xcc,16,32,groupList,groups)||!groups||
       !range(reinterpret_cast<const void*>(groupList),16,8,lodList,geometry.count)||!geometry.count)return false;
    bool useful=false;
    for(unsigned i=0;i<geometry.count;++i){
        auto& lod=geometry.lod[i];
        uintptr_t records=0;
        if(!range(reinterpret_cast<const void*>(lodList+16*i),4,128,records,lod.n))return false;
        bool transparent=false;
        for(unsigned j=0;j<lod.n;++j){
            const auto* record=field<const BYTE*>(reinterpret_cast<const void*>(records),4*j);
            if(!record)return false;
            auto& part=lod.segments[j];
            part={field<unsigned>(record,0x164),field<unsigned>(record,0x168),
                  field<unsigned>(record,0x170),field<unsigned>(record,0x16c),field<unsigned>(record,0x160)};
            if(part.alpha>2||part.first>geometry.vcount||part.n>geometry.vcount-part.first||
               part.index>geometry.icount||part.faces>(geometry.icount-part.index)/3)return false;
            transparent|=part.alpha!=0&&part.n&&part.faces;
        }
        if(!transparent)opaque|=1u<<i;
        useful|=lod.n!=0;
    }
    if(!useful||!declarationMatches(mesh,normal))return false;
    if(!normal)for(unsigned i=0;i<geometry.count;++i)if(opaque&(1u<<i))geometry.lod[i].n=0;
    return true;
}

static bool ownTemplate(const void* mesh) {
    return field<const BYTE*>(mesh,0)==boundRenderer+TemplateTable;
}

// Inspect model candidates at upload, independently of the
// larger complete-LOD fullscreen packet budget. No borrowed pointers escape.
static void model_candidate(const bf2oe_sight::Borrowed& source,uintptr_t mesh,unsigned revision,unsigned lod,bool opaque,bool normal){
    __try {
        const auto candidate=bf2oe_model::tube::for_lod(source,lod,opaque,normal);
        if(candidate.curved||candidate.flat||candidate.rings)
            bf2oe_model::catalog.put(mesh,revision,lod,candidate);
    } __except(EXCEPTION_EXECUTE_HANDLER) {return;}
}
struct SplitRecord {uintptr_t key;unsigned generation,revision,lod,mask;};
static SRWLOCK splitLock=SRWLOCK_INIT;
static SplitRecord splits[128]={};
static unsigned nextSplit;
static bool splitParts(uintptr_t key,unsigned lod,unsigned& result){
    result=0;
    const unsigned revision=bf2oe_sight::Revision(key),generation=bf2oe_sight::Generation();
    if(!revision||!generation||!TryAcquireSRWLockShared(&splitLock))return false;
    for(const auto& s:splits)if(s.key==key&&s.lod==lod&&s.generation==generation&&s.revision==revision){
        result=s.mask;break;
    }
    ReleaseSRWLockShared(&splitLock);
    return revision==bf2oe_sight::Revision(key)&&generation==bf2oe_sight::Generation();
}
static void snapshot(void* mesh) {
    const auto key=reinterpret_cast<uintptr_t>(mesh);
    const auto revision=bf2oe_sight::BeginMesh(key);
    if(!revision)return;
    bf2oe_sight::Borrowed geometry;
    __try {
        unsigned opaque=0;bool normal=false;
        if(!describe(mesh,geometry,opaque,normal))return;
        for(unsigned i=0;i<geometry.count;++i)
            if(geometry.lod[i].n){
                const bool solid=(opaque&(1u<<i))!=0;
                model_candidate(geometry,key,revision,i,solid,normal);
                if(i&&!solid){
                    const unsigned mask=bf2oe_part_binding::split(geometry,i);
                    if(mask&&TryAcquireSRWLockExclusive(&splitLock)){
                        splits[nextSplit++%128]={key,bf2oe_sight::Generation(),revision,i,mask};
                        ReleaseSRWLockExclusive(&splitLock);
                    }
                }
                if(solid)continue;
                if(geometry.lod[i].n!=1||bf2oe_sight::detail::singleCandidate(geometry.lod[i],i))
                    bf2oe_sight::Offer(geometry,key,i,revision);
            }
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        bf2oe_sight::RetireMesh(key);
    }
}

static void __fastcall beforeUpload(void* mesh,void*) {
    if(live&&ownTemplate(mesh)&&!field<BYTE>(mesh,0x4c)){
        __declspec(align(16)) unsigned char state[512];
        _fxsave(state);
        snapshot(mesh);
        _fxrstor(state);
    }
    originalUpload(mesh);
}

static bool __fastcall onLoad(void* mesh,void*,void* file) {
    const bool tracked=live&&ownTemplate(mesh);
    if(tracked)bf2oe_sight::RetireMesh(reinterpret_cast<uintptr_t>(mesh));
    const bool result=originalLoad(mesh,file);
    if(tracked&&!result)bf2oe_sight::RetireMesh(reinterpret_cast<uintptr_t>(mesh));
    return result;
}

static void* __fastcall onDestroy(void* mesh,void*,unsigned flags) {
    // Native Release reaches this slot at reference count zero. Retire
    // before EADB0 drops its buffers and before the allocation can be reused.
    if(live&&ownTemplate(mesh))bf2oe_sight::RetireMesh(reinterpret_cast<uintptr_t>(mesh));
    return originalDestroy(mesh,flags);
}

static bool liveLayout(const BYTE* base) {
    constexpr BYTE release[]={0x8b,0x01,0x6a,0x01,0xff,0x90,0xb0,0,0,0};
    constexpr BYTE dispatch[]={0x8b,0x06,0x57,0x8b,0xce,0xff,0x90,0xdc,0,0,0,0x8b,0x16,0x8b,0xce,
        0xff,0x92,0xc4,0,0,0,0x8b,0x06,0x8b,0xce,0xff,0x90,0xc8,0,0,0,0x8b,0x16,0x8b,0xce,0xff,0x92,0xcc,0,0,0};
    constexpr BYTE uploadStart[]={0x55,0x8b,0xec,0x83,0xec,0x74,0x53,0x56,0x8b,0xd9};
    constexpr BYTE loadedDraw[]={0x8b,0x8b,0x58,0x02,0,0,0x80,0x79,0x4c,0};
    __try {
        using namespace bf2oe_renderer_layout;
        const auto* pe=headers(base);
        if(!covers(pe,TemplateTable,0xe0,IMAGE_SCN_MEM_READ)||
           !covers(pe,LiveMeshTable,0x1c,IMAGE_SCN_MEM_READ)||
           !covers(pe,Load,0x68,Code)||!covers(pe,Upload,0x60,Code)||
           !covers(pe,Destroy,0x18,Code)||!covers(pe,0x121740,0x20,Code)||
           !covers(pe,0x105550,0x30,Code))return false;
        constexpr BYTE loadStart[]={0x55,0x8b,0xec,0x56,0x57,0x8b,0x7d,0x08,0x8b,0xf1,0x8b,0x06,0x57,0xff,0x90,0xb8,0,0,0};
        constexpr BYTE destroyStart[]={0x55,0x8b,0xec,0x56,0x8b,0xf1,0xe8,0xc5,0xba,0xff,0xff,0xf6,0x45,0x08,0x01};
        constexpr BYTE declaration[]={0x8b,0x8b,0xa0,0,0,0,0x8b,0x41,0x08,0x8b,0x10,0x83,0xc4,0x04};
        if(memcmp(base+Load,loadStart,sizeof(loadStart))||memcmp(base+Destroy,destroyStart,sizeof(destroyStart))||
           memcmp(base+0xe8081,declaration,sizeof(declaration)))return false;
        const auto* table=base+TemplateTable;
        return field<const BYTE*>(table,8)==base+0x121740&&field<const BYTE*>(table,0xb0)==base+Destroy&&
               field<const BYTE*>(table,0xb4)==base+Load&&field<const BYTE*>(table,0xc8)==base+Upload&&
               field<const BYTE*>(table,0xcc)==base+0x191ef0&&field<const BYTE*>(table,0xdc)==base+0xeb010&&
               field<const BYTE*>(base+LiveMeshTable,0x18)==base+0x105550&&
               !memcmp(base+0x121752,release,sizeof(release))&&!memcmp(base+0x191eae,dispatch,sizeof(dispatch))&&
               !memcmp(base+Upload,uploadStart,sizeof(uploadStart))&&!memcmp(base+0x10556f,loadedDraw,sizeof(loadedDraw));
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}

static bool Install(HMODULE renderer) {
    // Called by the existing renderer attach path before its D3D factory.
    auto* base=reinterpret_cast<BYTE*>(renderer);
    if(boundRenderer)return boundRenderer==base&&live!=0;
    if(!base||!liveLayout(base))return false;
    struct Slot{unsigned offset;void* original;void* replacement;};
    const Slot slots[]={
        {0xb0,base+Destroy,reinterpret_cast<void*>(&onDestroy)},
        {0xb4,base+Load,reinterpret_cast<void*>(&onLoad)},
        {0xc8,base+Upload,reinterpret_cast<void*>(&beforeUpload)}};
    auto* table=base+TemplateTable;
    DWORD protection=0,ignored=0;
    constexpr unsigned length=0xc8-0xb0+sizeof(void*);
    if(!VirtualProtect(table+0xb0,length,PAGE_READWRITE,&protection))return false;
    if(!liveLayout(base)){
        VirtualProtect(table+0xb0,length,protection,&ignored);
        return false;
    }
    originalDestroy=reinterpret_cast<DestroyMethod>(base+Destroy);
    originalLoad=reinterpret_cast<LoadMethod>(base+Load);
    originalUpload=reinterpret_cast<UploadMethod>(base+Upload);
    boundRenderer=base;
    unsigned written=0;
    for(const auto& slot:slots){
        auto* address=reinterpret_cast<void* volatile*>(table+slot.offset);
        if(InterlockedCompareExchangePointer(address,slot.replacement,slot.original)!=slot.original)break;
        ++written;
    }
    if(written==_countof(slots)&&VirtualProtect(table+0xb0,length,protection,&ignored)){
        InterlockedExchange(&live,1);
        return true;
    }
    while(written){
        const auto& slot=slots[--written];
        InterlockedCompareExchangePointer(reinterpret_cast<void* volatile*>(table+slot.offset),slot.original,slot.replacement);
    }
    VirtualProtect(table+0xb0,length,protection,&ignored);
    return false;
}
static void Disable(){InterlockedExchange(&live,0);}
}
