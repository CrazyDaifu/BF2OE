#pragma once
#include "../../work/native/action_core/RendererContract.hpp"
#include <windows.h>
#include <cstdint>
#include <cstring>

// Callers read the loaded image inside their existing SEH boundary. Resource
// changes, extra sections and linker metadata do not change a verified ABI.
namespace bf2oe_renderer_layout {
inline const IMAGE_NT_HEADERS32* headers(const BYTE* base) {
    const auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if(!base||dos->e_magic!=IMAGE_DOS_SIGNATURE||dos->e_lfanew<=0||dos->e_lfanew>bf2oe_renderer::MaxPeOffset)return nullptr;
    const auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS32*>(base+dos->e_lfanew);
    if(nt->Signature!=IMAGE_NT_SIGNATURE||nt->FileHeader.Machine!=IMAGE_FILE_MACHINE_I386||
       nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR32_MAGIC||
       nt->FileHeader.SizeOfOptionalHeader<sizeof(IMAGE_OPTIONAL_HEADER32)||
       !nt->FileHeader.NumberOfSections||nt->FileHeader.NumberOfSections>96)return nullptr;
    if(!bf2oe_renderer::headerFits(dos->e_lfanew,nt->FileHeader.NumberOfSections,
        nt->FileHeader.SizeOfOptionalHeader,nt->OptionalHeader.SizeOfHeaders,nt->OptionalHeader.SizeOfImage,nt->FileHeader.Characteristics))return nullptr;
    return nt;
}

inline bool covers(const IMAGE_NT_HEADERS32* nt,DWORD start,DWORD length,DWORD required) {
    if(!nt)return false;
    auto at=[&](unsigned i){
        const auto& s=IMAGE_FIRST_SECTION(nt)[i];
        return bf2oe_renderer::Section{s.VirtualAddress,bf2oe_renderer::mappedSize(s.Misc.VirtualSize,s.SizeOfRawData),s.Characteristics};
    };
    return bf2oe_renderer::covers(nt->OptionalHeader.SizeOfImage,nt->FileHeader.NumberOfSections,at,start,length,required);
}
struct CheckRange {
    const IMAGE_NT_HEADERS32* nt;
    bool operator()(DWORD rva,DWORD bytes,DWORD flags)const {return covers(nt,rva,bytes,flags);}
};
constexpr DWORD Code=bf2oe_renderer::Code;
constexpr DWORD Data=bf2oe_renderer::Data;
}
