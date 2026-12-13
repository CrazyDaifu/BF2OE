#pragma once
#include "smoke_owned_policy.hpp"
#include "smoke_owned_zip.hpp"
#include "smoke_owned_sources.hpp"

// Independent conditional word in the BF2OE-owned payload. Host sets it via
// the reviewed catalog; native Config CV134 and the AI ABI do not change.
extern "C" __declspec(dllexport) volatile u32 SmokeMountEnabled=0;
struct SmokeMountStats {char magic[8];u32 attempts,lastResult,mounted,already,denied;};
extern "C" __declspec(dllexport) SmokeMountStats SmokeMountTelemetry={{'S','M','O','K','E','M','1','A'}};
static long volatile SmokeMountBusy=0;
static SmokeOwnedMount::State SmokeMountState={};
static bool SmokeSafeRead(const void* from,void* into,u32 size){
 typedef void* (__stdcall* Module)(const char*);typedef void* (__stdcall* Proc)(void*,const char*);
 typedef int (__stdcall* ReadProcess)(void*,const void*,void*,u32,u32*);
 static ReadProcess reader=0;
 if(!reader){void* kernel=(*(Module*)0x87f148)("kernel32.dll");if(!kernel)return false;reader=(ReadProcess)(*(Proc*)0x87f14c)(kernel,"ReadProcessMemory");}
 if(!reader||!from||!into)return false;u32 got=0;return reader((void*)-1,from,into,size,&got)!=0&&got==size;
}

