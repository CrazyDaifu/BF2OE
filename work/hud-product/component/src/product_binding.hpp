#pragma once
#include "product_binding_core.hpp"
#include <tlhelp32.h>
#if defined(HUD_PRODUCT_BINDING_HEADER)
#include HUD_PRODUCT_BINDING_HEADER
#endif
namespace hud_product {
struct WindowsRead {
 HANDLE process;DWORD base,size,lastError;
 bool operator()(uint32_t address,void* out,uint32_t bytes){
  lastError=0;
  if(base>MAXDWORD-size||bytes>MAXDWORD-address||address<base||!Range(address-base,bytes,size))return false;
  DWORD cursor=address,end=address+bytes;
  while(cursor<end){MEMORY_BASIC_INFORMATION m={};
      if(VirtualQueryEx(process,reinterpret_cast<void*>(cursor),&m,sizeof m)!=sizeof m){lastError=GetLastError();return false;}
   if(m.State!=MEM_COMMIT||m.Type!=MEM_IMAGE||reinterpret_cast<DWORD>(m.AllocationBase)!=base||(m.Protect&PAGE_GUARD))return false;
   const DWORD p=m.Protect&255;
   if(p!=PAGE_READONLY&&p!=PAGE_READWRITE&&p!=PAGE_WRITECOPY&&p!=PAGE_EXECUTE_READ&&p!=PAGE_EXECUTE_READWRITE&&p!=PAGE_EXECUTE_WRITECOPY)return false;
   DWORD at=reinterpret_cast<DWORD>(m.BaseAddress);if(at>cursor||m.RegionSize>MAXDWORD-at||at+m.RegionSize<=cursor)return false;
   cursor=at+m.RegionSize<end?at+DWORD(m.RegionSize):end;
  }
    SIZE_T got=0;if(!ReadProcessMemory(process,reinterpret_cast<void*>(address),out,bytes,&got)){lastError=GetLastError();return false;}return got==bytes;
 }
};
inline DWORD ModuleBytes(HANDLE process,DWORD base){
 DWORD pid=GetProcessId(process);if(!pid||!base)return 0;
 HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE|TH32CS_SNAPMODULE32,pid);if(snapshot==INVALID_HANDLE_VALUE)return 0;
 MODULEENTRY32W entry={};entry.dwSize=sizeof entry;DWORD result=0;bool found=false;
 if(Module32FirstW(snapshot,&entry))do{if(reinterpret_cast<DWORD>(entry.modBaseAddr)==base){if(found){result=0;break;}found=true;result=entry.modBaseSize;}entry.dwSize=sizeof entry;}while(Module32NextW(snapshot,&entry));
 const DWORD error=GetLastError();CloseHandle(snapshot);return error==ERROR_NO_MORE_FILES&&found?result:0;
}
inline bool Validate(HANDLE process,DWORD base,DWORD moduleBytes,InspectFailure* failure=nullptr){
#if defined(HUD_PRODUCT_BINDING_HEADER)
 WindowsRead r={process,base,moduleBytes,0};bool valid=Inspect(r,PackagedBinding,base,moduleBytes,true,failure);if(failure)failure->win32Error=r.lastError;return valid;
#else
 (void)process;(void)base;(void)moduleBytes;return false; // Diagnostic builds have no product authority.
#endif
}
inline bool Validate(HANDLE process,DWORD base,InspectFailure* failure=nullptr){
 return Validate(process,base,ModuleBytes(process,base),failure);
}inline bool Creation(HANDLE process,ULONGLONG expected){FILETIME a,b,c,d;return expected&&WaitForSingleObject(process,0)==WAIT_TIMEOUT&&GetProcessTimes(process,&a,&b,&c,&d)&&((ULONGLONG(a.dwHighDateTime)<<32)|a.dwLowDateTime)==expected;}
}
