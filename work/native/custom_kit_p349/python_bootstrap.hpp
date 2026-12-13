#include "python_loader_source.h"
// Only the original mode-0 bf2.init_module non-NULL success edge calls this.
// CPython calls remain on the original synchronous initialization stack.
struct ProgressionBootstrapTrace {U magic,calls,packRejected,apiRejected,failed,installed;};
extern "C" __declspec(dllexport) ProgressionBootstrapTrace CustomKitP349PythonTrace={0x34595043};
static char ProgressionBootstrapSource[8192];
static_assert(sizeof(ProgressionPythonLoaderSource)+1024+128<=sizeof(ProgressionBootstrapSource),"Fixed Python loader plus worst-case quoted path must fit bootstrap buffer");
static void CustomKitP349PythonBootstrap(){
 if(!CustomKitP349Enabled)return;
 ++CustomKitP349PythonTrace.calls;
 char path[512];if(!ownPack(path)){++CustomKitP349PythonTrace.packRejected;FailProgression(Progression.epoch);NotifyProgressionUi();return;}
 typedef void* (__stdcall* Module)(const char*);typedef int (__cdecl* Run)(const char*);typedef void* (__cdecl* Error)();typedef void (__cdecl* Print)();
 void* module=(*(Module*)0x87f148)("dice_py.dll");
 if(!module||(*(Error*)0x87f9b4)()){++CustomKitP349PythonTrace.apiRejected;FailProgression(Progression.epoch);NotifyProgressionUi();return;}
 if(!CustomKitP349InitPythonBridge(module,*(void**)0x87f14c)){++CustomKitP349PythonTrace.apiRejected;if((*(Error*)0x87f9b4)())(*(Print*)0x87fa18)();FailProgression(Progression.epoch);NotifyProgressionUi();return;}
 // Paths admitted by ownPack are bounded ASCII. Quote each backslash/apostrophe
 // rather than inserting an unchecked file name into Python source.
 char* source=ProgressionBootstrapSource;U n=0;const char* prefix="_bf2oe_path='";
 for(U i=0;prefix[i];i++)source[n++]=prefix[i];
 for(U i=0;path[i];i++){if(path[i]=='\\'||path[i]=='\'')source[n++]='\\';source[n++]=path[i];}
 source[n++]='\'';source[n++]='\n';
 for(U i=0;ProgressionPythonLoaderSource[i];i++){if(n>=sizeof(ProgressionBootstrapSource)-1){++CustomKitP349PythonTrace.failed;FailProgression(Progression.epoch);NotifyProgressionUi();return;}source[n++]=ProgressionPythonLoaderSource[i];}source[n]=0;
 if((*(Run*)0x87f9dc)(source)!=0){++CustomKitP349PythonTrace.failed;if((*(Error*)0x87f9b4)())(*(Print*)0x87fa18)();FailProgression(Progression.epoch);NotifyProgressionUi();return;}
 ++CustomKitP349PythonTrace.installed;
}
extern "C" __declspec(dllexport,naked) void CustomKitP349PythonInitSuccessHook(){__asm{
 pushfd
 pushad
 mov ebx,esp
 sub esp,528
 and esp,0FFFFFFF0h
 fxsave [esp]
 fninit
 push 01F80h
 ldmxcsr [esp]
 add esp,4
 call CustomKitP349PythonBootstrap
 fxrstor [esp]
 mov esp,ebx
 popad
 popfd
 add dword ptr [eax],-1
 jnz referenced
 push 046378Ah
 ret
referenced:
 push 0463794h
 ret
}}
