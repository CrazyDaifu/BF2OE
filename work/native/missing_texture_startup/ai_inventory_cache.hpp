#pragma once

// Included after ai_config.hpp. Called only after the existing exact V022 file,
// module path and exported entrypoint verification, before native initDll.
namespace bf2oe_ai_inventory {
using Getter=DWORD (__thiscall*)(void*);
using Refresh=void (__thiscall*)(void*);
static HMODULE installedModule=nullptr;
static Getter originalGetter=nullptr;

// The 13DA98 source already does this in its +08/+18/+1C readers. Its +24
// reader omitted the lazy refresh and could return a still-valid token for a
// borrowed component which Traveler had just retired. +3C runs the original
// unregister/rebuild operation and clears dirty only after it completes.
// fastcall(self, unused EDX) has the same stack/ECX ABI as this zero-arg
// thiscall slot. Only this concrete source's +24 slot is replaced.
static DWORD __fastcall currentInformation(void* self,void*) {
    BYTE* source=static_cast<BYTE*>(self);
    if(source[0x1c]) {
        DWORD* table=*reinterpret_cast<DWORD**>(source);
        reinterpret_cast<Refresh>(table[0x3c/4])(self);
    }
    return originalGetter(self);
}

static bf2oe_ai_config::Result apply(HMODULE module,const bf2oe_ai_config::Operations& p,bool reused) {
    using namespace bf2oe_ai_config;
    Result result={false,ERROR_INVALID_DATA,0};
    BYTE* base=reinterpret_cast<BYTE*>(module);
    if(!module||!p.query||!p.protect||!p.flush||!p.process||!p.error) {
        result.error=ERROR_PROC_NOT_FOUND;return result;
    }
    const BYTE getterPrefix[7]={0x55,0x8b,0xec,0x51,0x8b,0x41,4};
    const BYTE refreshBody[16]={0x56,0x6a,0,0x8b,0xf1,0xe8,0x36,0xf6,4,0,0xc6,0x46,0x1c,0,0x5e,0xc3};
    const BYTE markBody[5]={0xc6,0x41,0x1c,1,0xc3};
    if(!window(p,base,0x116e30,getterPrefix,sizeof(getterPrefix))||
       !window(p,base,0xc7880,refreshBody,sizeof(refreshBody))||
       !window(p,base,0xc7870,markBody,sizeof(markBody))||
       !readable(p,base,0x13da98,0x40))return result;
    DWORD* table=reinterpret_cast<DWORD*>(base+0x13da98);
    if(table[0x08/4]!=DWORD(base+0xc78c0)||table[0x18/4]!=DWORD(base+0xc7890)||
       table[0x1c/4]!=DWORD(base+0xc7850)||table[0x2c/4]!=DWORD(base+0xc7870)||
       table[0x3c/4]!=DWORD(base+0xc7880))return result;
    const Getter expected=reinterpret_cast<Getter>(base+0x116e30);
    const DWORD replacement=DWORD(&currentInformation);
    DWORD* slot=table+0x24/4;
    if(reused) {
        if(installedModule!=module||originalGetter!=expected||*slot!=replacement) {
            result.error=ERROR_ALREADY_EXISTS;return result;
        }
        result.okay=true;result.error=0;return result;
    }
    if(*slot!=DWORD(expected))return result;
    DWORD previous=0;
    if(!p.protect(slot,sizeof(*slot),PAGE_READWRITE,&previous)) {
        result.error=last(p);return result;
    }
    HMODULE beforeModule=installedModule;Getter beforeGetter=originalGetter;
    originalGetter=expected;installedModule=module;
    *slot=replacement;
    DWORD ignored=0;
    if(!p.protect(slot,sizeof(*slot),previous,&ignored)) {
        result.error=last(p);
        // The first protection change succeeded; the page remains writable.
        // Revert the publication before retrying its original protection.
        *slot=DWORD(expected);installedModule=beforeModule;originalGetter=beforeGetter;
        if(!p.protect(slot,sizeof(*slot),previous,&ignored))result.cleanupError=last(p);
        return result;
    }
    // Only an aligned data pointer changed. No instruction bytes or cache
    // flush, component AddRef/Release, new timer or retirement API is added.
    result.okay=true;result.error=0;return result;
}
}
