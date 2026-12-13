#include <windows.h>
#include <tlhelp32.h>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#include "../ai-aidll-bridge-20261024/bridge_abi.hpp"
#include "../ai-aidll-bridge-20261024/bridge_layout.hpp"

#pragma section(".cfg", read, write)
extern "C" __declspec(dllexport) __declspec(allocate(".cfg")) unsigned char RuntimeConfig[680]{};
extern "C" __declspec(dllexport) unsigned char FixtureFinalBuildMarker[96]{};

#pragma code_seg(push, ".qapi")
extern "C" __declspec(dllexport) __declspec(noinline) uint32_t __cdecl BF2OEQueryAiSettings(uint32_t* value){
 if(value)*value=*reinterpret_cast<volatile uint32_t*>(RuntimeConfig+468);return 1;
}
#pragma code_seg(pop)
#pragma code_seg(push, ".bapi")
extern "C" __declspec(dllexport) __declspec(noinline) uint32_t __cdecl BF2OEAiSessionBindVerified(uint32_t version,const void* token){
 return version==2&&token!=nullptr?1u:0u;
}
#pragma code_seg(pop)
#pragma code_seg(push, ".sapi")
extern "C" __declspec(dllexport) __declspec(noinline) uint32_t __cdecl BF2OEAiSessionSnapshot(uint32_t version,void* out){
 return version==2&&out!=nullptr?1u:0u;
}
#pragma code_seg(pop)

