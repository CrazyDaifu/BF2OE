// Isolated in-process test DLL. No hooks, game discovery, D3D or remote writes.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <new>
#include "../src/hud_runtime_monitor.hpp"
#include "../src/hud_monitor_product_binding.hpp"
extern "C" {
 __declspec(dllexport) hudmon::Page HudMonitorPageV1;
 __declspec(dllexport) hudmon::PageV2 HudMonitorPageV2;
 __declspec(dllexport) hudmon::PageV3 HudMonitorPageV3;
}
static hudmon::Monitor monitor;
static DWORD fixtureAuthority=1,fixtureStatus[17]{};
static uint64_t generation=UINT64_C(0x100000007);
template<class Page> static void clear(Page& p){p.sequence.store(0);for(auto& w:p.words)w.store(0);}
static void publish(){monitor.publish(HudMonitorPageV1,HudMonitorPageV2,HudMonitorPageV3,GetTickCount(),GetCurrentThreadId(),true,true);}
extern "C" __declspec(dllexport) DWORD WINAPI HudMonitorFixtureInit(DWORD phase){
 monitor.~Monitor();new(&monitor) hudmon::Monitor();clear(HudMonitorPageV1);clear(HudMonitorPageV2);clear(HudMonitorPageV3);
 generation=UINT64_C(0x100000007);fixtureAuthority=1;
 for(auto& word:fixtureStatus)word=0;
 fixtureStatus[0]=sizeof fixtureStatus;fixtureStatus[1]=2;fixtureStatus[2]=2;
 fixtureStatus[4]=fixtureStatus[5]=fixtureStatus[6]=1;fixtureStatus[15]=reinterpret_cast<DWORD>(&fixtureAuthority);
 auto& identity=monitor.identityBeforeHooks();identity.pid=GetCurrentProcessId();
 FILETIME created{},exit{},kernel{},user{};if(!GetProcessTimes(GetCurrentProcess(),&created,&exit,&kernel,&user))return 1;
 identity.creationLow=created.dwLowDateTime;identity.creationHigh=created.dwHighDateTime;
 identity.statusAddress=reinterpret_cast<DWORD>(fixtureStatus);
 uint8_t build[32]{};build[0]=0xab;hudmon::bindVerifiedProductBeforeHooks(monitor,2,hudmon::Backend::Corrective,build,0x10000000);
 if(phase>=1)monitor.ordinary();
 if(phase>=2)monitor.outcome(hudmon::Kind::Tick,true,true,0,0,false,false,0,false,false);
 if(phase>=12&&phase<=14){hudmon::MapAppendDetail map;map.sampledMs=GetTickCount();map.scopeMask=12;
  map.count=map.mapVertices=9;map.appendCounts=1u|(1u<<16);map.decision=phase;map.flags=8191;
  monitor.mapSample(map);}
 publish();hudmon::SnapshotV3 actual;return hudmon::read(HudMonitorPageV3,actual)?0:2;
}
extern "C" __declspec(dllexport) DWORD WINAPI HudMonitorFixtureReject(DWORD kind,DWORD reason){
 const uint32_t words[]={0xfffe0200u,0x0200001fu,0x80000000u,0x900f0000u,0x0000ffffu};
 hud_batch_shader::Diagnostic diagnostic;auto result=hud_batch_shader::inspect(words,5,hudp0::Caps{},&diagnostic);
 result.reason=static_cast<hud_batch_shader::Reason>(reason);result.accepted=reason==0;
 monitor.shaderRejected(static_cast<hudmon::Kind>(kind),generation++,0x12345678,result,diagnostic);publish();return 0;
}
template<class Page> static DWORD setWord(Page& p,DWORD offset,DWORD value){
 if(offset%4||offset/4>=sizeof(p.words)/sizeof(p.words[0]))return ERROR_INVALID_PARAMETER;
 p.words[offset/4].store(value);return 0;
}
extern "C" __declspec(dllexport) DWORD WINAPI HudMonitorFixtureWord(DWORD page,DWORD offset,DWORD value){
 if(page==0){if(offset%4||offset>=sizeof fixtureStatus)return ERROR_INVALID_PARAMETER;fixtureStatus[offset/4]=value;return 0;}
 if(page==1)return setWord(HudMonitorPageV1,offset,value);
 if(page==2)return setWord(HudMonitorPageV2,offset,value);
 if(page==3)return setWord(HudMonitorPageV3,offset,value);
 return ERROR_INVALID_PARAMETER;
}
extern "C" __declspec(dllexport) DWORD WINAPI HudMonitorFixtureSequence(DWORD page,DWORD value){
 if(page==1)HudMonitorPageV1.sequence.store(value);
 else if(page==2)HudMonitorPageV2.sequence.store(value);
 else if(page==3)HudMonitorPageV3.sequence.store(value);
 else return ERROR_INVALID_PARAMETER;return 0;
}
extern "C" __declspec(dllexport) DWORD WINAPI HudMonitorFixtureNativeRead(){
 hudmon::SnapshotV3 actual;return hudmon::read(HudMonitorPageV3,actual)?1:0;
}
BOOL WINAPI DllMain(HINSTANCE,DWORD,LPVOID){return TRUE;}
