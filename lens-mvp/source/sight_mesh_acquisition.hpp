#pragma once

#include <windows.h>
#include <bcrypt.h>
#include <d3d9.h>
#include <intrin.h>
#include <cstdint>
#include <cstring>
#include "sight_probe_service.hpp"

namespace bf2oe_sight_mesh {
// BundledMeshTemplate in the verified C867 RendDX9. Its loader dispatches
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

static bool declarationMatches(const void* mesh) {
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

static bool describe(const void* mesh,bf2oe_sight::Borrowed& geometry) {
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
        if(lod.n<2||!transparent)lod.n=0;
        useful|=lod.n!=0;
    }
    return useful&&declarationMatches(mesh);
}

static bool ownTemplate(const void* mesh) {
    return field<const BYTE*>(mesh,0)==boundRenderer+TemplateTable;
}

static void snapshot(void* mesh) {
    const auto key=reinterpret_cast<uintptr_t>(mesh);
    const auto revision=bf2oe_sight::BeginMesh(key);
    if(!revision)return;
    bf2oe_sight::Borrowed geometry;
    __try {
        if(!describe(mesh,geometry))return;
        for(unsigned i=0;i<geometry.count;++i)
            if(geometry.lod[i].n)bf2oe_sight::Offer(geometry,key,i,revision);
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

static bool exactDiskImage(HMODULE renderer) {
    constexpr BYTE expected[]={
        0xc8,0x67,0x21,0xcf,0xc5,0x23,0x38,0x5c,0xf3,0x94,0x91,0xc4,0x5a,0xf9,0x5a,0xbc,
        0xd5,0x0d,0x72,0xac,0x58,0xc8,0xb0,0x1c,0xee,0xeb,0x04,0xe5,0x6c,0x08,0x64,0x65};
    WCHAR path[32768];
    const DWORD length=GetModuleFileNameW(renderer,path,DWORD(_countof(path)));
    if(!length||length>=_countof(path))return false;
    const HANDLE input=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(input==INVALID_HANDLE_VALUE)return false;
    LARGE_INTEGER bytes{};
    if(!GetFileSizeEx(input,&bytes)||bytes.QuadPart!=2741248){CloseHandle(input);return false;}
    const HANDLE mapping=CreateFileMappingW(input,nullptr,PAGE_READONLY,0,0,nullptr);
    CloseHandle(input);
    if(!mapping)return false;
    const auto* image=static_cast<const BYTE*>(MapViewOfFile(mapping,FILE_MAP_READ,0,0,0));
    CloseHandle(mapping);
    if(!image)return false;

    WCHAR system[MAX_PATH];
    constexpr WCHAR suffix[]=L"\\bcrypt.dll";
    const UINT len=GetSystemDirectoryW(system,UINT(_countof(system)));
    HMODULE crypto=nullptr;
    if(len&&len+_countof(suffix)<=_countof(system)){
        std::memcpy(system+len,suffix,sizeof(suffix));
        crypto=LoadLibraryW(system);
    }
    bool result=false;
    if(crypto){
        const auto open=reinterpret_cast<decltype(&BCryptOpenAlgorithmProvider)>(GetProcAddress(crypto,"BCryptOpenAlgorithmProvider"));
        const auto make=reinterpret_cast<decltype(&BCryptCreateHash)>(GetProcAddress(crypto,"BCryptCreateHash"));
        const auto feed=reinterpret_cast<decltype(&BCryptHashData)>(GetProcAddress(crypto,"BCryptHashData"));
        const auto finish=reinterpret_cast<decltype(&BCryptFinishHash)>(GetProcAddress(crypto,"BCryptFinishHash"));
        const auto drop=reinterpret_cast<decltype(&BCryptDestroyHash)>(GetProcAddress(crypto,"BCryptDestroyHash"));
        const auto close=reinterpret_cast<decltype(&BCryptCloseAlgorithmProvider)>(GetProcAddress(crypto,"BCryptCloseAlgorithmProvider"));
        BCRYPT_ALG_HANDLE algorithm=nullptr;
        BCRYPT_HASH_HANDLE hash=nullptr;
        if(open&&make&&feed&&finish&&drop&&close&&open(&algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,0)>=0){
            if(make(algorithm,&hash,nullptr,0,nullptr,0,0)>=0){
                BYTE digest[32];
                result=feed(hash,const_cast<BYTE*>(image),ULONG(bytes.QuadPart),0)>=0&&
                       finish(hash,digest,sizeof(digest),0)>=0&&std::memcmp(expected,digest,sizeof(digest))==0;
                drop(hash);
            }
            close(algorithm,0);
        }
        FreeLibrary(crypto);
    }
    UnmapViewOfFile(image);
    return result;
}

static bool liveLayout(const BYTE* base) {
    constexpr BYTE release[]={0x8b,0x01,0x6a,0x01,0xff,0x90,0xb0,0,0,0};
    constexpr BYTE dispatch[]={0x8b,0x06,0x57,0x8b,0xce,0xff,0x90,0xdc,0,0,0,0x8b,0x16,0x8b,0xce,
        0xff,0x92,0xc4,0,0,0,0x8b,0x06,0x8b,0xce,0xff,0x90,0xc8,0,0,0,0x8b,0x16,0x8b,0xce,0xff,0x92,0xcc,0,0,0};
    constexpr BYTE uploadStart[]={0x55,0x8b,0xec,0x83,0xec,0x74,0x53,0x56,0x8b,0xd9};
    constexpr BYTE loadedDraw[]={0x8b,0x8b,0x58,0x02,0,0,0x80,0x79,0x4c,0};
    __try {
        const auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        if(dos->e_magic!=IMAGE_DOS_SIGNATURE||dos->e_lfanew<=0||dos->e_lfanew>4096)return false;
        const auto* pe=reinterpret_cast<const IMAGE_NT_HEADERS32*>(base+dos->e_lfanew);
        if(pe->Signature!=IMAGE_NT_SIGNATURE||pe->FileHeader.Machine!=IMAGE_FILE_MACHINE_I386||
           pe->FileHeader.TimeDateStamp!=0x4aa4de2d||pe->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR32_MAGIC||
           pe->OptionalHeader.SizeOfImage!=0x2cc000)return false;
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
    if(!base||!liveLayout(base)||!exactDiskImage(renderer))return false;
    struct Slot{unsigned offset;void* original;void* replacement;};
    const Slot slots[]={
        {0xb0,base+Destroy,reinterpret_cast<void*>(&onDestroy)},
        {0xb4,base+Load,reinterpret_cast<void*>(&onLoad)},
        {0xc8,base+Upload,reinterpret_cast<void*>(&beforeUpload)}};
    auto* table=base+TemplateTable;
    DWORD protection=0,ignored=0;
    constexpr unsigned length=0xc8-0xb0+sizeof(void*);
    if(!VirtualProtect(table+0xb0,length,PAGE_READWRITE,&protection))return false;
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
