extern "C" __declspec(dllexport) void SyncCrawlConfig();
extern "C" __declspec(dllexport) unsigned int CrawlMode;
static void NoteOriginalAnimation(void*,unsigned int);
static void InvalidateCrawlClip(void*);
static bool EnsureExtrasAt(unsigned int);
static bool UniversalReady();
typedef unsigned int u32;
struct EngineString {u32 proxy;union {char text[16];const char* data;};u32 length,capacity;};
static_assert(sizeof(EngineString)==28,"engine string ABI");
#include "crawl_bindings.hpp"
typedef void (__thiscall *Ctor)(EngineString*,const char*);
typedef void (__thiscall *Dtor)(EngineString*);
struct Stats {char magic[8];u32 visits,matched,mountAttempts,mountDone,identityPass,identityFail,filePass,fileFail,redirects,parsed,parseFailed,fallback,boneCount,frameCount,lastDirection,lastManager,parsedMask;};
extern "C" __declspec(dllexport) Stats CrawlStats={{'C','R','A','W','L','P','1','A'}};
extern "C" __declspec(dllexport) u32 CrawlEnabled=1;
using CrawlOverrideLookup=u32 (__cdecl*)(void*);
extern "C" __declspec(dllexport) CrawlOverrideLookup CrawlWeaponOverride=0;
static bool CrawlConfigReady=true;
static void* mountedFs=0;
static bool Same(const EngineString* s,const char* expected){
 if(!s||s->length>255||s->capacity<s->length||s->capacity>1048576)return false;
 const char* p=s->capacity<16?s->text:s->data;if(!p)return false;
 u32 i=0;while(expected[i]){if(i>=s->length)return false;char c=p[i],e=expected[i];if(c>='A'&&c<='Z')c+=32;if(e>='A'&&e<='Z')e+=32;if(i>=s->length||c!=e)return false;++i;}return i==s->length;
}
struct ResourceReadStats{char magic[8];u32 calls,lastFs,lastFile,lastRequired,lastGot,lastResult,lastMismatch,identityWords[14];};
extern "C" __declspec(dllexport) ResourceReadStats ResourceReadTelemetry={{'C','R','F','S','0','2','5','0'}};
static bool ReadVerify(void* fs,const char* path,u32 size,u32 expected,bool identity){
 ++ResourceReadTelemetry.calls;ResourceReadTelemetry.lastFs=(u32)fs;ResourceReadTelemetry.lastRequired=size;ResourceReadTelemetry.lastGot=0;ResourceReadTelemetry.lastResult=1;
 EngineString name;(*(Ctor*)0x87F46C)(&name,path);
 void* f=((void* (__thiscall *)(void*,const EngineString*,u32,u32,u32))(*(u32**)fs)[6])(fs,&name,2,0,0);
 (*(Dtor*)0x87F228)(&name);ResourceReadTelemetry.lastFile=(u32)f;if(!f)return false;
 // Fixed bounded workspace; this loader is synchronous and original parser uses global scratch.
 static unsigned char bytes[65536];bool ok=size<=sizeof(bytes);u32 got=0;
 if(ok)got=((u32 (__thiscall *)(void*,void*,u32))(*(u32**)f)[4])(f,bytes,size);
 ((void (__thiscall *)(void*))(*(u32**)f)[2])(f);
 ResourceReadTelemetry.lastGot=got;ResourceReadTelemetry.lastResult=2;if(!ok||got!=size)return false;
 if(identity){for(u32 w=0;w<14;++w)ResourceReadTelemetry.identityWords[w]=((u32*)bytes)[w];ResourceReadTelemetry.lastResult=3;for(u32 i=0;i<size;++i)if(bytes[i]!=CrawlIdentity[i]){ResourceReadTelemetry.lastMismatch=i;return false;}ResourceReadTelemetry.lastResult=0;return true;}
 u32 hash=2166136261u;for(u32 i=0;i<size;++i)hash=(hash^bytes[i])*16777619u;ResourceReadTelemetry.lastResult=hash==expected?0:4;return hash==expected;
}
#include "runtime_abi.hpp"
extern "C" __declspec(dllexport) volatile u32* IntegratedCrawlConfig=0;
#include "startup_mount.hpp"
#include "../native/smoke_occlusion/runtime.hpp"
static bool MountAndVerify(const ClipBinding& clip){
 void* fs=*(void**)0x9FFCA8;if(!fs)return false;
 if(mountedFs!=fs&&ReadVerify(fs,"bf2nm_resources/meta/native.identity",56,0,true))mountedFs=fs;
 // Resources must be registered by the host before game startup; never mount at runtime.
 if(!ReadVerify(fs,"bf2nm_resources/meta/native.identity",56,0,true)){++CrawlStats.identityFail;return false;}mountedFs=fs;++CrawlStats.identityPass;
 if(!ReadVerify(fs,clip.privatePath,clip.bytes,clip.fnv,false)){++CrawlStats.fileFail;return false;}++CrawlStats.filePass;return true;
}
#ifndef ORIGINAL_LOAD_CONTINUATION
#define ORIGINAL_LOAD_CONTINUATION 07FD1F9h
#endif
extern "C" __declspec(naked) bool OriginalLoader(){__asm {
 push ebp
 mov ebp,esp
 sub esp,110h
 push ORIGINAL_LOAD_CONTINUATION
 ret
}}
typedef bool (__thiscall *Loader)(void*,const EngineString*);
extern "C" __declspec(dllexport) bool __fastcall CrawlLoader(void* animation,void*,const EngineString* original){
 SyncCrawlConfig(); ++CrawlStats.visits;
 if(!animation)return ((Loader)OriginalLoader)(animation,original);
 const bool fresh=*(unsigned char*)animation==0;
 const bool prepare=CrawlEnabled&&CrawlMode==1;
 // Original animations always load unchanged; one verified arm-only set serves every eligible slot.
 bool result=((Loader)OriginalLoader)(animation,original);
 if(result&&fresh)InvalidateCrawlClip(animation);
 if(result&&prepare&&!UniversalReady()){++CrawlStats.matched;++CrawlStats.parsed;CrawlStats.lastManager=(u32)animation;CrawlStats.boneCount=*(u32*)((char*)animation+0x28);CrawlStats.frameCount=*(unsigned short*)((char*)animation+0x3c);NoteOriginalAnimation(animation,0);if(!EnsureExtrasAt(0))++CrawlStats.fallback;}
 return result;
}