struct SmokeStartupOps {
 void* archive;
 char root[512],mod[129];
 SmokeStartupOps():archive(0){root[0]=0;mod[0]=0;}
 bool fileManagerReady(void* fs){
  u32 table=0,entry=0;unsigned char permit=0;
  return fs&&SmokeSafeRead(fs,&table,4)&&table==0x910950&&
   SmokeSafeRead((unsigned char*)fs+0x6d,&permit,1)&&permit!=0&&
   SmokeSafeRead((void*)(table+0xa4),&entry,4)&&entry==0x699830;
 }
 bool writePath(void* fs,char* dest,unsigned cap){
   EngineString empty,out;(*(Ctor*)0x87f46c)(&empty,"");(*(Ctor*)0x87f46c)(&out,"");
   ((void (__thiscall*)(void*,const EngineString*,EngineString*))0x699830)(fs,&empty,&out);
   bool ok=out.length>0&&out.length<cap&&out.length<=511&&out.capacity>=out.length&&out.capacity<=1048576;
   const char* p=out.capacity<16?out.text:out.data;if(!p)ok=false;
   if(ok){ok=SmokeSafeRead(p,dest,out.length);if(ok){for(u32 i=0;i<out.length;++i)if(!dest[i]){ok=false;break;}if(ok)dest[out.length]=0;}}
   (*(Dtor*)0x87f228)(&out);(*(Dtor*)0x87f228)(&empty);return ok;
 }
 bool exeDirectory(char* dest,unsigned cap){
  typedef u32 (__stdcall* ModulePath)(void*,char*,u32);u32 n=(*(ModulePath*)0x87f134)(0,dest,cap);
  if(!n||n>=cap)return false;while(n&&dest[n-1]!='\\'&&dest[n-1]!='/')--n;
  if(!n)return false;dest[n]=0;for(u32 i=0;i<=n;++i)root[i]=dest[i];return true;
 }
 bool archiveExists(const char* path){
  unsigned short wide[512];u32 n=0;for(;path[n];++n){if(n>=511||(unsigned char)path[n]>=128)return false;wide[n]=(unsigned char)path[n];}wide[n]=0;
  typedef void* (__stdcall* Open)(const unsigned short*,u32,u32,void*,u32,u32,void*);
  archive=(*(Open*)0x87f110)(wide,0x80000000,1,0,3,0x80,0);
  if(archive==(void*)0xffffffffu){archive=0;return false;}return archive!=0;
 }
 bool archiveValid(const char*,const char* selectedMod){
  if(!selectedMod)return false;u32 n=0;for(;n<128&&selectedMod[n];++n)mod[n]=selectedMod[n];mod[n]=0;
  if(!n||selectedMod[n])return false;
  typedef u32 (__stdcall* Size)(void*,u32*);typedef int (__stdcall* Close)(void*);
  u32 size=(*(Size*)0x87f198)(archive,0);bool valid=SmokeOwnedMount::zipValid(archive,size,StartupReadFile,checkSources,this);
  (*(Close*)0x87f15c)(archive);archive=0;return valid;
 }
 struct Attributes {u32 attrs,createLow,createHigh,accessLow,accessHigh,writeLow,writeHigh,sizeHigh,sizeLow;};
 static int sourceStat(void*,const unsigned short* path,SmokeOwnedMount::FileInfo* out){
  typedef void* (__stdcall* Module)(const char*);typedef void* (__stdcall* Proc)(void*,const char*);
  typedef int (__stdcall* Attr)(const unsigned short*,u32,Attributes*);typedef u32 (__stdcall* LastError)();
  static Attr get=0;static LastError error=0;
  if(!get||!error){void* kernel=(*(Module*)0x87f148)("kernel32.dll");if(!kernel)return -1;get=(Attr)(*(Proc*)0x87f14c)(kernel,"GetFileAttributesExW");error=(LastError)(*(Proc*)0x87f14c)(kernel,"GetLastError");}
  if(!get||!error)return -1;Attributes attrs={};if(!get(path,0,&attrs)){u32 code=error();return code==2||code==3?0:-1;}
  if(attrs.attrs&(0x10u|0x400u))return -1;
  out->sizeLow=attrs.sizeLow;out->sizeHigh=attrs.sizeHigh;out->timeLow=attrs.writeLow;out->timeHigh=attrs.writeHigh;return 1;
 }
 static bool checkSources(const unsigned char* data,unsigned size,void* context){
  SmokeStartupOps* self=(SmokeStartupOps*)context;return self&&SmokeOwnedMount::sourceGuard(data,size,self->root,self->mod,sourceStat,0);
 }
 bool markerPresent(void* fs){
   const char expected[]="BF2OE_SMOKE_OVERLAY_V1\n";char bytes[sizeof(expected)]={};
   EngineString name;(*(Ctor*)0x87f46c)(&name,"Objects/BF2OE_Smoke/runtime.marker");
   u32 table=0,open=0;if(!SmokeSafeRead(fs,&table,4)||!SmokeSafeRead((void*)(table+24),&open,4)||!open){(*(Dtor*)0x87f228)(&name);return false;}
   void* file=((void* (__thiscall*)(void*,const EngineString*,u32,u32,u32))open)(fs,&name,2,0,0);
   (*(Dtor*)0x87f228)(&name);if(!file)return false;
   u32 vt=0,read=0,close=0;if(!SmokeSafeRead(file,&vt,4)||!SmokeSafeRead((void*)(vt+16),&read,4)||!SmokeSafeRead((void*)(vt+8),&close,4)||!read||!close)return false;
   u32 n=((u32 (__thiscall*)(void*,void*,u32))read)(file,bytes,sizeof(expected));
   ((void (__thiscall*)(void*))close)(file);
   if(n!=sizeof(expected)-1)return false;for(u32 i=0;i<n;++i)if(bytes[i]!=expected[i])return false;return true;
 }
 bool mount(void* fs,const char* path,const char* prefix){
   EngineString zip,where;(*(Ctor*)0x87f46c)(&zip,path);(*(Ctor*)0x87f46c)(&where,prefix);
   u32 ok=((u32 (__thiscall*)(void*,const EngineString*,const EngineString*,u32))0x69c300)(fs,&zip,&where,1);
   (*(Dtor*)0x87f228)(&where);(*(Dtor*)0x87f228)(&zip);return ok!=0;
 }
};

static void __cdecl SmokeStartupMount(void* fs,u32 mode){
 if(SmokeMountEnabled!=1||!(mode&255))return;
 if(_InterlockedCompareExchange(&SmokeMountBusy,1,0))return;
 ++SmokeMountTelemetry.attempts;SmokeStartupOps ops;
 SmokeOwnedMount::Result result=SmokeOwnedMount::onPermit(ops,SmokeMountState,fs,mode,SmokeMountEnabled);
 SmokeMountTelemetry.lastResult=(u32)result;
 if(result==SmokeOwnedMount::Mounted)++SmokeMountTelemetry.mounted;
 else if(result==SmokeOwnedMount::AlreadyMounted)++SmokeMountTelemetry.already;
 else ++SmokeMountTelemetry.denied;
 SmokeMountBusy=0;
}
