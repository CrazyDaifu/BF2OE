#include "startup_zip.hpp"
struct StartupStats{char magic[8];u32 calls,opened,closed,attempts,ready,rejected,lastFs,lastMode,lastResult;};
extern "C" __declspec(dllexport) StartupStats StartupMountTelemetry={{'C','R','S','T','A','R','1','1'}};
static long volatile StartupBusy=0;
extern "C" long __cdecl _InterlockedCompareExchange(long volatile*,long,long);
#pragma intrinsic(_InterlockedCompareExchange)
static bool StartupReadFile(void* f,u32 at,void* dst,u32 n){
 typedef u32 (__stdcall* Seek)(void*,long,long*,u32);typedef int (__stdcall* Read)(void*,void*,u32,u32*,void*);
 u32 got=0;return (*(Seek*)0x87f194)(f,(long)at,0,0)==at&&(*(Read*)0x87f0dc)(f,dst,n,&got,0)&&got==n;
}
#include "smoke_owned_mount.hpp"
#include "../native/smoke_occlusion/mount.hpp"
static void __cdecl StartupMount(void* fs,u32 mode){
 ++StartupMountTelemetry.calls;StartupMountTelemetry.lastFs=(u32)fs;StartupMountTelemetry.lastMode=mode;
 if(!(mode&255)){++StartupMountTelemetry.closed;return;}++StartupMountTelemetry.opened;
 SyncCrawlConfig();volatile u32* config=IntegratedCrawlConfig;bool demand=config&&config[-76]==0x32434642u&&config[-75]==CrawlExpectedConfigVersion&&(config[0]==1||config[-17]==1||config[CrawlLifecycleConfigRelativeWord]==1||config[CrawlAimModeSwitchRelativeWord]==1||config[CrawlSlideEnabledRelativeWord]==1||config[CrawlModernReloadRelativeWord]==1||config[CrawlAdsReloadEnabledRelativeWord]==1||config[CrawlMcxChamberEnabledRelativeWord]==1);if(!demand||!fs||*(u32*)fs!=0x910950||!*((unsigned char*)fs+0x6d))return;
 if(_InterlockedCompareExchange(&StartupBusy,1,0))return;
 ++StartupMountTelemetry.attempts;StartupMountTelemetry.lastResult=1;
 char path[512];typedef u32 (__stdcall* ModulePath)(void*,char*,u32);u32 n=(*(ModulePath*)0x87f134)(0,path,512);
 if(!n||n>=512){StartupBusy=0;return;}while(n&&path[n-1]!='\\'&&path[n-1]!='/')--n;
 const char archive[]="BF2OE\\resources\\BF2OE.resources.zip";if(!n||n+sizeof(archive)>512){StartupBusy=0;return;}for(u32 j=0;j<sizeof(archive);j++)path[n+j]=archive[j];
 unsigned short wide[512];u32 j=0;for(;path[j];j++){if((unsigned char)path[j]>=128){StartupBusy=0;return;}wide[j]=(unsigned char)path[j];}wide[j]=0;
 typedef void* (__stdcall* Open)(const unsigned short*,u32,u32,void*,u32,u32,void*);typedef u32 (__stdcall* Size)(void*,u32*);typedef int (__stdcall* Close)(void*);
 void* f=(*(Open*)0x87f110)(wide,0x80000000,1,0,3,0x80,0);
 if(f==(void*)0xffffffffu){++StartupMountTelemetry.rejected;StartupBusy=0;return;}
 u32 size=(*(Size*)0x87f198)(f,0);StartupMountTelemetry.lastResult=2;
 if(StartupZipValid(f,size,StartupReadFile,CrawlIdentity)){
  StartupMountTelemetry.lastResult=3;
  if(ReadVerify(fs,"bf2nm_resources/meta/native.identity",56,0,true)){++StartupMountTelemetry.ready;StartupMountTelemetry.lastResult=0;}
  else{
   EngineString zip,prefix;(*(Ctor*)0x87f46c)(&zip,path);(*(Ctor*)0x87f46c)(&prefix,"bf2nm_resources");
   u32 result=((u32 (__thiscall*)(void*,const EngineString*,const EngineString*,u32))0x69c300)(fs,&zip,&prefix,1);
   (*(Dtor*)0x87f228)(&prefix);(*(Dtor*)0x87f228)(&zip);
   if(result&&ReadVerify(fs,"bf2nm_resources/meta/native.identity",56,0,true)){++StartupMountTelemetry.ready;StartupMountTelemetry.lastResult=0;}else ++StartupMountTelemetry.rejected;
  }
 }else ++StartupMountTelemetry.rejected;
 (*(Close*)0x87f15c)(f);StartupBusy=0;
}
extern "C" __declspec(dllexport) u32 CustomKitMountObserver=0;
static void __cdecl SharedStartupMount(void* fs,u32 mode){StartupMount(fs,mode);(void)&SmokeStartupMount;SmokeZipPermit(fs,mode);if(CustomKitMountObserver)((void (__cdecl*)(void*,u32))CustomKitMountObserver)(fs,mode);}
extern "C" __declspec(dllexport,naked) void StartupMountHook(){__asm{
 push ebp
 mov ebp,esp
 mov al,[ebp+8]
 mov [ecx+6dh],al
 pushfd
 pushad
 mov eax,[ebp+8]
 push eax
 push ecx
 call SharedStartupMount
 add esp,8
 popad
 popfd
 pop ebp
 ret 4
}}
