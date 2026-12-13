#pragma once
#include <windows.h>
#include <stddef.h>
#include <string.h>
namespace hud_loader_checks {
// Trusted file-mapped PE32 headers only. No offset is derived from target memory.
inline bool HeaderImageBaseOffset(const BYTE* image,size_t imageSize,DWORD headers,DWORD& offset){
 if(!image||headers>imageSize||headers<sizeof(IMAGE_DOS_HEADER))return false;
 IMAGE_DOS_HEADER dos;memcpy(&dos,image,sizeof dos);
 if(dos.e_magic!=IMAGE_DOS_SIGNATURE||dos.e_lfanew<0)return false;
 const size_t at=static_cast<size_t>(dos.e_lfanew);
 if(at>headers||sizeof(IMAGE_NT_HEADERS32)>headers-at)return false;
 IMAGE_NT_HEADERS32 nt;memcpy(&nt,image+at,sizeof nt);
 if(nt.Signature!=IMAGE_NT_SIGNATURE||nt.FileHeader.Machine!=IMAGE_FILE_MACHINE_I386||
    nt.FileHeader.SizeOfOptionalHeader!=sizeof(IMAGE_OPTIONAL_HEADER32)||
    nt.OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR32_MAGIC||
    nt.OptionalHeader.SizeOfHeaders!=headers||nt.OptionalHeader.SizeOfImage!=imageSize||
    nt.FileHeader.NumberOfSections>96||nt.OptionalHeader.NumberOfRvaAndSizes<=IMAGE_DIRECTORY_ENTRY_BASERELOC)return false;
 const size_t table=at+sizeof nt;
 if(nt.FileHeader.NumberOfSections>(headers-table)/sizeof(IMAGE_SECTION_HEADER))return false;
 const size_t field=at+offsetof(IMAGE_NT_HEADERS32,OptionalHeader)+offsetof(IMAGE_OPTIONAL_HEADER32,ImageBase);
 if(field>headers||sizeof(DWORD)>headers-field)return false;
 offset=static_cast<DWORD>(field);return true;
}
}
