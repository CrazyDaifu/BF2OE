#pragma once
#include "R6BridgeX86.h"
#include "renderer_profiles.hpp"
#include "world_flame_layout.hpp"
#include <cstring>

namespace bf2oe_material_install {
// One startup transaction, before the renderer's D3D factory. Unknown renderers
// retain the original candidate route; this is not a general detour facility.
enum class Result { UnknownRenderer, Installed, AlreadyInstalled, RecoveredFailure, PatchFailure };
static DWORD api_error() {const DWORD value=GetLastError();return value?value:ERROR_GEN_FAILURE;}
static void make_call(BYTE* patch,const BYTE* site,uintptr_t target) {
    const auto displacement=static_cast<int32_t>(target-(reinterpret_cast<uintptr_t>(site)+5));
    memcpy(patch+1,&displacement,4);
}
static bool restore_site(BYTE* site,const BYTE* original,SIZE_T size,DWORD protection) {
    DWORD ignored=0;
    if(!VirtualProtect(site,size,PAGE_EXECUTE_READWRITE,&ignored))return false;
    memcpy(site,original,size);
    const BOOL flushed=FlushInstructionCache(GetCurrentProcess(),site,size);
    const BOOL restored=VirtualProtect(site,size,protection,&ignored);
    return flushed&&restored;
}
static Result install_thermal_post(HMODULE module,DWORD& error) {
    using namespace bf2oe_world_thermal_layout;
    if(!post_matches(module))return Result::UnknownRenderer;
    const uintptr_t base=reinterpret_cast<uintptr_t>(module);
    auto* site=reinterpret_cast<BYTE*>(base+ThermalPostSite);
    BYTE original[5],patch[5]={0xe8,0,0,0,0};
    make_call(patch,site,reinterpret_cast<uintptr_t>(&r6bridge::A8ThermalPost));
    DWORD protection=0,ignored=0;
    if(!VirtualProtect(site,sizeof(patch),PAGE_EXECUTE_READWRITE,&protection)){
        error=api_error();return Result::RecoveredFailure;
    }
    if(!post_matches(module)){
        if(VirtualProtect(site,sizeof(patch),protection,&ignored))return Result::RecoveredFailure;
        error=api_error();return Result::PatchFailure;
    }
    memcpy(original,site,sizeof(original));
    r6bridge::BindThermalPostRenderer(base,false);
    memcpy(site,patch,sizeof(patch));
    if(!FlushInstructionCache(GetCurrentProcess(),site,sizeof(patch)))error=api_error();
    if(!VirtualProtect(site,sizeof(patch),protection,&ignored))error=api_error();
    if(error==ERROR_SUCCESS){
        r6bridge::BindThermalPostRenderer(base,true);
        return Result::Installed;
    }
    // An unconfirmed call patch still forwards to the original helper.
    if(!restore_site(site,original,sizeof(original),protection))return Result::PatchFailure;
    r6bridge::BindThermalPostRenderer(0,false);
    return Result::RecoveredFailure;
}
static Result install_thermal_output(HMODULE module,DWORD& error,uintptr_t siteOffset,uintptr_t hook,
        bool (*matches)(HMODULE),void (*bind)(uintptr_t,bool)) {
    if(!matches(module))return Result::UnknownRenderer;
    const uintptr_t base=reinterpret_cast<uintptr_t>(module);
    auto* site=reinterpret_cast<BYTE*>(base+siteOffset);
    BYTE original[5],patch[5]={0xe8,0,0,0,0};
    make_call(patch,site,hook);
    DWORD protection=0,ignored=0;
    if(!VirtualProtect(site,sizeof(patch),PAGE_EXECUTE_READWRITE,&protection)){
        error=api_error();
        return Result::RecoveredFailure;
    }
    if(!matches(module)){
        if(VirtualProtect(site,sizeof(patch),protection,&ignored))return Result::RecoveredFailure;
        error=api_error();
        return Result::PatchFailure;
    }
    memcpy(original,site,sizeof(original));
    bind(base,false);
    memcpy(site,patch,sizeof(patch));
    if(!FlushInstructionCache(GetCurrentProcess(),site,sizeof(patch)))error=api_error();
    if(!VirtualProtect(site,sizeof(patch),protection,&ignored))error=api_error();
    if(error==ERROR_SUCCESS){
        bind(base,true);
        return Result::Installed;
    }
    if(!restore_site(site,original,sizeof(original),protection))return Result::PatchFailure;
    bind(0,false);
    return Result::RecoveredFailure;
}
static Result install_thermal_final(HMODULE module,DWORD& error) {
    using namespace bf2oe_world_thermal_layout;
    return install_thermal_output(module,error,ThermalFinalSite,
        reinterpret_cast<uintptr_t>(&r6bridge::A8ThermalFinalOutput),final_output_matches,r6bridge::BindThermalFinalOutputRenderer);
}
static Result install_thermal_tinnitus(HMODULE module,DWORD& error) {
    using namespace bf2oe_world_thermal_layout;
    return install_thermal_output(module,error,ThermalTinnitusSite,
        reinterpret_cast<uintptr_t>(&r6bridge::A8ThermalTinnitusOutput),tinnitus_output_matches,r6bridge::BindThermalTinnitusRenderer);
}
static Result install_flame_calls(HMODULE module,DWORD& error) {
    using namespace bf2oe_world_flame_layout;
    if(!matches(module))return Result::UnknownRenderer;
    auto* base=reinterpret_cast<BYTE*>(module);
    // The native sprite helper's five callers share one physical code page.
    // Restore page protection once, alongside the whole set of call edges.
    BYTE* page=base+CodePage;
    DWORD protection=0,ignored=0;
    if(!VirtualProtect(page,CodePageBytes,PAGE_EXECUTE_READWRITE,&protection)){
        error=api_error();return Result::RecoveredFailure;
    }
    if(!matches(module)){
        if(!VirtualProtect(page,CodePageBytes,protection,&ignored)){error=api_error();return Result::PatchFailure;}
        return Result::RecoveredFailure;
    }
    BYTE original[sizeof(Edges)/sizeof(Edges[0])][5]{};
    r6bridge::ConfigureWorldFlame(reinterpret_cast<uintptr_t>(base));
    unsigned i=0;
    for(const auto& edge:Edges){
        BYTE* site=base+edge.site;
        memcpy(original[i++],site,5);
        BYTE patch[5]={0xe8,0,0,0,0};
        make_call(patch,site,reinterpret_cast<uintptr_t>(&r6bridge::A8ScopedFlameDraw));
        memcpy(site,patch,5);
    }
    if(!FlushInstructionCache(GetCurrentProcess(),page,CodePageBytes))error=api_error();
    if(!VirtualProtect(page,CodePageBytes,protection,&ignored))error=api_error();
    if(error==ERROR_SUCCESS)return Result::Installed;
    if(!VirtualProtect(page,CodePageBytes,PAGE_EXECUTE_READWRITE,&ignored))return Result::PatchFailure;
    i=0;
    for(const auto& edge:Edges)memcpy(base+edge.site,original[i++],5);
    const bool flushed=FlushInstructionCache(GetCurrentProcess(),page,CodePageBytes)!=FALSE;
    const bool protectedAgain=VirtualProtect(page,CodePageBytes,protection,&ignored)!=FALSE;
    if(!flushed||!protectedAgain)return Result::PatchFailure;
    r6bridge::ConfigureWorldFlame(0);
    return Result::RecoveredFailure;
}
// Forward supplies a different return address. Reproduce the verified first
// nine bytes with the original caller PC, then run the renderer's own branch.
static uintptr_t terrainReturn,terrainBody;
static HRESULT __declspec(naked) __stdcall terrain_forward(
    uint32_t,uint32_t,int32_t,uint32_t,uint32_t,uint32_t,uint32_t) {
    __asm {
        mov edx,terrainReturn
        sub edx,04b7a2h
        jmp dword ptr [terrainBody]
    }
}

static Result install(HMODULE module,bool enableThermal,DWORD& error) {
    static HMODULE installed=nullptr;error=ERROR_SUCCESS;
    if(installed)return module==installed?Result::AlreadyInstalled:Result::UnknownRenderer;
    if(!module)return Result::UnknownRenderer;
    DWORD target=0,checkedTarget=0;
    const auto entry=draw_entry(module,target);
    if(entry==DrawEntry::Unknown)return Result::UnknownRenderer;
    const bool a8=entry==DrawEntry::A8;
    const HMODULE game=GetModuleHandleW(nullptr);
    bool sceneClear=bf2oe_world_thermal_layout::world_clear_matches(module);
    const auto bridge=a8?&r6bridge::A8ScopedDip:&r6bridge::R6ScopedDip;
    HMODULE pinnedSelf=nullptr,pinnedRenderer=nullptr;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
            reinterpret_cast<LPCWSTR>(&r6bridge::R6ScopedDip),&pinnedSelf)||
       !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
            reinterpret_cast<LPCWSTR>(module),&pinnedRenderer)){
        error=api_error();return Result::RecoveredFailure;
    }
    const uintptr_t base=reinterpret_cast<uintptr_t>(module);
    BYTE* site=reinterpret_cast<BYTE*>(base+bf2oe_world_thermal_layout::DrawSite);
    BYTE* clearSite=reinterpret_cast<BYTE*>(base+bf2oe_world_thermal_layout::WorldClearSite);
    BYTE patch[6]={0xe8,0,0,0,0,0x90};
    BYTE clearPatch[5]={0xe8,0,0,0,0};
    make_call(patch,site,reinterpret_cast<uintptr_t>(bridge));
    make_call(clearPatch,clearSite,reinterpret_cast<uintptr_t>(&r6bridge::A8WorldDepthClear));
    DWORD protect=0;if(!VirtualProtect(site,sizeof(patch),PAGE_EXECUTE_READWRITE,&protect)){
        error=api_error();return Result::RecoveredFailure;}
    DWORD clearProtect=0;
    if(sceneClear&&!VirtualProtect(clearSite,sizeof(clearPatch),PAGE_EXECUTE_READWRITE,&clearProtect)){
        error=api_error();
        sceneClear=false;error=ERROR_SUCCESS;
    }
    // Recheck after protection change; reject a foreign patch before publication.
    if(draw_entry(module,checkedTarget)!=entry||target!=checkedTarget){
        DWORD ignored=0;error=ERROR_ALREADY_EXISTS;
        if(sceneClear&&!VirtualProtect(clearSite,sizeof(clearPatch),clearProtect,&ignored))error=api_error();
        if(!VirtualProtect(site,sizeof(patch),protect,&ignored))error=api_error();
        return Result::RecoveredFailure;
    }
    if(sceneClear&&!bf2oe_world_thermal_layout::world_clear_matches(module)){
        DWORD ignored=0;
        if(!VirtualProtect(clearSite,sizeof(clearPatch),clearProtect,&ignored)){
            error=api_error();VirtualProtect(site,sizeof(patch),protect,&ignored);return Result::RecoveredFailure;
        }
        sceneClear=false;
    }
    // draw_entry already validated the calling convention. All supported
    // entries expose the same pre-dispatch geometry and record; verify the
    // world layout and depth boundary independently of how the draw forwards.
    const bool thermal=sceneClear&&enableThermal&&bf2oe_world_thermal_layout::matches(module,game);
    BYTE original[6];memcpy(original,site,6);
    BYTE clearOriginal[5];
    if(sceneClear)memcpy(clearOriginal,clearSite,sizeof(clearOriginal));
    r6bridge::OriginalDip forward=nullptr;
    if(entry==DrawEntry::ShaderRedux){
        terrainReturn=reinterpret_cast<uintptr_t>(site+5);
        terrainBody=base+target+9;
        forward=&terrain_forward;
    }else if(entry==DrawEntry::R6){
        forward=reinterpret_cast<r6bridge::OriginalDip>(base+target);
    }
    // Both verified adapter routes use the R6 scope ABI. Only A8 owns a direct device call.
    r6bridge::ConfigureForOwnedAdapter({base,!a8,a8},forward);
    if(thermal)r6bridge::ConfigureWorldThermal(base,reinterpret_cast<uintptr_t>(game),
        bf2oe_world_thermal_layout::worn_kit_matches(game));
    memcpy(site,patch,sizeof(patch));installed=module;
    if(sceneClear){
        r6bridge::BindWorldDepthClear(base+bf2oe_world_thermal_layout::ClearHelper);
        memcpy(clearSite,clearPatch,sizeof(clearPatch));
    }
    if(!FlushInstructionCache(GetCurrentProcess(),site,sizeof(patch)))error=api_error();
    if(sceneClear&&!FlushInstructionCache(GetCurrentProcess(),clearSite,sizeof(clearPatch)))error=api_error();
    DWORD ignored=0;
    if(!VirtualProtect(site,sizeof(patch),protect,&ignored))error=api_error();
    if(sceneClear&&!VirtualProtect(clearSite,sizeof(clearPatch),clearProtect,&ignored))error=api_error();
    if(error==ERROR_SUCCESS){
        if(thermal){
            DWORD flameError=ERROR_SUCCESS;
            if(install_flame_calls(module,flameError)==Result::PatchFailure){error=flameError;return Result::PatchFailure;}
            // Post-processing helpers have their own layout checks. A missing
            // optional helper does not remove the verified world mask.
            DWORD postError=ERROR_SUCCESS;
            const auto post=install_thermal_post(module,postError);
            if(post==Result::PatchFailure){error=postError;return Result::PatchFailure;}
            if(post==Result::Installed&&install_thermal_final(module,postError)==Result::PatchFailure){
                error=postError;
                return Result::PatchFailure;
            }
            if(post==Result::Installed){
                postError=ERROR_SUCCESS;
                if(install_thermal_tinnitus(module,postError)==Result::PatchFailure){
                    error=postError;
                    return Result::PatchFailure;
                }
            }
        }
        return Result::Installed;
    }
    // No renderer factory has run. Restore the exact original call on a failed
    // publication transaction; never leave a dangling target on DLL unload.
    const bool drawRestored=restore_site(site,original,sizeof(original),protect);
    const bool clearRestored=!sceneClear||restore_site(clearSite,clearOriginal,sizeof(clearOriginal),clearProtect);
    if(!drawRestored||!clearRestored)return Result::PatchFailure;
    installed=nullptr;r6bridge::ConfigureForOwnedAdapter({},nullptr);r6bridge::BindWorldDepthClear(0);r6bridge::ConfigureWorldThermal(0,0);r6bridge::InvalidateAll();
    return Result::RecoveredFailure;
}
}
