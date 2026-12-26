#pragma once
#include "renderer_layout.hpp"
#include <windows.h>
#include <cstdint>
#include <cstring>

namespace bf2oe_world_thermal_layout {
inline constexpr uintptr_t DrawSite=0x4b79d;
inline constexpr uintptr_t WorldClearSite=0x30f51;
inline constexpr uintptr_t ClearHelper=0x5750;
inline constexpr uintptr_t ThermalPostSite=0x310d4;
inline constexpr uintptr_t ThermalPostHelper=0x51ab0;
inline constexpr uintptr_t ThermalFinalSite=0x51b03;
inline constexpr uintptr_t ThermalFinalHelper=0x864f0;
inline constexpr uintptr_t ThermalTinnitusSite=0x51994;
inline constexpr uintptr_t ThermalTinnitusHelper=0x864b0;
inline constexpr uintptr_t SkinnedVtable=0x221410;
inline constexpr uintptr_t SoldierTemplateVtable=0x4f17c8;
inline constexpr uintptr_t SoldierInstanceVtable=0x4e80f8;
inline constexpr uintptr_t PlayerVtable=0x4ac530;
inline constexpr uintptr_t PlayerTeamGetter=0x104ac0;
inline constexpr uintptr_t KitInstanceVtable=0x4e5fb0;
inline constexpr uintptr_t KitTemplateVtable=0x4e5e48;
inline constexpr uintptr_t KitTemplateTypeGetter=0x196600;
inline constexpr uintptr_t BundledVtable=0x21b350;
inline constexpr uintptr_t PcoInstanceVtable=0x4f2430;
inline constexpr uintptr_t PcoControlVtable=0x4f22b8;
inline constexpr uintptr_t PcoControlOffset=0x154;
inline constexpr uintptr_t PcoOccupantOffset=0x170;
inline constexpr uintptr_t PcoOccupantGetter=0x1c1ff0;
inline constexpr uintptr_t PcoTemplateVtable=0x4f25e0;
inline constexpr uintptr_t PhysicsTemplateVtable=0x4f2958;

inline bool post_matches(HMODULE module) {
    if(!module)return false;
    const auto* r=reinterpret_cast<const BYTE*>(module);
    const uintptr_t base=reinterpret_cast<uintptr_t>(module);
    static constexpr BYTE before[]={0x8b,0x0d};
    static constexpr BYTE callAndTail[]={0xe8,0xd7,0x09,0x02,0x00,0xb9};
    static constexpr BYTE after[]={0xe8,0x1d,0x69,0x01,0x00,0x80,0xbe,0xa8,0x06,0x00,0x00,0x00};
    static constexpr BYTE entry[]={0x56,0x8b,0xf1,0x8b,0x0d};
    static constexpr BYTE entryTail[]={0xe8,0xc2,0x8a,0xfb,0xff,0x84,0xc0,0x74,0x19};
    static constexpr BYTE dispatch[]={0x8b,0xce,0xe8,0xee,0xfe,0xff,0xff,0x84,0xc0,0x5e,0x74,0x21};
    static constexpr BYTE returnHead[]={0x8b,0x0d};
    static constexpr BYTE returnTail[]={0x6a,0x00,0xe8,0x7a,0x78,0xfd,0xff,0xc3};
    // These are the effect dispatch gates, before the unconditional output blit.
    static constexpr BYTE flagsBeforeAmount[]={0x53,0x56,0x8b,0xf1,0x80,0xbe,0xd4,0x00,0x00,0x00,0x00,0xb3,0x01,
        0x74,0x07,0xe8,0x6c,0xdb,0xff,0xff,0xeb,0x0d,0x80,0x7e,0x25,0x00,0x74,0x07,0x8b,0xce,0xe8,0x0d,0xe3,
        0xff,0xff,0x80,0xbe,0xfa,0x00,0x00,0x00,0x00,0x74,0x07,0x8b,0xce,0xe8,0xcd,0xf8,0xff,0xff,
        0xd9,0x86,0xe0,0x00,0x00,0x00,0xd8,0x1d};
    static constexpr BYTE amountAndMode[]={0xdf,0xe0,0xf6,0xc4,0x41,0x75,0x07,0x8b,0xce,0xe8,0x43,0xd7,0xff,
        0xff,0x83,0xbe,0x64,0x01,0x00,0x00,0x01,0x75,0x25};
    static constexpr BYTE flagsAfterMode[]={0x80,0x7e,0x27,0x00,0x74,0x09,0x8b,0xce,0x32,0xdb,0xe8,0x16,0xe7,
        0xff,0xff,0x8b,0xb6,0x00,0x02,0x00,0x00,0x85,0xf6,0x74,0x3b};
    __try {
        auto relocated=[&](uintptr_t field,uintptr_t target){
            uint32_t value=0;
            std::memcpy(&value,r+field,sizeof(value));
            return value==base+target;
        };
        return !memcmp(r+0x310ce,before,sizeof(before))&&relocated(0x310d0,0x23f7c0)&&
               !memcmp(r+ThermalPostSite,callAndTail,sizeof(callAndTail))&&relocated(0x310da,0x23d6c0)&&
               !memcmp(r+0x310de,after,sizeof(after))&&!memcmp(r+ThermalPostHelper,entry,sizeof(entry))&&
               relocated(0x51ab5,0x23b970)&&!memcmp(r+0x51ab9,entryTail,sizeof(entryTail))&&
               !memcmp(r+0x51adb,dispatch,sizeof(dispatch))&&!memcmp(r+0x51b29,returnHead,sizeof(returnHead))&&
               relocated(0x51b2b,0x23d098)&&!memcmp(r+0x51b2f,returnTail,sizeof(returnTail))&&
               !memcmp(r+0x519d0,flagsBeforeAmount,sizeof(flagsBeforeAmount))&&relocated(0x51a0b,0x1dde64)&&
               *reinterpret_cast<const uint32_t*>(r+0x1dde64)==0&&
               !memcmp(r+0x51a0f,amountAndMode,sizeof(amountAndMode))&&!memcmp(r+0x51a4b,flagsAfterMode,sizeof(flagsAfterMode));
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}

inline bool final_output_matches(HMODULE module) {
    if(!module)return false;
    const auto* bytes=reinterpret_cast<const BYTE*>(module);
    const uintptr_t base=reinterpret_cast<uintptr_t>(module);
    static constexpr BYTE arguments[]={0x8b,0x88,0x88,0x07,0x00,0x00,0x6a,0x00,0x6a,0x00,0x6a,0x01,0x6a,0x01,0x51,0x8b,0x0d};
    static constexpr BYTE call[]={0x6a,0x00,0xe8,0xe8,0x49,0x03,0x00};
    static constexpr BYTE forwarding[]={0x55,0x8b,0xec,0x56,0x57,0x8b,0x7d,0x0c,0x8b,0xf1,0x8b,0xcf,0xe8,0x0f,0xe6,0xf8,0xff,
        0x8b,0x4d,0x1c,0x8b,0x55,0x18,0x51,0x8b,0x4d,0x14,0x52,0x8b,0x55,0x10,0x51,0x8b,0x4d,0x08,0x52,0x66,0x8b,0x50,0x04,
        0x66,0x8b,0x00,0x57,0x51,0x8b,0xce,0x52,0x50,0xe8,0x2a,0xfe,0xff,0xff,0x5f,0x5e,0x5d,0xc2,0x18,0x00};
    static constexpr BYTE defaultTarget[]={0x68,0xff,0xff,0xff,0x7f,0x6a,0x00,0x6a,0x00,0x6a,0x00,0xe8,0x88,0xf4,0xf7,0xff};
    static constexpr BYTE quad[]={0x6a,0x04,0x52,0x50,0xe8,0x24,0xf3,0xf7,0xff};
    __try {
        return bytes[0x51ae7]==0xa1&&*reinterpret_cast<const uint32_t*>(bytes+0x51ae8)==base+0x23d098&&
            !memcmp(bytes+0x51aec,arguments,sizeof(arguments))&&
            *reinterpret_cast<const uint32_t*>(bytes+0x51afd)==base+0x249978&&
            !memcmp(bytes+0x51b01,call,sizeof(call))&&
            !memcmp(bytes+ThermalFinalHelper,forwarding,sizeof(forwarding))&&
            !memcmp(bytes+0x863f8,defaultTarget,sizeof(defaultTarget))&&
            !memcmp(bytes+0x86463,quad,sizeof(quad));
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}

inline bool tinnitus_output_matches(HMODULE module) {
    if(!module)return false;
    const auto* r=reinterpret_cast<const BYTE*>(module);
    const uintptr_t base=reinterpret_cast<uintptr_t>(module);
    // This branch selects the default target and suppresses the later scene blit.
    static constexpr BYTE selectDefault[]={0x6a,0x00,0x32,0xdb,0xe8,0x6c,0x79,0xfd,0xff,0x8b,0xce,0xe8,0x25,0xfd,0xff,0xff};
    static constexpr BYTE callAndTail[]={0x6a,0x00,0xe8,0x17,0x4b,0x03,0x00,0x8b,0x8e,0x78,0x01,0x00,0x00,0xe8,0xec,0xbf,0xfc,0xff};
    static constexpr BYTE quadHelper[]={0x8b,0xcf,0x50,0xe8,0xa8,0xfc,0xff,0xff,0x5f,0x5e,0x5d,0xc2,0x04,0x00};
    static constexpr BYTE quadDraw[]={0x6a,0x04,0x52,0x50,0xe8,0xac,0xf5,0xf7,0xff,0x5f,0x5e,0x5d,0xc2,0x0c,0x00};
    __try {
        return r[0x51a35]==0x8b&&r[0x51a36]==0x0d&&*reinterpret_cast<const uint32_t*>(r+0x51a37)==base+0x23d098&&
            !memcmp(r+0x51a3b,selectDefault,sizeof(selectDefault))&&
            r[0x5198c]==0x8b&&r[0x5198d]==0x0d&&*reinterpret_cast<const uint32_t*>(r+0x5198e)==base+0x249978&&
            !memcmp(r+0x51992,callAndTail,sizeof(callAndTail))&&
            !memcmp(r+0x864e0,quadHelper,sizeof(quadHelper))&&!memcmp(r+0x861db,quadDraw,sizeof(quadDraw));
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}

// The native clear separates the current world view from the first-person queue.
inline bool world_clear_matches(HMODULE renderer) {
    if(!renderer)return false;
    const auto* r=reinterpret_cast<const BYTE*>(renderer);
    const uintptr_t rb=reinterpret_cast<uintptr_t>(r);
    static constexpr BYTE worldClear[]={0x6a,0x00,0x6a,0x00,0x6a,0x00,
        0x68,0x00,0x00,0x80,0x3f,0x6a,0x00,0x6a,0x02,0xe8,0xfa,0x47,0xfd,0xff,
        0x8a,0x86,0xa0,0x05,0x00,0x00};
    static constexpr BYTE clearPrefix[]={0x55,0x8b,0xec,0x56,0x8b,0xf1,0x8b,0x0d};
    static constexpr BYTE clearDispatch[]={0xe8,0x0f,0x0f,0x02,0x00,0x8b,0x55,0x14,
        0x8b,0x46,0x0c,0x8b,0x08,0x52,0x8b,0x55,0x10,0x52,0x8b,0x55,0x0c,0x52,
        0x8b,0x55,0x08,0x52,0x8b,0x55,0x1c,0x52,0x8b,0x55,0x18,0x52,0x50,
        0xff,0x91,0xac,0x00,0x00,0x00,0x5e,0x5d,0xc2,0x18,0x00};
    __try {
        const auto* nt=bf2oe_renderer_layout::headers(r);
        return bf2oe_renderer::worldClear(bf2oe_renderer_layout::CheckRange{nt},0x30f42,sizeof worldClear,
                                         ClearHelper,12+sizeof clearDispatch)&&
               !memcmp(r+0x30f42,worldClear,sizeof(worldClear))&&
               !memcmp(r+ClearHelper,clearPrefix,sizeof(clearPrefix))&&
               *reinterpret_cast<const uint32_t*>(r+ClearHelper+8)==rb+0x23b984&&
               !memcmp(r+ClearHelper+12,clearDispatch,sizeof(clearDispatch));
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}

// All draw adapters require the same verified world mesh and soldier layouts.
inline bool matches(HMODULE renderer,HMODULE main) {
    if(!renderer||!main)return false;
    const auto* r=reinterpret_cast<const BYTE*>(renderer);
    const auto* g=reinterpret_cast<const BYTE*>(main);
    const uintptr_t rb=reinterpret_cast<uintptr_t>(r),gb=reinterpret_cast<uintptr_t>(g);
    static constexpr BYTE ownerGetter[]={0x8b,0x81,0x30,0x03,0x00,0x00,0xc3};
    static constexpr BYTE ownerTemplate[]={0x8b,0x86,0x30,0x03,0x00,0x00,0x85,0xc0,0x74,0x1a,
        0x8b,0x40,0x14,0x8b,0x10,0x8b,0xc8,0xff,0x52,0x10,0x3b,0x05};
    static constexpr BYTE viewGetter[]={0xd9,0x81,0x40,0x03,0x00,0x00,0xc3};
    static constexpr BYTE worldView[]={0x81,0xbe,0x40,0x03,0x00,0x00,0x00,0x00,0x80,0xbf};
    static constexpr BYTE parametersBase[]={0x8d,0x86,0x60,0x03,0x00,0x00,0x89,0x83,0x18,0x01,0x00,0x00};
    static constexpr BYTE parametersLit[]={0x8d,0x86,0x60,0x03,0x00,0x00,0x89,0x87,0x18,0x01,0x00,0x00};
    __try {
        const auto* gd=reinterpret_cast<const IMAGE_DOS_HEADER*>(g);
        if(gd->e_magic!=IMAGE_DOS_SIGNATURE||gd->e_lfanew<=0||gd->e_lfanew>0x1000)return false;
        const auto* gh=reinterpret_cast<const IMAGE_NT_HEADERS32*>(g+gd->e_lfanew);
        if(gh->Signature!=IMAGE_NT_SIGNATURE||gh->FileHeader.Machine!=IMAGE_FILE_MACHINE_I386||
           gh->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR32_MAGIC||gh->OptionalHeader.SizeOfImage<0x51c244)return false;
        return !memcmp(r+0x1a8f60,ownerGetter,sizeof(ownerGetter))&&
               !memcmp(r+0x1a6dd1,ownerTemplate,sizeof(ownerTemplate))&&
               *reinterpret_cast<const uint32_t*>(r+0x1a6de7)==rb+0x208b20&&
               !memcmp(r+0x1a8f80,viewGetter,sizeof(viewGetter))&&
               !memcmp(r+0x1a800c,worldView,sizeof(worldView))&&
               !memcmp(r+0x1a8882,parametersBase,sizeof(parametersBase))&&
               !memcmp(r+0x1a89e8,parametersLit,sizeof(parametersLit))&&
               *reinterpret_cast<const uint32_t*>(r+SkinnedVtable+0xa0)==rb+0x1a8f60&&
               *reinterpret_cast<const uint32_t*>(r+SkinnedVtable+0x14)==rb+0x1a8f80&&
               *reinterpret_cast<const uint32_t*>(r+SkinnedVtable+0x44)==rb+0x1a6dc0&&
               *reinterpret_cast<const uint32_t*>(g+SoldierTemplateVtable+0x10)==gb+0x1f47c0&&
               g[0x1f47c0]==0xa1&&*reinterpret_cast<const uint32_t*>(g+0x1f47c1)==gb+0x51c240&&
               g[0x1f47c5]==0xc3&&*reinterpret_cast<const uint32_t*>(r+0x208b20)!=0&&
               *reinterpret_cast<const uint32_t*>(r+0x208b20)==*reinterpret_cast<const uint32_t*>(g+0x51c240);
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}

inline bool worn_kit_matches(HMODULE main) {
    if(!main)return false;
    const auto* g=reinterpret_cast<const BYTE*>(main);
    const uintptr_t gb=reinterpret_cast<uintptr_t>(g);
    static constexpr BYTE wornGeometry[]={0x8b,0x86,0xf0,0x01,0x00,0x00,0x8b,0x78,0x38,0x85,0xff,0x74,0x1e};
    static constexpr BYTE parentSelection[]={0x39,0x73,0x28,0x8b,0xcb,0x0f,0x95,0xc0,0x50,0xe8,0x88,0xd4,0xff,0xff};
    __try {
        // Soldier pickup reads its current Kit and sends its +38 geometry the
        // same world skeleton. Kit selects the dropped path when parent is null.
        return !memcmp(g+0x1a9bac,wornGeometry,sizeof(wornGeometry))&&
               !memcmp(g+0x196fba,parentSelection,sizeof(parentSelection))&&
               g[0x1ab0a9]==0xc7&&g[0x1ab0aa]==0x06&&
               *reinterpret_cast<const uint32_t*>(g+0x1ab0ab)==gb+SoldierInstanceVtable&&
               g[0x1974d9]==0xc7&&g[0x1974da]==0x06&&
               *reinterpret_cast<const uint32_t*>(g+0x1974db)==gb+KitInstanceVtable&&
               g[0x196462]==0xc7&&g[0x196463]==0x06&&
               *reinterpret_cast<const uint32_t*>(g+0x196464)==gb+KitTemplateVtable&&
               *reinterpret_cast<const uint32_t*>(g+KitTemplateVtable+0x10)==gb+KitTemplateTypeGetter&&
               *reinterpret_cast<const uint32_t*>(g+KitTemplateVtable+0x50)==gb+0x1976d0&&
               g[KitTemplateTypeGetter]==0xa1&&*reinterpret_cast<const uint32_t*>(g+KitTemplateTypeGetter+1)==gb+0x51c244&&
               g[KitTemplateTypeGetter+5]==0xc3&&*reinterpret_cast<const uint32_t*>(g+0x51c244)!=0;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}

// Mobile PlayerControlObject hulls use BundledMesh. The stock root PCO
// initializer populates a runtime EntryPoint vector for the native spawns.
// Keep this qualification independent from the SkinnedMesh heat routes.
inline bool vehicle_matches(HMODULE renderer,HMODULE main) {
    if(!renderer||!main)return false;
    const auto* r=reinterpret_cast<const BYTE*>(renderer);
    const auto* g=reinterpret_cast<const BYTE*>(main);
    const uintptr_t rb=reinterpret_cast<uintptr_t>(r),gb=reinterpret_cast<uintptr_t>(g);
    static constexpr BYTE bundledOwner[]={0x55,0x8b,0xec,0x8b,0x45,0x08,0x89,0x81,0xac,0x02,0,0,0x5d,0xc2,4,0};
    static constexpr BYTE bundledFov[]={0xd9,0x81,0x68,0x02,0,0,0xc3};
    static constexpr BYTE parametersBase[]={0x8d,0x43,0x34,0x89,0x3e,0x89,0x86,0x18,0x01,0,0};
    static constexpr BYTE parametersLit[]={0x8d,0x43,0x34,0x89,0x86,0x18,0x01,0,0};
    static constexpr BYTE pcoEntries[]={0x8d,0xbe,0x08,0x02,0,0,0x8b,0xd7,0x8b,0xce,0xe8,0x74,0xd3,0xee,0xff,0x8b,0x47,0x04};
    static constexpr BYTE mobileGetter[]={0x8a,0x41,0x7c,0xd0,0xe8,0x24,0x01,0xc3};
    __try {
        return !memcmp(r+0x1045d0,bundledOwner,sizeof(bundledOwner))&&
               !memcmp(r+0x179190,bundledFov,sizeof(bundledFov))&&
               !memcmp(r+0x1062db,parametersBase,sizeof(parametersBase))&&
               !memcmp(r+0x106936,parametersLit,sizeof(parametersLit))&&
               *reinterpret_cast<const uint32_t*>(r+BundledVtable+0x9c)==rb+0x1045d0&&
               *reinterpret_cast<const uint32_t*>(r+BundledVtable+0x14)==rb+0x179190&&
               g[0x1f97e2]==0xc7&&g[0x1f97e3]==0x06&&
               *reinterpret_cast<const uint32_t*>(g+0x1f97e4)==gb+PcoInstanceVtable&&
               g[0x1f9d72]==0xc7&&g[0x1f9d73]==0x06&&
               *reinterpret_cast<const uint32_t*>(g+0x1f9d74)==gb+PcoTemplateVtable&&
               *reinterpret_cast<const uint32_t*>(g+PcoInstanceVtable+0x1c)==gb+0x1fa560&&
               !memcmp(g+0x1fa5ad,pcoEntries,sizeof(pcoEntries))&&
               *reinterpret_cast<const uint32_t*>(g+PcoTemplateVtable+0x10)==gb+0x1f5320&&
               g[0x1f5320]==0xa1&&*reinterpret_cast<const uint32_t*>(g+0x1f5321)==gb+0x51c404&&g[0x1f5325]==0xc3&&
               g[0x1f9d7f]==0xc7&&g[0x1f9d80]==0x46&&g[0x1f9d81]==0x60&&
               *reinterpret_cast<const uint32_t*>(g+0x1f9d82)==gb+PhysicsTemplateVtable&&
               *reinterpret_cast<const uint32_t*>(g+PhysicsTemplateVtable+0x34)==gb+0x136f65&&
               !memcmp(g+0x136f65,mobileGetter,sizeof(mobileGetter));
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}

inline bool vehicle_occupant_matches(HMODULE main) {
    if(!main)return false;
    const auto* g=reinterpret_cast<const BYTE*>(main);
    const uintptr_t gb=reinterpret_cast<uintptr_t>(g);
    static constexpr BYTE occupantGetter[]={0x8b,0x41,0x1c,0x85,0xc0,0x74,4,0x8b,0x40,4,0xc3,0x33,0xc0,0xc3};
    __try {
        return *reinterpret_cast<const uint32_t*>(g+PcoControlVtable+0x10)==gb+PcoOccupantGetter&&
            !memcmp(g+PcoOccupantGetter,occupantGetter,sizeof(occupantGetter));
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}
}
