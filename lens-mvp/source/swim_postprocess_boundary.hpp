#pragma once

#include <windows.h>
#include <cstdint>
#include <cstring>

namespace bf2oe_swim_boundary {
constexpr unsigned Site=0x310e3;
constexpr unsigned NearViewFlag=0x5a0;
constexpr unsigned DeviceSlot=0x0c;
static void __cdecl submit(void* renderer);

static __declspec(naked) void before_hud() {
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
        cmp byte ptr [esi+6a8h],0
        ret
    }
}

inline bool matches(const BYTE* renderer) {
    if(!renderer)return false;
    static constexpr BYTE boundary[]={0xe8,0x1d,0x69,0x01,0x00,
        0x80,0xbe,0xa8,0x06,0x00,0x00,0x00,0x74,0x3f};
    static constexpr BYTE nearFlag[]={0x80,0xbe,0xa0,0x05,0x00,0x00,0x00,0x74,0x1a};
    static constexpr BYTE deviceUse[]={0x8b,0x46,0x0c,0x8b,0x08,0x8d,0x54,0x24,0x20,0x52,0x50,
        0xff,0x91,0xa0,0x00,0x00,0x00};
    __try {
        auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(renderer);
        if(dos->e_magic!=IMAGE_DOS_SIGNATURE||dos->e_lfanew<=0||dos->e_lfanew>4096)return false;
        auto* image=reinterpret_cast<const IMAGE_NT_HEADERS32*>(renderer+dos->e_lfanew);
        return image->Signature==IMAGE_NT_SIGNATURE&&image->FileHeader.Machine==IMAGE_FILE_MACHINE_I386&&
            image->OptionalHeader.Magic==IMAGE_NT_OPTIONAL_HDR32_MAGIC&&
            image->OptionalHeader.SizeOfImage>=Site+9&&
            !memcmp(renderer+Site-5,boundary,sizeof(boundary))&&
            !memcmp(renderer+0x30f33,nearFlag,sizeof(nearFlag))&&
            !memcmp(renderer+0x3102a,deviceUse,sizeof(deviceUse));
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}

inline bool install(HMODULE rendererModule) {
    auto* renderer=reinterpret_cast<BYTE*>(rendererModule);
    if(!matches(renderer))return false;
    HMODULE pinned=nullptr;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
        reinterpret_cast<LPCWSTR>(&before_hud),&pinned))return false;
    auto* site=renderer+Site;
    BYTE old[7];memcpy(old,site,sizeof(old));
    BYTE patch[7]={0xe8,0,0,0,0,0x90,0x90};
    const auto offset=std::uint32_t(reinterpret_cast<std::uintptr_t>(&before_hud)-
                                   reinterpret_cast<std::uintptr_t>(site+5));
    memcpy(patch+1,&offset,sizeof(offset));
    DWORD protection=0,ignored=0;
    if(!VirtualProtect(site,sizeof(patch),PAGE_EXECUTE_READWRITE,&protection))return false;
    if(!matches(renderer)) {
        VirtualProtect(site,sizeof(patch),protection,&ignored);
        return false;
    }
    memcpy(site,patch,sizeof(patch));
    const bool flushed=FlushInstructionCache(GetCurrentProcess(),site,sizeof(patch))!=FALSE;
    const bool protectedAgain=VirtualProtect(site,sizeof(patch),protection,&ignored)!=FALSE;
    if(flushed&&protectedAgain)return true;
    if(VirtualProtect(site,sizeof(patch),PAGE_EXECUTE_READWRITE,&ignored)){
        memcpy(site,old,sizeof(old));
        FlushInstructionCache(GetCurrentProcess(),site,sizeof(patch));
        VirtualProtect(site,sizeof(patch),protection,&ignored);
    }
    return false;
}
}
