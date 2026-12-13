#pragma once
#include <windows.h>
#include <atomic>
#include <string>
#include "ail2_owner_snapshot.hpp"
namespace bf2oe_owner_snapshot {
struct Handle { HANDLE h;explicit Handle(HANDLE value):h(value){}~Handle(){if(h&&h!=INVALID_HANDLE_VALUE)CloseHandle(h);}Handle(const Handle&)=delete;Handle& operator=(const Handle&)=delete; };
inline uint64_t creation(HANDLE h){FILETIME a{},b{},c{},d{};require(GetProcessTimes(h,&a,&b,&c,&d)!=0,"ACP2 process creation");return uint64_t(a.dwLowDateTime)|(uint64_t(a.dwHighDateTime)<<32);}
inline void live(HANDLE h,uint32_t pid,uint64_t ticks){require(h&&GetProcessId(h)==pid&&WaitForSingleObject(h,0)==WAIT_TIMEOUT&&creation(h)==ticks,"ACP2 pinned process identity/liveness");}
inline std::string environment(const char* name){char value[256];DWORD n=GetEnvironmentVariableA(name,value,sizeof(value));require(n&&n<sizeof(value),"AIL2 owner environment missing/oversize");return std::string(value,n);}
inline Expected expected(uint32_t pid,uint64_t ticks,uint32_t lane){
 Expected e{};e.targetPid=pid;e.targetCreation=ticks;
 words(environment("BF2OE_AIL2_SESSION"),e.session,4);words(environment("BF2OE_AIL2_LEASE"),e.lease,2);
 e.lane=uint32_t(decimal(environment("BF2OE_AIL2_LANE"),1));require(e.lane==lane,"AIL2 binary lane mismatch");
 e.ownerPid=uint32_t(decimal(environment("BF2OE_AIL2_LANE_PID"),UINT32_MAX));
 e.ownerCreation=decimal(environment("BF2OE_AIL2_LANE_CREATION"),UINT64_MAX);validate(e);return e;
}
inline std::wstring pipe_name(uint32_t pid,uint64_t ticks){
 wchar_t value[256];DWORD n=GetEnvironmentVariableW(L"BF2OE_AIL2_PIPE",value,256);require(n&&n<256,"AIL2 command pipe missing");
 std::wstring name(value,n);const std::wstring exact=L"\\\\.\\pipe\\BF2OE_AI_"+std::to_wstring(pid)+L"_"+std::to_wstring(ticks)+L"_Commands";
 require(name==exact,"AIL2 command pipe identity");return name;
}
inline Authority snapshot(HANDLE target,const Expected& e,uintptr_t module,bool admission=true){
 live(target,e.targetPid,e.targetCreation);
 Handle owner(OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,e.ownerPid));
 live(owner.h,e.ownerPid,e.ownerCreation);
 const auto name=pipe_name(e.targetPid,e.targetCreation);HANDLE opened=INVALID_HANDLE_VALUE;
 const ULONGLONG until=GetTickCount64()+2000;
 for(;;){opened=CreateFileW(name.c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_EXISTING,0,nullptr);if(opened!=INVALID_HANDLE_VALUE)break;
  const DWORD error=GetLastError();require((error==ERROR_PIPE_BUSY||error==ERROR_FILE_NOT_FOUND)&&GetTickCount64()<until,"ACP2 command pipe unavailable");
  live(target,e.targetPid,e.targetCreation);if(!WaitNamedPipeW(name.c_str(),100)){DWORD waitError=GetLastError();require(waitError==ERROR_SEM_TIMEOUT||waitError==ERROR_PIPE_BUSY||waitError==ERROR_FILE_NOT_FOUND,"ACP2 pipe wait failed");if(waitError==ERROR_FILE_NOT_FOUND)Sleep(10);}}
 Handle pipe(opened);ULONG server=0;require(GetNamedPipeServerProcessId(pipe.h,&server)&&server==e.targetPid,"ACP2 server is not pinned target");
 live(target,e.targetPid,e.targetCreation);
 static std::atomic<uint32_t> next{1};uint32_t id=next.load();
 for(;;){require(id!=UINT32_MAX,"ACP2 request counter exhausted");if(next.compare_exchange_weak(id,id+1))break;}
 const Packet command=request(e,id);Packet reply{};DWORD count=0;
 require(WriteFile(pipe.h,&command,sizeof(command),&count,nullptr)&&count==sizeof(command),"ACP2 short command write");
 require(ReadFile(pipe.h,&reply,sizeof(reply),&count,nullptr)&&count==sizeof(reply),"ACP2 short snapshot response");
 const Snapshot observed=response(reply,command,e,module,admission);
 live(target,e.targetPid,e.targetCreation);live(owner.h,e.ownerPid,e.ownerCreation);
 return Authority{e,observed};
}
}
