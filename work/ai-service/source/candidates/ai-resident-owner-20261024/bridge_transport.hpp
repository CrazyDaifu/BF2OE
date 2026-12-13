#pragma once
#include "../ai-aidll-bridge-20261024/bridge_abi.hpp"
#include <cstring>
#include <sstream>

// A session has independent target/owner views. Only registered payload
// addresses use memcpy; live game object addresses retain RPM/WPM semantics.
struct SharedSession {
 HANDLE mapping=nullptr; unsigned char* view=nullptr;
 uintptr_t base=0,module=0; bf2_bridge::Request request{};
 ~SharedSession(){reset();}
 void reset(){if(view)UnmapViewOfFile(view);if(mapping)CloseHandle(mapping);view=nullptr;mapping=nullptr;base=module=0;request={};}
 bool contains(uintptr_t address,size_t n)const{return view&&address>=base&&address-base<=bf2_bridge::formalSize(PUBLISHER_VARIANT)&&n<=bf2_bridge::formalSize(PUBLISHER_VARIANT)-(address-base);}
 unsigned char* pointer(uintptr_t address)const{return view+bf2_bridge::MAPPING_OFFSET+(address-base);}
};
static SharedSession sharedSession;
static DWORD targetPid=0;static uint64_t targetTicks=0;
struct SharedIo {uint64_t read_calls=0,read_bytes=0,write_calls=0,write_bytes=0;};
static SharedIo sharedIo;
static SharedIo sharedDelta(const SharedIo&begin){return {sharedIo.read_calls-begin.read_calls,sharedIo.read_bytes-begin.read_bytes,sharedIo.write_calls-begin.write_calls,sharedIo.write_bytes-begin.write_bytes};}
static std::string sharedJson(const SharedIo&value){return "{\"read_calls\":"+std::to_string(value.read_calls)+",\"read_bytes\":"+std::to_string(value.read_bytes)+",\"write_calls\":"+std::to_string(value.write_calls)+",\"write_bytes\":"+std::to_string(value.write_bytes)+"}";}
static void rawRead(HANDLE h,uintptr_t addr,void*p,size_t n){++nativeIo.read_calls;nativeIo.read_requested_bytes+=n;SIZE_T got=0;if(!ReadProcessMemory(h,reinterpret_cast<void*>(addr),p,n,&got)||got!=n)fail("ReadProcessMemory");}
static void rawWrite(HANDLE h,uintptr_t addr,const void*p,size_t n){++nativeIo.write_calls;nativeIo.write_requested_bytes+=n;SIZE_T got=0;if(!WriteProcessMemory(h,reinterpret_cast<void*>(addr),p,n,&got)||got!=n)fail("WriteProcessMemory");}
static void read(HANDLE h,uintptr_t addr,void*p,size_t n){
 if(sharedSession.contains(addr,n)){++sharedIo.read_calls;sharedIo.read_bytes+=n;auto*from=sharedSession.pointer(addr);if(n==4&&!(addr&3)){const auto v=InterlockedCompareExchange(reinterpret_cast<volatile LONG*>(from),0,0);memcpy(p,&v,4);}else{MemoryBarrier();memcpy(p,from,n);MemoryBarrier();}return;}rawRead(h,addr,p,n);
}
static Bytes read(HANDLE h,uintptr_t addr,size_t n){Bytes b(n);read(h,addr,b.data(),n);return b;}
static void write(HANDLE h,uintptr_t addr,const void*p,size_t n){
 if(sharedSession.contains(addr,n)){++sharedIo.write_calls;sharedIo.write_bytes+=n;auto*to=sharedSession.pointer(addr);if(n==4&&!(addr&3)){LONG v;memcpy(&v,p,4);InterlockedExchange(reinterpret_cast<volatile LONG*>(to),v);}else{memcpy(to,p,n);MemoryBarrier();}return;}rawWrite(h,addr,p,n);
}
static uint32_t apiAddress(DWORD pid,const char* name){
 auto local=GetProcAddress(GetModuleHandleA("kernel32.dll"),name);if(!local)fail(std::string("GetProcAddress ")+name);
 HMODULE origin=nullptr;if(!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCSTR>(local),&origin))fail("API origin module");
 char path[32768]{};const DWORD length=GetModuleFileNameA(origin,path,static_cast<DWORD>(sizeof(path)));if(!length||length>=sizeof(path))fail("API origin path");
 const std::string full(path);const auto position=full.find_last_of("\\/");const std::string file=position==std::string::npos?full:full.substr(position+1);const uintptr_t offset=reinterpret_cast<uintptr_t>(local)-reinterpret_cast<uintptr_t>(origin);
 Handle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPMODULE|TH32CS_SNAPMODULE32,pid));if(snapshot.h==INVALID_HANDLE_VALUE)fail("API module snapshot");MODULEENTRY32 entry{};entry.dwSize=sizeof(entry);
 if(!Module32First(snapshot.h,&entry))fail("Module32First");do{if(_stricmp(entry.szModule,file.c_str())==0){if(offset>=entry.modBaseSize)throw std::runtime_error("API RVA outside target module");return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(entry.modBaseAddr)+offset);}}while(Module32Next(snapshot.h,&entry));
 throw std::runtime_error("API target module not loaded: "+file);
}
static void coldCall(HANDLE h,uintptr_t module,bf2_bridge::Request&r){
 void* remote=VirtualAllocEx(h,nullptr,sizeof(r),MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);if(!remote)fail("bridge request VirtualAllocEx");
 bool launched=false,completed=false;
 try{
  rawWrite(h,reinterpret_cast<uintptr_t>(remote),&r,sizeof(r));
  Handle thread(CreateRemoteThread(h,nullptr,0,reinterpret_cast<LPTHREAD_START_ROUTINE>(module+bf2_bridge::BridgeControlRva),remote,0,nullptr));if(!thread.h)fail("CreateRemoteThread bridge control");launched=true;
  const DWORD waited=WaitForSingleObject(thread.h,10000);if(waited!=WAIT_OBJECT_0)throw std::runtime_error("bridge cold callback incomplete; remote request retained at "+std::to_string(reinterpret_cast<uintptr_t>(remote)));
  completed=true;DWORD exit=0;if(!GetExitCodeThread(thread.h,&exit))fail("bridge callback exit");rawRead(h,reinterpret_cast<uintptr_t>(remote),&r,sizeof(r));
  if(exit!=r.status)throw std::runtime_error("bridge callback status/exit mismatch");
  if(!VirtualFreeEx(h,remote,0,MEM_RELEASE))fail("bridge request VirtualFreeEx");remote=nullptr;
 }catch(...){if(remote&&(!launched||completed))VirtualFreeEx(h,remote,0,MEM_RELEASE);throw;}
}
static bool descriptorMatches(const bf2_bridge::SharedDescriptor&d,const bf2_bridge::Request&r,uintptr_t base){
 return !memcmp(d.magic,"BF2SHM01",8)&&d.version==bf2_bridge::ABI_VERSION&&d.ready<=1&&d.pid==targetPid&&d.creation_ticks==targetTicks&&d.lane==(PUBLISHER_VARIANT==26?1u:2u)&&d.variant==PUBLISHER_VARIANT&&d.formal_size==bf2_bridge::formalSize(PUBLISHER_VARIANT)&&d.mapping_offset==bf2_bridge::MAPPING_OFFSET&&d.mapping_size==bf2_bridge::MAPPING_SIZE&&d.target_base==base&&d.session_nonce&&d.session_nonce==r.session_nonce&&r.pid==d.pid&&r.creation_ticks==d.creation_ticks&&r.variant==d.variant&&r.lane==d.lane&&r.target_base==base&&r.mapping_view==base-bf2_bridge::MAPPING_OFFSET&&r.mapping_size==d.mapping_size&&r.mapping_offset==d.mapping_offset;
}
static void attachShared(HANDLE h,uintptr_t base){
 using namespace bf2_bridge;
 if(sharedSession.view){if(sharedSession.base!=base)throw std::runtime_error("one native owner cannot attach two lane views");return;}
 if(base<MAPPING_OFFSET)throw std::runtime_error("invalid mapping base");const uintptr_t remoteView=base-MAPPING_OFFSET;
 SharedDescriptor descriptor{};Request request{};uint32_t module=0;rawRead(h,remoteView,&descriptor,sizeof(descriptor));rawRead(h,remoteView+OWNER_MODULE_OFFSET,&module,4);rawRead(h,remoteView+0x100,&request,sizeof(request));
 if(!descriptorMatches(descriptor,request,base)||memcmp(request.magic,"BF2BRC01",8)||request.version!=ABI_VERSION||request.size!=sizeof(request)||!module||!memchr(request.mapping_name,0,sizeof(request.mapping_name)))throw std::runtime_error("registered shared descriptor/request mismatch");
 if(descriptor.ready!=1&&!(request.operation==CLOSE_MAPPING&&request.status==WIN32_FAILURE))throw std::runtime_error("shared view is not ready");
 MEMORY_BASIC_INFORMATION memory{};if(!VirtualQueryEx(h,reinterpret_cast<void*>(remoteView),&memory,sizeof(memory))||reinterpret_cast<uintptr_t>(memory.AllocationBase)!=remoteView||memory.Type!=MEM_MAPPED||memory.State!=MEM_COMMIT||memory.RegionSize<MAPPING_SIZE)throw std::runtime_error("mapped target identity/extent mismatch");
 Handle mapping(OpenFileMappingA(FILE_MAP_ALL_ACCESS|FILE_MAP_EXECUTE,FALSE,request.mapping_name));if(!mapping.h)fail("OpenFileMapping shared lane");auto* view=static_cast<unsigned char*>(MapViewOfFile(mapping.h,FILE_MAP_ALL_ACCESS|FILE_MAP_EXECUTE,0,0,MAPPING_SIZE));if(!view)fail("MapViewOfFile owner");
 const auto* actual=reinterpret_cast<const SharedDescriptor*>(view);if(!descriptorMatches(*actual,request,base)){UnmapViewOfFile(view);throw std::runtime_error("local shared descriptor mismatch");}
 sharedSession.mapping=mapping.h;mapping.h=nullptr;sharedSession.view=view;sharedSession.base=base;sharedSession.module=module;sharedSession.request=request;
}
static bf2_bridge::Control bridgeControl(HANDLE h,uintptr_t module){
 bf2_bridge::Control control{};rawRead(h,module+bf2_bridge::DataRva,&control,sizeof(control));if(memcmp(control.magic,"BF2BRG01",8)||control.version!=bf2_bridge::ABI_VERSION||control.size!=sizeof(control)||control.dispatch_count!=17||control.enhancement_enabled>1||control.active_local>1||control.active_cluster>1)throw std::runtime_error("native bridge control identity mismatch");
 size_t i=0;for(const auto&range:bf2_bridge::HookRanges){if(control.inactive[i++]!=module+range.trampoline_rva)throw std::runtime_error("native bridge inactive target mismatch");}
 return control;
}
static void checkPermanentWindows(HANDLE h,uintptr_t module){
 for(const auto&range:bf2_bridge::HookRanges){Bytes expected(range.size,0x90);expected[0]=0xE9;const auto relative=static_cast<uint32_t>(range.thunk_rva-range.rva-5);memcpy(expected.data()+1,&relative,4);if(read(h,module+range.rva,range.size)!=expected)throw std::runtime_error("permanent bridge window mismatch at RVA "+std::to_string(range.rva));unsigned char thunk[6]={0xFF,0x25,0,0,0,0};const auto pointer=static_cast<uint32_t>(module+range.dispatch_rva);memcpy(thunk+2,&pointer,4);if(read(h,module+range.thunk_rva,6)!=Bytes(thunk,thunk+6))throw std::runtime_error("permanent bridge thunk mismatch");}
}
static void createShared(HANDLE h,DWORD pid,uint64_t ticks,uintptr_t module,bool* createInvoked=nullptr){
 using namespace bf2_bridge;
 if(createInvoked)*createInvoked=false;
 Request request{};memcpy(request.magic,"BF2BRC01",8);request.version=ABI_VERSION;request.size=sizeof(request);request.operation=CREATE_MAPPING;request.lane=PUBLISHER_VARIANT==26?1:2;request.pid=pid;request.variant=PUBLISHER_VARIANT;request.ai_enhancement_enabled=requireLoadedParent(h,pid,ticks,module);request.creation_ticks=ticks;
 LARGE_INTEGER stamp{};QueryPerformanceCounter(&stamp);request.session_nonce=static_cast<uint64_t>(stamp.QuadPart)^(static_cast<uint64_t>(GetCurrentProcessId())<<32)^ticks;if(!request.session_nonce)request.session_nonce=1;
 const std::string name="Local\\BF2AIShared_"+std::to_string(pid)+"_"+std::to_string(ticks)+"_"+std::to_string(request.lane)+"_"+std::to_string(request.session_nonce);if(name.size()>=sizeof(request.mapping_name))throw std::runtime_error("mapping name too long");memcpy(request.mapping_name,name.c_str(),name.size()+1);
 request.create_file_mapping=apiAddress(pid,"CreateFileMappingA");request.map_view_of_file=apiAddress(pid,"MapViewOfFile");request.unmap_view_of_file=apiAddress(pid,"UnmapViewOfFile");request.close_handle=apiAddress(pid,"CloseHandle");request.get_last_error=apiAddress(pid,"GetLastError");
 if(createInvoked)*createInvoked=true;
 coldCall(h,module,request);if(request.status!=SUCCEEDED)throw std::runtime_error("bridge create failed: status="+std::to_string(request.status)+" win32="+std::to_string(request.win32_error));
 try{
  const uint32_t module32=static_cast<uint32_t>(module),controlRva=BridgeControlRva;rawWrite(h,request.mapping_view+OWNER_MODULE_OFFSET,&module32,4);rawWrite(h,request.mapping_view+OWNER_CONTROL_RVA_OFFSET,&controlRva,4);rawWrite(h,request.mapping_view+0x100,&request,sizeof(request));attachShared(h,request.target_base);
 }catch(...){
  // CREATE completed, but the new map has not yet been reserved in Control
  // and no hook can reach it. Close only this known-owned new allocation.
  const auto originalBase=request.target_base;request.operation=CLOSE_MAPPING;request.status=PENDING;
  try{coldCall(h,module,request);if(request.status!=SUCCEEDED){if(request.mapping_view)rawWrite(h,request.mapping_view+0x100,&request,sizeof(request));std::cerr<<"BRIDGE_UNRESERVED_MAP_RETAINED base="<<originalBase<<" name="<<request.mapping_name<<" nonce="<<request.session_nonce<<" status="<<request.status<<" win32="<<request.win32_error<<'\n';}}
  catch(const std::exception&e){std::cerr<<"BRIDGE_UNRESERVED_MAP_UNKNOWN base="<<originalBase<<" name="<<request.mapping_name<<" nonce="<<request.session_nonce<<": "<<e.what()<<'\n';}
  throw;
 }
}
static void closeShared(HANDLE h){
 if(!sharedSession.view)throw std::runtime_error("close requires attached shared view");auto request=sharedSession.request;request.operation=bf2_bridge::CLOSE_MAPPING;request.status=bf2_bridge::PENDING;request.win32_error=0;
 coldCall(h,sharedSession.module,request);sharedSession.request=request;memcpy(sharedSession.view+0x100,&request,sizeof(request));MemoryBarrier();
 if(request.status!=bf2_bridge::SUCCEEDED)throw std::runtime_error("bridge close failed; completed steps preserved: status="+std::to_string(request.status)+" win32="+std::to_string(request.win32_error));sharedSession.reset();
}
