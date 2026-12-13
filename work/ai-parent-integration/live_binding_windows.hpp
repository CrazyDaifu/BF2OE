#pragma once
// Read-only Windows implementation. Compile only into the selected x86 owner.
#include <windows.h>
#include <tlhelp32.h>
#include <bcrypt.h>
#include <string>
#include <vector>
#include <cwctype>
#include "live_binding_core.hpp"
#pragma comment(lib,"bcrypt.lib")
namespace bf2oe_live {
struct ScopedHandle { HANDLE h;explicit ScopedHandle(HANDLE value):h(value){}~ScopedHandle(){if(h&&h!=INVALID_HANDLE_VALUE)CloseHandle(h);}ScopedHandle(const ScopedHandle&)=delete;ScopedHandle& operator=(const ScopedHandle&)=delete; };
inline std::wstring normalized(std::wstring p){for(auto& c:p){if(c==L'/')c=L'\\';c=static_cast<wchar_t>(std::towlower(c));}if(p.compare(0,4,L"\\\\?\\")==0)p.erase(0,4);return p;}
inline std::wstring finalPath(HANDLE h){std::vector<wchar_t> buffer(32768);DWORD n=GetFinalPathNameByHandleW(h,buffer.data(),DWORD(buffer.size()),FILE_NAME_NORMALIZED);require(n&&n<buffer.size(),"file canonical path failed");return normalized(std::wstring(buffer.data(),n));}
namespace detail {
struct ScopedAlgorithmProvider {
 BCRYPT_ALG_HANDLE value=nullptr;
 ScopedAlgorithmProvider()=default;
 ScopedAlgorithmProvider(const ScopedAlgorithmProvider&)=delete;
 ScopedAlgorithmProvider& operator=(const ScopedAlgorithmProvider&)=delete;
 ~ScopedAlgorithmProvider(){if(value)BCryptCloseAlgorithmProvider(value,0);}
};
struct ScopedHash {
 BCRYPT_HASH_HANDLE value=nullptr;
 ScopedHash()=default;
 ScopedHash(const ScopedHash&)=delete;
 ScopedHash& operator=(const ScopedHash&)=delete;
 ~ScopedHash(){if(value)BCryptDestroyHash(value);}
};
template<class AfterCreate>
inline std::string fileSha256WithAfterCreate(HANDLE h,uint64_t bytes,AfterCreate afterCreate){
 LARGE_INTEGER size;require(GetFileSizeEx(h,&size)&&uint64_t(size.QuadPart)==bytes,"bridge file size");
 // The provider guard is active before open, including any partial-open error path.
 ScopedAlgorithmProvider alg;
 require(BCryptOpenAlgorithmProvider(&alg.value,BCRYPT_SHA256_ALGORITHM,nullptr,0)>=0,"SHA256 provider");
 DWORD objectBytes=0,result=0;
 require(BCryptGetProperty(alg.value,BCRYPT_OBJECT_LENGTH,reinterpret_cast<PUCHAR>(&objectBytes),sizeof(objectBytes),&result,0)>=0&&result==4,"SHA256 object");
 std::vector<unsigned char> object(objectBytes),chunk(65536);
 // Declared after object: BCryptDestroyHash always runs while its backing object buffer is alive.
 ScopedHash hash;
 require(BCryptCreateHash(alg.value,&hash.value,object.data(),objectBytes,nullptr,0,0)>=0,"SHA256 create");
 afterCreate();
 uint64_t total=0;for(;;){DWORD got=0;require(ReadFile(h,chunk.data(),DWORD(chunk.size()),&got,nullptr)!=0,"bridge file read");if(!got)break;total+=got;require(total<=bytes&&BCryptHashData(hash.value,chunk.data(),got,0)>=0,"SHA256 data");}
 require(total==bytes,"bridge file truncated");unsigned char digest[32];require(BCryptFinishHash(hash.value,digest,32,0)>=0,"SHA256 finish");std::string out;const char* hex="0123456789abcdef";for(auto v:digest){out+=hex[v>>4];out+=hex[v&15];}return out;
}
}
inline std::string fileSha256(HANDLE h,uint64_t bytes){
 return detail::fileSha256WithAfterCreate(h,bytes,[](){});
}
class WindowsReader {
 HANDLE process_;DWORD pid_;std::wstring productPath_,bridgePath_;ScopedHandle bridgeFile_;
 static uint64_t creation(HANDLE h){FILETIME a,b,c,d;require(GetProcessTimes(h,&a,&b,&c,&d)!=0,"process creation query");return (uint64_t(a.dwHighDateTime)<<32)|a.dwLowDateTime;}
 MODULEENTRY32W find(uintptr_t base,bool main){
  ScopedHandle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPMODULE|TH32CS_SNAPMODULE32,pid_));require(snapshot.h!=INVALID_HANDLE_VALUE,"module snapshot");MODULEENTRY32W e{};e.dwSize=sizeof(e);require(Module32FirstW(snapshot.h,&e)!=0,"module enumeration");
  bool found=false;MODULEENTRY32W result{};
  do{if((main&&normalized(e.szModule)==L"bf2.exe")||(!main&&reinterpret_cast<uintptr_t>(e.modBaseAddr)==base)){require(!found,"ambiguous module");result=e;found=true;}}while(Module32NextW(snapshot.h,&e));
  require(GetLastError()==ERROR_NO_MORE_FILES&&found,"loaded module missing");return result;
 }
 static Module value(const MODULEENTRY32W& e){return {reinterpret_cast<uintptr_t>(e.modBaseAddr),e.modBaseSize};}