static uint64_t creation(HANDLE process){
 FILETIME a{},b{},c{},d{};if(!GetProcessTimes(process,&a,&b,&c,&d))throw std::runtime_error("GetProcessTimes");
 return (uint64_t(a.dwHighDateTime)<<32)|a.dwLowDateTime;
}
static uint32_t moduleSize(HMODULE module){
 auto* dos=reinterpret_cast<IMAGE_DOS_HEADER*>(module);auto* nt=reinterpret_cast<IMAGE_NT_HEADERS32*>(reinterpret_cast<unsigned char*>(module)+dos->e_lfanew);
 if(dos->e_magic!=IMAGE_DOS_SIGNATURE||nt->Signature!=IMAGE_NT_SIGNATURE||nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR32_MAGIC)throw std::runtime_error("invalid bridge PE");
 return nt->OptionalHeader.SizeOfImage;
}
static void setBridgeControl(HMODULE bridge){
 auto* control=reinterpret_cast<bf2_bridge::Control*>(reinterpret_cast<uintptr_t>(bridge)+bf2_bridge::DataRva);
 DWORD old=0;if(!VirtualProtect(control,sizeof(*control),PAGE_READWRITE,&old))throw std::runtime_error("VirtualProtect bridge control");
 std::memset(control,0,sizeof(*control));std::memcpy(control->magic,"BF2BRG01",8);control->version=bf2_bridge::ABI_VERSION;
 control->size=sizeof(*control);control->dispatch_count=17;unsigned index=0;
 for(const auto& range:bf2_bridge::HookRanges){const uint32_t target=static_cast<uint32_t>(reinterpret_cast<uintptr_t>(bridge)+range.trampoline_rva);control->dispatch[index]=target;control->inactive[index]=target;++index;}
 if(!VirtualProtect(control,sizeof(*control),old,&old))throw std::runtime_error("restore bridge control protection");
 FlushInstructionCache(GetCurrentProcess(),control,sizeof(*control));
}
static std::wstring modulePath(){
 std::vector<wchar_t> value(32768);DWORD count=GetModuleFileNameW(nullptr,value.data(),static_cast<DWORD>(value.size()));
 if(!count||count>=value.size())throw std::runtime_error("GetModuleFileNameW");return std::wstring(value.data(),count);
}
static std::wstring pipePath(DWORD pid,uint64_t ticks){
 return L"\\\\.\\pipe\\BF2OE_AI_"+std::to_wstring(pid)+L"_"+std::to_wstring(ticks)+L"_Commands";
}
static void pipeServer(std::wstring name,uintptr_t bridge,uint32_t bridgeBytes,HANDLE stopEvent){
 for(;;){
  HANDLE pipe=CreateNamedPipeW(name.c_str(),PIPE_ACCESS_DUPLEX,PIPE_TYPE_MESSAGE|PIPE_READMODE_MESSAGE|PIPE_WAIT,
      1,128,128,0,nullptr);
  if(pipe==INVALID_HANDLE_VALUE)return;
  const BOOL connected=ConnectNamedPipe(pipe,nullptr)||GetLastError()==ERROR_PIPE_CONNECTED;
  if(connected){
   uint32_t request[32]{};DWORD read=0;
   if(ReadFile(pipe,request,sizeof(request),&read,nullptr)&&read==sizeof(request)&&request[0]==0x32504341&&request[1]==2&&request[2]==128&&request[3]==1){
    uint32_t reply[32]{};std::memcpy(reply,request,5*sizeof(uint32_t));reply[5]=0;
    uint32_t* snapshot=reply+6;snapshot[0]=0x324c4941;snapshot[1]=2;snapshot[2]=96;snapshot[3]=2;
    const bool stopped=WaitForSingleObject(stopEvent,0)==WAIT_OBJECT_0;
    snapshot[4]=static_cast<uint32_t>(bridge);snapshot[5]=bridgeBytes;snapshot[6]=147920;snapshot[7]=stopped?5u:4u;
    for(unsigned i=0;i<4;++i)snapshot[8+i]=request[5+i];for(unsigned i=0;i<2;++i)snapshot[12+i]=request[9+i];
    snapshot[14]=stopped?1u:0u;snapshot[15]=0;snapshot[16]=1;snapshot[17]=1;snapshot[18]=static_cast<uint32_t>(bridge);
    snapshot[19]=0;snapshot[22]=stopped?1u:0u;snapshot[23]=0;
    DWORD written=0;WriteFile(pipe,reply,sizeof(reply),&written,nullptr);
   }
   FlushFileBuffers(pipe);DisconnectNamedPipe(pipe);
  }
  CloseHandle(pipe);
 }
}
static void fillFinalBuildMarker(){
 HMODULE image=GetModuleHandleW(nullptr);auto* dos=reinterpret_cast<IMAGE_DOS_HEADER*>(image);
 auto* nt=reinterpret_cast<IMAGE_NT_HEADERS32*>(reinterpret_cast<unsigned char*>(image)+dos->e_lfanew);
 const uint32_t base=static_cast<uint32_t>(reinterpret_cast<uintptr_t>(image));
 const uint32_t rva=static_cast<uint32_t>(reinterpret_cast<uintptr_t>(FixtureFinalBuildMarker)-base);
 uint32_t config[2]={0x32434642,134};std::memcpy(RuntimeConfig,config,sizeof(config));
 uint32_t enabled=1,debug=0;std::memcpy(RuntimeConfig+468,&enabled,4);std::memcpy(RuntimeConfig+664,&enabled,4);std::memcpy(RuntimeConfig+668,&debug,4);
 std::memset(FixtureFinalBuildMarker,0,sizeof(FixtureFinalBuildMarker));std::memcpy(FixtureFinalBuildMarker,"BF2OEAIHOOKMETA1",16);
 uint32_t* x=reinterpret_cast<uint32_t*>(FixtureFinalBuildMarker+16);x[0]=0x31484941;x[1]=1;x[2]=80;x[3]=base;
 x[4]=nt->OptionalHeader.SizeOfImage;x[5]=nt->FileHeader.TimeDateStamp;x[6]=nt->OptionalHeader.AddressOfEntryPoint;x[7]=0;
 x[8]=nt->FileHeader.NumberOfSections;x[9]=nt->OptionalHeader.SizeOfHeaders;x[10]=nt->FileHeader.SizeOfOptionalHeader;x[11]=rva;
 for(unsigned i=0;i<32;++i)FixtureFinalBuildMarker[64+i]=static_cast<unsigned char>(i+1);
}
int main(){
 try{
  fillFinalBuildMarker();const DWORD pid=GetCurrentProcessId();const uint64_t ticks=creation(GetCurrentProcess());
  std::wstring path=modulePath();const auto slash=path.find_last_of(L"\\/");if(slash==std::wstring::npos)throw std::runtime_error("fixture executable path");
  std::wstring bridgePath=path.substr(0,slash+1)+L"bf2oe\\bin\\ai-async\\AIDLL.dll";
  // The resident callback is self-contained and receives every Win32 entry
  // point through its authenticated request. Map the exact DLL image without
  // resolving unrelated legacy imports that this fixture never executes.
  HMODULE bridge=LoadLibraryExW(bridgePath.c_str(),nullptr,DONT_RESOLVE_DLL_REFERENCES);
  if(!bridge)throw std::runtime_error("LoadLibrary AIDLL failed (win32="+std::to_string(GetLastError())+")");setBridgeControl(bridge);const auto bytes=moduleSize(bridge);
  const std::wstring eventName=L"Local\\BF2OE_SuspendExit_"+std::to_wstring(pid);
  HANDLE exitEvent=CreateEventW(nullptr,TRUE,FALSE,eventName.c_str());if(!exitEvent)throw std::runtime_error("CreateEvent exit thread");
  std::thread exitThread([exitEvent](){WaitForSingleObject(exitEvent,INFINITE);});const DWORD exitTid=GetThreadId(exitThread.native_handle());
  const std::wstring stopName=L"Local\\BF2OE_AllocationStop_"+std::to_wstring(pid);
  HANDLE stopEvent=CreateEventW(nullptr,TRUE,FALSE,stopName.c_str());if(!stopEvent)throw std::runtime_error("CreateEvent allocation stop");
  if(!exitTid)throw std::runtime_error("GetThreadId exit thread");std::thread server(pipeServer,pipePath(pid,ticks),reinterpret_cast<uintptr_t>(bridge),bytes,stopEvent);
  std::cout<<"{\"pid\":"<<pid<<",\"creation_ticks\":"<<ticks<<",\"product_base\":"<<reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))
   <<",\"module_base\":"<<reinterpret_cast<uintptr_t>(bridge)
   <<",\"exit_tid\":"<<exitTid<<",\"exit_event\":\"Local\\\\BF2OE_SuspendExit_"<<pid<<"\",\"stop_event\":\"Local\\\\BF2OE_AllocationStop_"<<pid<<"\"}"<<std::endl;
  Sleep(INFINITE);return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}
}
