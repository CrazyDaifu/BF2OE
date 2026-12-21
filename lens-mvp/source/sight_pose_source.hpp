#pragma once
#include <windows.h>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include "ads_sight_protocol.hpp"
#include "renderer_layout.hpp"
#include "capture_projection_policy.hpp"
#include "scene_receipt.hpp"

// The verified BundledMesh material submission samples the same near view and
// part transforms it just published to the native drawing parameters.
namespace bf2oe_sight_pose {
struct Projection { unsigned id; float slopeX,slopeY,nearZ; };
struct Matrix { float a[4][3]; };
using Capture = void (__cdecl*)(const bf2oe_ads_sight::Owner&,const Projection&,
                              const Matrix (&)[16],unsigned partCount,bool checkOnly);

constexpr unsigned Site=0x10604d,RendererGlobal=0x23b970;
constexpr unsigned BundledMeshTable=0x21b350,BundledMeshDraw=0x105550;
constexpr unsigned ViewTable=0x21c968,ViewProjectionGetter=0x1c2ee0,NearViewGetter=0xc9d0;
constexpr unsigned ViewSlot=0xfc,ViewInverseMatrix=0x7c,ViewProjectionMatrix=0x13c;
static const BYTE* imageBase;
static bf2oe_ads_sight::Read readOwner;
static std::atomic<Capture> capture{nullptr};
// Optional diagnostic only. Keep numeric facts on this thread, never a
// pointer to a Device/Frame that another thread could destroy.
struct ModelInterval {
    uintptr_t wrapper=0;
    unsigned epoch=0,generation=0;
    uint64_t serial=0;
    bf2oe_scene::ModelTiming timing{};
};
static thread_local ModelInterval interval{};
static void merge_timing(uintptr_t wrapper,const bf2oe_scene::Reset& reset,uint64_t serial,
                         bf2oe_scene::ModelTiming& out){
    if(interval.wrapper!=wrapper||interval.epoch!=reset.device||interval.generation!=reset.generation||
       interval.serial!=serial)return;
    const auto& p=interval.timing;
    if(p.weapon){
        out.note(p.weapon,p.zoom,p.level,p.lod);
        if(!out.poseQpc)out.poseQpc=p.poseQpc;
        out.conflict|=p.conflict;
    }
    interval={};
}

template<class T> static T field(const void* object,unsigned offset) {
    return *reinterpret_cast<const T*>(static_cast<const BYTE*>(object)+offset);
}
static int read_filter(unsigned code) {
    return code==EXCEPTION_ACCESS_VIOLATION||code==EXCEPTION_IN_PAGE_ERROR?
        EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH;
}

static bool decode_projection(const float* matrix,float nativeNear,const float* viewport,Projection& result) {
    const float scaleX=matrix[0],scaleY=matrix[5],depth=matrix[10];
    if(!(scaleX>.087f&&scaleX<100.f&&scaleY>.087f&&scaleY<100.f&&
         depth>=1.f&&depth<10.f&&nativeNear>0.f&&nativeNear<1.f))return false;
    for(unsigned i=0;i<16;++i){
        if(i==0||i==5||i==10||i==14)continue;
        if(matrix[i]!=(i==11?1.f:0.f))return false;
    }
    const float nearZ=-matrix[14]/depth;
    if(!(nearZ>0.f&&nearZ<1.f&&std::fabs(nearZ-nativeNear)<1e-5f))return false;
    for(unsigned i=0;i<4;++i)
        if(!(viewport[i]>=0.f&&viewport[i]<=65536.f)||((i>=2)&&viewport[i]==0.f))return false;

    // Hash only the projection and viewport. Camera transforms change every
    // frame while these lens parameters remain the same.
    const float words[]={scaleX,scaleY,depth,nearZ,viewport[0],viewport[1],viewport[2],viewport[3]};
    unsigned id=2166136261u;
    for(float value:words){unsigned bits;std::memcpy(&bits,&value,sizeof(bits));id=(id^bits)*16777619u;}
    result={id?id:1u,.87f/scaleX,.87f/scaleY,nearZ};
    return true;
}

static const BYTE* current_view() {
    const auto* renderer=field<const BYTE*>(imageBase,RendererGlobal);
    if(!renderer)return nullptr;
    const auto* rendererTable=field<const BYTE*>(renderer,0);
    if(!rendererTable)return nullptr;
    const auto* getter=field<const BYTE*>(rendererTable,0xd4);
    constexpr BYTE getView[]={0x8b,0x81,0xfc,0x00,0x00,0x00,0xc3};
    if(getter!=imageBase+NearViewGetter||std::memcmp(getter,getView,sizeof(getView)))return nullptr;
    const auto* view=field<const BYTE*>(renderer,ViewSlot);
    if(!view||field<const BYTE*>(view,0)!=imageBase+ViewTable||
       field<unsigned>(view,0x18)!=0||(field<unsigned>(view,0x428)&1u))return nullptr;
    if((field<unsigned>(view,0x424)&1u)||field<BYTE>(view,0x42c))return nullptr;
    return view;
}
static bool view_projection(const BYTE* view,Projection& result) {
    return view&&decode_projection(reinterpret_cast<const float*>(view+ViewProjectionMatrix),
        field<float>(view,0x28),reinterpret_cast<const float*>(view+8),result);
}

// Called only for an unfamiliar projection after the verified world clear.
// Do not cache a pointer or accept a projection learned on a previous map.
static bool confirms_near_rows(const float* z,const float* w) noexcept {
    if(!capture.load()||!imageBase)return false;
    __try {
        const auto* view=current_view();
        Projection current{};
        if(!view_projection(view,current))return false;
        return bf2oe_capture_projection::matches_near_view(z,w,
            reinterpret_cast<const float*>(view+0xfc),
            field<float>(view,ViewProjectionMatrix+10*sizeof(float)),current.nearZ);
    } __except(read_filter(GetExceptionCode())) {return false;}
}

static bool affine(const float* matrix) {
    if(matrix[3]!=0.f||matrix[7]!=0.f||matrix[11]!=0.f||matrix[15]!=1.f)return false;
    for(unsigned i=0;i<16;++i)if(!(std::fabs(matrix[i])<100000.f))return false;
    return true;
}
static bool to_camera(const float* world,const float* view,Matrix& result) {
    if(!world||!affine(world))return false;
    for(unsigned row=0;row<4;++row)for(unsigned axis=0;axis<3;++axis){
        float value=0.f;
        for(unsigned i=0;i<4;++i)value+=world[row*4+i]*view[i*4+axis];
        if(!(std::fabs(value)<100000.f))return false;
        result.a[row][axis]=value;
    }
    return true;
}

static const BYTE* displayed_lod(const void* mesh,const bf2oe_ads_sight::Owner& owner) {
    const auto* definition=field<const BYTE*>(mesh,0x258);
    if(!definition||!field<BYTE>(definition,0x4c)||owner.lod>=8)return nullptr;
    const auto* firstGeometry=field<const BYTE*>(definition,0x114);
    const auto lastGeometry=field<std::uintptr_t>(definition,0x118);
    const auto firstGeometryAddress=reinterpret_cast<std::uintptr_t>(firstGeometry);
    const auto* materialGeometry=field<const BYTE*>(definition,0xd0);
    if(!firstGeometry||lastGeometry<firstGeometryAddress||lastGeometry-firstGeometryAddress<32||!materialGeometry)return nullptr;
    const auto lodFirst=field<std::uintptr_t>(firstGeometry,4),lodEnd=field<std::uintptr_t>(firstGeometry,8);
    const auto matFirst=field<std::uintptr_t>(materialGeometry,4),matEnd=field<std::uintptr_t>(materialGeometry,8);
    if(!lodFirst||lodEnd<lodFirst||(lodEnd-lodFirst)%72||(lodEnd-lodFirst)/72<=owner.lod||
       !matFirst||matEnd<matFirst||(matEnd-matFirst)%16||(matEnd-matFirst)/16<=owner.lod)return nullptr;
    const auto* lod=field<const BYTE*>(mesh,0x284);
    if(reinterpret_cast<std::uintptr_t>(lod)!=lodFirst+72*owner.lod||
       field<std::uintptr_t>(mesh,0x288)!=matFirst+16*owner.lod)return nullptr;
    return lod;
}

static void __cdecl after_view(void* mesh,const BYTE* viewProjection) {
    const auto signal=capture.load();
    if(!signal||!mesh||!viewProjection)return;
    // The paired reader fills the entire owner only for a matching draw.
    bf2oe_ads_sight::Owner owner;
    owner.size=sizeof(owner);
    const int mode=readOwner(&owner,reinterpret_cast<unsigned>(mesh));
    const bool checkOnly=mode==bf2oe_ads_sight::CheckProjection;
    if((mode!=bf2oe_ads_sight::IdleDraw&&!checkOnly)||owner.size!=sizeof(owner)||
       owner.renderer!=reinterpret_cast<unsigned>(mesh)||!owner.weapon)return;
    Projection projection{};
    Matrix parts[16]; // Only [0,count) is consumed, and only on IdleDraw.
    unsigned count=0;
    __try {
        const auto* view=current_view();
        if(!view||viewProjection!=view+0xfc||!view_projection(view,projection)||
           field<const BYTE*>(mesh,0)!=imageBase+BundledMeshTable||
           field<unsigned>(mesh,0x2ac)!=owner.weapon||field<unsigned>(mesh,0x258)!=owner.meshTemplate||
           field<unsigned>(mesh,0x28c)||field<unsigned>(mesh,0x290)!=owner.lod||
           field<unsigned>(mesh,0x268)!=owner.fovBits)return;
        const auto* lod=displayed_lod(mesh,owner);
        const auto* bones=field<const float* const*>(mesh,0x25c);
        const auto* worldToView=reinterpret_cast<const float*>(view+ViewInverseMatrix);
        if(!lod||(!checkOnly&&(!bones||bones!=field<const float* const*>(mesh,0x1d8)||!affine(worldToView))))return;
        count=field<unsigned>(lod,0);
        const auto* definition=field<const BYTE*>(mesh,0x258);
        if(!count||count>16||count>field<unsigned>(definition,0x120)||count!=field<unsigned>(mesh,0x1dc))return;
        if(!checkOnly)for(unsigned i=0;i<count;++i)if(!to_camera(bones[i],worldToView,parts[i]))return;
        if(interval.wrapper){
            const auto renderer=field<const BYTE*>(imageBase,RendererGlobal);
            if(renderer&&field<uintptr_t>(renderer,0x0c)==interval.wrapper){
                auto& t=interval.timing;
                t.note(owner.weapon,owner.zoom,owner.level,owner.lod);
                if(!t.poseQpc)t.poseQpc=bf2oe_scene::now();
            }
        }
    } __except(read_filter(GetExceptionCode())) { return; }
    signal(owner,projection,parts,count,checkOnly);
}

static __declspec(naked) void projection_boundary() {
    __asm {
        pushfd
        cmp dword ptr [ebx+268h],0bf800000h
        je native
        cmp dword ptr [ebp-1ch],0
        jne native
        pushad
        mov ebp,esp
        sub esp,528
        and esp,-16
        fxsave [esp]
        cld
        fninit
        push 01f80h
        ldmxcsr [esp]
        add esp,4
        push eax
        push ebx
        call after_view
        add esp,8
        fxrstor [esp]
        mov esp,ebp
        popad
      native:
        popfd
        fld dword ptr [eax+0ch]
        fld dword ptr [eax+08h]
        ret
    }
}

static bool matches(const BYTE* base) {
    constexpr BYTE viewFetch[]={0x74,0x0a,0x8b,0x11,0xff,0x92,0xd4,0x00,0x00,0x00};
    constexpr BYTE beforeCopy[]={0x8b,0x10,0x8b,0xc8,0xff,0x92,0x84,0x00,0x00,0x00,0xd9,0x40,0x0c,0xd9,0x40,0x08};
    constexpr BYTE firstMaterial[]={0xc7,0x45,0xe4,0x00,0x00,0x00,0x00,0x0f,0x86,0x02,0x0b,0x00,0x00};
    constexpr BYTE viewReturn[]={0x8d,0x86,0xfc,0x00,0x00,0x00,0x5e,0xc3};
    __try {
        using namespace bf2oe_renderer_layout;
        const auto* pe=headers(base);
        return covers(pe,BundledMeshDraw,Site+6-BundledMeshDraw,Code)&&
            covers(pe,ViewProjectionGetter,0x34,Code)&&covers(pe,NearViewGetter,8,Code)&&
            covers(pe,BundledMeshTable,0x1c,IMAGE_SCN_MEM_READ)&&covers(pe,ViewTable,0x88,IMAGE_SCN_MEM_READ)&&
            covers(pe,RendererGlobal,4,Data)&&
            !std::memcmp(base+0x106018,viewFetch,sizeof(viewFetch))&&
            !std::memcmp(base+0x105c91,firstMaterial,sizeof(firstMaterial))&&
            !std::memcmp(base+0x106043,beforeCopy,sizeof(beforeCopy))&&
            !std::memcmp(base+0x1c2f0c,viewReturn,sizeof(viewReturn))&&
            field<const BYTE*>(base+BundledMeshTable,0x18)==base+BundledMeshDraw&&
            field<const BYTE*>(base+ViewTable,0x84)==base+ViewProjectionGetter;
    } __except(read_filter(GetExceptionCode())) { return false; }
}

static bool install(HMODULE renderer,bf2oe_ads_sight::Read read,Capture signal) {
    auto* base=reinterpret_cast<BYTE*>(renderer);
    if(imageBase)return imageBase==base&&readOwner==read&&capture.load()==signal;
    if(!base||!read||!signal||!matches(base))return false;
    HMODULE resident=nullptr;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
            reinterpret_cast<LPCWSTR>(&projection_boundary),&resident))return false;
    auto* site=base+Site;
    BYTE original[6],patch[6]={0xe8,0,0,0,0,0x90};
    std::memcpy(original,site,sizeof(original));
    const auto offset=std::uint32_t(reinterpret_cast<std::uintptr_t>(&projection_boundary)-
        reinterpret_cast<std::uintptr_t>(site+5));
    std::memcpy(patch+1,&offset,sizeof(offset));
    DWORD protection=0,ignored=0;
    if(!VirtualProtect(site,sizeof(patch),PAGE_EXECUTE_READWRITE,&protection))return false;
    if(!matches(base)){
        VirtualProtect(site,sizeof(patch),protection,&ignored);
        return false;
    }
    imageBase=base;readOwner=read;capture.store(signal);
    std::memcpy(site,patch,sizeof(patch));
    const bool flushed=FlushInstructionCache(GetCurrentProcess(),site,sizeof(patch))!=FALSE;
    const bool restored=VirtualProtect(site,sizeof(patch),protection,&ignored)!=FALSE;
    if(flushed&&restored)return true;
    capture.store(nullptr);
    if(VirtualProtect(site,sizeof(patch),PAGE_EXECUTE_READWRITE,&ignored)){
        std::memcpy(site,original,sizeof(original));
        FlushInstructionCache(GetCurrentProcess(),site,sizeof(original));
        VirtualProtect(site,sizeof(original),protection,&ignored);
    }
    return false;
}

static void disable() { capture.store(nullptr); }
}
