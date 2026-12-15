#pragma once
#include <windows.h>
#include <cstdint>
#include <cstring>

// Callers read the loaded image inside their existing SEH boundary. Resource
// changes, extra sections and linker metadata do not change a verified ABI.
namespace bf2oe_renderer_layout {
inline const IMAGE_NT_HEADERS32* headers(const BYTE* base) {
    const auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if(!base||dos->e_magic!=IMAGE_DOS_SIGNATURE||dos->e_lfanew<=0||dos->e_lfanew>4096)return nullptr;
    const auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS32*>(base+dos->e_lfanew);
    if(nt->Signature!=IMAGE_NT_SIGNATURE||nt->FileHeader.Machine!=IMAGE_FILE_MACHINE_I386||
       nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR32_MAGIC||
       nt->FileHeader.SizeOfOptionalHeader!=sizeof(IMAGE_OPTIONAL_HEADER32)||
       !nt->FileHeader.NumberOfSections||nt->FileHeader.NumberOfSections>96)return nullptr;
    const size_t end=dos->e_lfanew+sizeof(*nt)+sizeof(IMAGE_SECTION_HEADER)*nt->FileHeader.NumberOfSections;
    if(end>nt->OptionalHeader.SizeOfHeaders||nt->OptionalHeader.SizeOfHeaders>nt->OptionalHeader.SizeOfImage)return nullptr;
    return nt;
}

inline bool covers(const IMAGE_NT_HEADERS32* nt,DWORD start,DWORD length,DWORD required) {
    if(!nt||start>=nt->OptionalHeader.SizeOfImage||length>nt->OptionalHeader.SizeOfImage-start)return false;
    const auto* section=IMAGE_FIRST_SECTION(nt);
    for(unsigned i=0;i<nt->FileHeader.NumberOfSections;++i,++section){
        if(start<section->VirtualAddress)continue;
        const DWORD offset=start-section->VirtualAddress;
        if(offset>=section->Misc.VirtualSize)continue;
        return length<=section->Misc.VirtualSize-offset&&(section->Characteristics&required)==required;
    }
    return false;
}
constexpr DWORD Code=IMAGE_SCN_MEM_EXECUTE|IMAGE_SCN_MEM_READ;
constexpr DWORD Data=IMAGE_SCN_MEM_READ|IMAGE_SCN_MEM_WRITE;
}
