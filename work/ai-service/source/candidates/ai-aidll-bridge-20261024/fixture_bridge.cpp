#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>
#include "bridge_abi.hpp"

using U=std::uint32_t;
static void require(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
static U word(const void* p){U v;std::memcpy(&v,p,4);return v;}
static int __cdecl route_sentinel(){return 0x24681357;}
int wmain(int argc,wchar_t** argv){try{
 using namespace bf2_bridge;require(argc==2,"pass candidate AIDLL.dll");
 auto reserve=VirtualAlloc(reinterpret_cast<void*>(0x10000000),BridgeImageSize,MEM_RESERVE,PAGE_NOACCESS);
 HMODULE image=LoadLibraryExW(argv[1],nullptr,DONT_RESOLVE_DLL_REFERENCES);require(image!=nullptr,"cold LoadLibraryEx");
 const U base=reinterpret_cast<U>(image);require(base!=0x10000000,"fixture requires actual image relocation");
 auto* control=reinterpret_cast<Control*>(base+DataRva);require(std::memcmp(control->magic,"BF2BRG01",8)==0&&control->version==ABI_VERSION&&control->size==sizeof(Control)&&control->dispatch_count==17,"control layout");
 require(!control->enhancement_enabled&&!control->active_local&&!control->active_cluster,"default inactive state");
 U checked=0;
 for(const auto& h:HookRanges){
  const unsigned index=checked++;auto* site=reinterpret_cast<const unsigned char*>(base+h.rva);require(std::memcmp(site,PatchedBytes[index],h.size)==0,"permanent window bytes");
  require(base+h.rva+5+word(site+1)==base+h.thunk_rva,"site rel32 target");
  auto* thunk=reinterpret_cast<const unsigned char*>(base+h.thunk_rva);require(thunk[0]==0xff&&thunk[1]==0x25&&word(thunk+2)==base+h.dispatch_rva,"relocated FF25 dispatch operand");
  require(control->dispatch[index]==base+h.trampoline_rva&&control->inactive[index]==base+h.trampoline_rva,"relocated inactive pointer");
  require(std::memcmp(reinterpret_cast<void*>(base+h.trampoline_rva),OriginalBytes[index],h.size)==0,"inactive displaced instructions");
  DWORD old=0;require(VirtualProtect(reinterpret_cast<void*>(base+DataRva),sizeof(Control),PAGE_READWRITE,&old)!=FALSE,"control RW");
  control->dispatch[index]=reinterpret_cast<U>(&route_sentinel);
  const auto route=reinterpret_cast<int(__cdecl*)()>(base+h.thunk_rva);require(route()==0x24681357,"active indirect dispatch execution");control->dispatch[index]=control->inactive[index];
 }
 const auto call=reinterpret_cast<U(__stdcall*)(Request*)>(base+BridgeControlRva);
 Request r{};std::memcpy(r.magic,"BF2BRC01",8);r.version=ABI_VERSION;r.size=sizeof(r);r.operation=QUERY_CAPS;require(call(&r)==SUCCEEDED&&r.mapping_size==MAPPING_SIZE&&r.mapping_offset==MAPPING_OFFSET,"CAPS");
 FILETIME created,exited,kernel,user;require(GetProcessTimes(GetCurrentProcess(),&created,&exited,&kernel,&user)!=FALSE,"FILETIME");
 r.operation=CREATE_MAPPING;r.lane=1;r.variant=26;r.pid=GetCurrentProcessId();r.creation_ticks=(std::uint64_t(created.dwHighDateTime)<<32)|created.dwLowDateTime;
 LARGE_INTEGER now;QueryPerformanceCounter(&now);r.session_nonce=static_cast<std::uint64_t>(now.QuadPart);
 std::string name="Local\\BF2BridgeFixture_"+std::to_string(r.pid)+"_"+std::to_string(r.session_nonce);require(name.size()<sizeof(r.mapping_name),"fixture mapping name");std::memcpy(r.mapping_name,name.c_str(),name.size()+1);
 HMODULE k32=GetModuleHandleW(L"kernel32.dll");
 r.create_file_mapping=reinterpret_cast<U>(GetProcAddress(k32,"CreateFileMappingA"));r.map_view_of_file=reinterpret_cast<U>(GetProcAddress(k32,"MapViewOfFile"));
 r.unmap_view_of_file=reinterpret_cast<U>(GetProcAddress(k32,"UnmapViewOfFile"));r.close_handle=reinterpret_cast<U>(GetProcAddress(k32,"CloseHandle"));r.get_last_error=reinterpret_cast<U>(GetProcAddress(k32,"GetLastError"));
 require(call(&r)==INVALID_REQUEST&&!r.mapping_handle&&!r.mapping_view,"parent-off OPEN rejected");r.ai_enhancement_enabled=1;
 require(call(&r)==SUCCEEDED&&r.mapping_view&&r.target_base==r.mapping_view+MAPPING_OFFSET,"mapping OPEN");
 auto* first=reinterpret_cast<SharedDescriptor*>(r.mapping_view);require(!std::memcmp(first->magic,"BF2SHM01",8)&&first->ready==1&&first->pid==r.pid&&first->creation_ticks==r.creation_ticks&&first->session_nonce==r.session_nonce&&first->reserved==0,"shared descriptor");
 auto* second=static_cast<unsigned char*>(MapViewOfFile(reinterpret_cast<HANDLE>(r.mapping_handle),FILE_MAP_ALL_ACCESS|FILE_MAP_EXECUTE,0,0,MAPPING_SIZE));require(second!=nullptr,"second process-style mapping view");
 auto* formal=reinterpret_cast<unsigned char*>(r.target_base);formal[0x123456]=0xA6;require(second[MAPPING_OFFSET+0x123456]==0xA6,"shared payload visibility");
 Request duplicate=r;duplicate.mapping_handle=duplicate.mapping_view=duplicate.target_base=0;require(call(&duplicate)==NAME_ALREADY_EXISTS,"duplicate mapping does not reopen stale identity");
 r.operation=CLOSE_MAPPING;const auto nonce=r.session_nonce;r.session_nonce^=1;require(call(&r)==DESCRIPTOR_MISMATCH&&first->ready==1,"mismatched CLOSE refuses mutation");r.session_nonce=nonce;
 require(call(&r)==SUCCEEDED&&!r.mapping_view&&!r.mapping_handle&&!r.target_base,"mapping CLOSE");require(reinterpret_cast<SharedDescriptor*>(second)->ready==0,"ready cleared before mapping teardown");
 require(UnmapViewOfFile(second)!=FALSE,"second mapping close");require(FreeLibrary(image)!=FALSE,"cold image free");if(reserve)VirtualFree(reserve,0,MEM_RELEASE);
 std::cout<<"{\"passed\":true,\"cold_load_only\":true,\"actual_relocation\":true,\"dispatches_checked\":"<<checked<<",\"parent_off_rejected\":true,\"shared_visibility\":true,\"duplicate_rejected\":true,\"wrong_nonce_rejected\":true,\"mapping_closed\":true,\"base\":"<<base<<"}\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<" win32="<<GetLastError()<<"\n";return 1;}}
