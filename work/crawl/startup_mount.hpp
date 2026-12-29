#include "startup_zip.hpp"
#include "../native/owned_resource_path.hpp"
#include "owned_zip_open.hpp"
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
#include "menu_overlay_mount.hpp"
static void __cdecl StartupMount(void* fs,u32 mode){
 ++StartupMountTelemetry.calls;StartupMountTelemetry.lastFs=(u32)fs;StartupMountTelemetry.lastMode=mode;
 if(!(mode&255)){++StartupMountTelemetry.closed;return;}++StartupMountTelemetry.opened;
 SyncCrawlConfig();volatile u32* config=IntegratedCrawlConfig;bool demand=config&&config[-76]==0x32434642u&&config[-75]==CrawlExpectedConfigVersion&&(config[0]==1||config[-17]==1||config[CrawlLifecycleConfigRelativeWord]==1||config[CrawlAimModeSwitchRelativeWord]==1||config[CrawlSlideEnabledRelativeWord]==1||config[CrawlModernReloadRelativeWord]==1||config[CrawlAdsReloadEnabledRelativeWord]==1||config[CrawlMcxChamberEnabledRelativeWord]==1);if(!demand||!fs||*(u32*)fs!=0x910950||!*((unsigned char*)fs+0x6d))return;
 if(_InterlockedCompareExchange(&StartupBusy,1,0))return;
 ++StartupMountTelemetry.attempts;StartupMountTelemetry.lastResult=1;
 OwnedResourcePath::Wide wide[OwnedResourcePath::WideCapacity];
 char path[OwnedResourcePath::Utf8Capacity];
 if(!OwnedResourcePath::gameFile(wide,"BF2OE\\resources\\BF2OE.resources.zip")||
    !OwnedResourcePath::utf8(wide,path)){StartupBusy=0;return;}
 typedef u32 (__stdcall* Size)(void*,u32*);typedef int (__stdcall* Close)(void*);
 void* f=OwnedResourcePath::openRead(wide);
 if(!f){++StartupMountTelemetry.rejected;StartupBusy=0;return;}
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
static void __cdecl SharedStartupMount(void* fs,u32 mode){MenuOverlayStartupMount(fs,mode);StartupMount(fs,mode);(void)&SmokeStartupMount;SmokeZipPermit(fs,mode);if(CustomKitMountObserver)((void (__cdecl*)(void*,u32))CustomKitMountObserver)(fs,mode);}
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