public:
 WindowsReader(HANDLE process,DWORD pid):process_(process),pid_(pid),bridgeFile_(INVALID_HANDLE_VALUE){}
 void identity(uint32_t pid,uint64_t ticks){require(pid&&pid==pid_&&GetProcessId(process_)==pid&&WaitForSingleObject(process_,0)==WAIT_TIMEOUT&&creation(process_)==ticks,"process PID/creation/liveness mismatch");}
 Module product(){auto e=find(0,true);ScopedHandle file(CreateFileW(e.szExePath,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr));require(file.h!=INVALID_HANDLE_VALUE,"product canonical path");productPath_=finalPath(file.h);verifyHeader(value(e));return value(e);}
 Module bridge(Module,uintptr_t base){
  auto e=find(base,false);require(normalized(e.szModule)==L"aidll.dll","private bridge module name");
  require(bridgeFile_.h==INVALID_HANDLE_VALUE,"reader reused");
  // Deny writes/deletes while this admission proof is assembled. Never hash BF2.exe.
  bridgeFile_.h=CreateFileW(e.szExePath,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);require(bridgeFile_.h!=INVALID_HANDLE_VALUE,"private bridge file pin");bridgePath_=finalPath(bridgeFile_.h);
  auto slash=productPath_.find_last_of(L'\\');require(slash!=std::wstring::npos&&bridgePath_==productPath_.substr(0,slash)+L"\\bf2oe\\bin\\ai-async\\aidll.dll","private bridge path mismatch");
  require(fileSha256(bridgeFile_.h,BridgeFileBytes)==BridgeSha256,"private004E file identity");verifyHeader(value(e));return value(e);
 }
 void read(Module m,uintptr_t address,void* out,size_t bytes){
  require(address>=m.base&&bytes>0&&address-m.base<m.bytes&&bytes<=m.bytes-(address-m.base),"read outside module");
  uintptr_t cursor=address,end=address+bytes;while(cursor<end){MEMORY_BASIC_INFORMATION region{};require(VirtualQueryEx(process_,reinterpret_cast<void*>(cursor),&region,sizeof(region))==sizeof(region),"VirtualQueryEx");
   DWORD p=region.Protect&0xff;require(region.State==MEM_COMMIT&&region.Type==MEM_IMAGE&&reinterpret_cast<uintptr_t>(region.AllocationBase)==m.base&&!(region.Protect&PAGE_GUARD)&&(p==PAGE_READONLY||p==PAGE_READWRITE||p==PAGE_WRITECOPY||p==PAGE_EXECUTE_READ||p==PAGE_EXECUTE_READWRITE||p==PAGE_EXECUTE_WRITECOPY),"unreadable image region");
   uintptr_t r=reinterpret_cast<uintptr_t>(region.BaseAddress);require(region.RegionSize>0&&r<=cursor&&region.RegionSize<=UINTPTR_MAX-r&&r+region.RegionSize>cursor,"region overflow");cursor=(r+region.RegionSize<end)?r+region.RegionSize:end;
  }
  SIZE_T got=0;require(ReadProcessMemory(process_,reinterpret_cast<void*>(address),out,bytes,&got)&&got==bytes,"short remote read");
 }
 void verifyHeader(Module m){
  unsigned char dos[64];read(m,m.base,dos,sizeof(dos));require(dos[0]=='M'&&dos[1]=='Z',"loaded DOS identity");uint32_t pe=word(dos+60);
  require(bounded(pe,84,m.bytes),"loaded PE offset");unsigned char nt[84];read(m,m.base+pe,nt,sizeof(nt));
  require(word(nt)==0x4550&&nt[4]==0x4c&&nt[5]==1&&nt[24]==0x0b&&nt[25]==1&&word(nt+24+56)==m.bytes,"loaded PE32 image identity");
 }
 void policy(){BOOL wow=FALSE,permanent=FALSE;DWORD flags=~DWORD(0);require(IsWow64Process(process_,&wow)&&wow,"WOW64 admission failed");require(GetProcessDEPPolicy(process_,&flags,&permanent)&&flags==0,"DEP admission requires successful flags==0");}
 void unchanged(Module product,Module bridge){auto p=find(product.base,true),b=find(bridge.base,false);require(value(p).base==product.base&&p.modBaseSize==product.bytes&&b.modBaseSize==bridge.bytes,"module changed during read");
  ScopedHandle pf(CreateFileW(p.szExePath,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr));ScopedHandle bf(CreateFileW(b.szExePath,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr));require(pf.h!=INVALID_HANDLE_VALUE&&bf.h!=INVALID_HANDLE_VALUE&&finalPath(pf.h)==productPath_&&finalPath(bf.h)==bridgePath_,"module path changed");
  BY_HANDLE_FILE_INFORMATION a{},z{};require(GetFileInformationByHandle(bridgeFile_.h,&a)&&GetFileInformationByHandle(bf.h,&z)&&a.dwVolumeSerialNumber==z.dwVolumeSerialNumber&&a.nFileIndexHigh==z.nFileIndexHigh&&a.nFileIndexLow==z.nFileIndexLow,"bridge file replaced");
 }
};
}
