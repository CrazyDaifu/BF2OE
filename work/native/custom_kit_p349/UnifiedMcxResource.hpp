#pragma once
#include "../action_core/WeaponProfileRegistration.h"
// Exact MCX resource service only. Generic lifecycle/mod scripts keep their
// own optional markers. No weapon demo, kit entry or template is injected.
enum UnifiedMcxResourceReason {McxResourceReady=0,McxProfileUnavailable=2,McxNativeBindingFailed=4};
struct UnifiedMcxResourceStats {U matched,missing,loaded,reason;};
extern "C" __declspec(dllexport) UnifiedMcxResourceStats UnifiedMcxResourceDebug={0};
static bool UnifiedMcxResourceGraphPath(const char* path){
 char key[192];U n=0;for(;path[n]&&n<191;n++)key[n]=path[n]=='\\'?'/':path[n];if(path[n])return false;key[n]=0;
 const char* p=key;if(*p=='/')++p;
 const WeaponProfileRegistration& reg=WeaponProfileRegistrations[WeaponProfileIdMcx];
 return reg.adapter==WeaponProfileAdapterMcxPrivate&&(equals(p,reg.graph)||equals(p,reg.graph+8));
}
// Known virtual paths only, resolved by the engine's current mount order.
static int WeaponProfileGraphIndex(const char* path){
 char key[192];U n=0;for(;path[n]&&n<191;n++)key[n]=path[n]=='\\'?'/':path[n];if(path[n])return -1;key[n]=0;
 const char* p=key;if(*p=='/')++p;
 for(U index=0;index<WeaponProfileCount;index++){const char* graph=WeaponProfileRegistrations[index].graph;if(equals(p,graph)||equals(p,graph+8))return (int)index;}return -1;
}
#include "../action_core/WeaponProfilePolicy.h"
static void* WeaponProfileVfs(){
 void* fs=*(void**)0x9ffca8;
 return fs&&field((U)fs,0)==0x910950?fs:0;
}
static void* WeaponProfileOpen(void* fs,const char* path){
 Str name;(*(Ctor*)0x87f46c)(&name,path);
 void* file=((void* (__thiscall*)(void*,Str*,U,U,U))(*(U**)fs)[6])(fs,&name,2,0,0);
 (*(Dtor*)0x87f228)(&name);
 return file;
}
static U WeaponProfileRead(void* file,void* bytes,U count){
 return ((U (__thiscall*)(void*,void*,U))(*(U**)file)[4])(file,bytes,count);
}
static void WeaponProfileClose(void* file){
 ((void (__thiscall*)(void*))(*(U**)file)[2])(file);
}
enum WeaponProfileInputStatus {ProfileNoVfs,ProfileMissing,ProfileMalformed,ProfileParsed};
struct WeaponProfileInput {WeaponProfileInputStatus status;U error,byteOffset,line,column;};
static U WeaponProfileReadBounded(void* file,char* bytes,U capacity){
 U total=0;
 while(total<capacity){
  U got=WeaponProfileRead(file,bytes+total,capacity-total);
  if(got>capacity-total)return capacity;
  if(!got)break;
  total+=got;
 }
 return total;
}
static WeaponProfileInput WeaponProfileReadInput(void* fs,const char* path,WeaponProfile::Profile& profile){
 if(!fs)return {ProfileNoVfs,0,0,0,0};
 void* file=WeaponProfileOpen(fs,path);
 if(!file)return {ProfileMissing,0,0,0,0};
 static char bytes[WeaponProfile::MaxBytes+1];
 U total=WeaponProfileReadBounded(file,bytes,sizeof(bytes));
 WeaponProfileClose(file);
 static WeaponProfile::Parser parser;
 if(!parser.Read(bytes,total,profile))return {ProfileMalformed,parser.error,parser.errorAt,parser.errorLine,parser.errorColumn};
 return {ProfileParsed,0,0,0,0};
}
#include "../action_core/AmmoProfileResource.hpp"
static bool WeaponProfileLoad(U index){
 if(index>=WeaponProfileCount)return false;
 const WeaponProfileRegistration& reg=WeaponProfileRegistrations[index];WeaponProfileRecord& record=WeaponProfiles[index];
 ++::WeaponProfileDebug.reads;::WeaponProfileDebug.index=index;
 void* fs=WeaponProfileVfs();
 // The graph may load before the ordinary script observer sees the firearm.
 WeaponProfileInput input=WeaponProfileReadInput(fs,reg.profile,record.profile);
 if(input.status==ProfileParsed)AmmoProfile::Copy(record.profile.weapon,reg.weapon);
 AmmoProfileConsume(reg.profile,input,record.profile);
 // Consume the declaration before the original loader, whose calls can nest.
 // The engine loads the graph and supplies the active factory; each action
 // checks its actual dependencies in that factory.
 if(input.status==ProfileNoVfs)return ::WeaponProfileReject(index,20);
 if(input.status==ProfileMissing){++::WeaponProfileDebug.missing;return false;}
 if(input.status==ProfileMalformed){
  ::WeaponProfileLocation.stage=1;::WeaponProfileLocation.byteOffset=input.byteOffset;
  ::WeaponProfileLocation.line=input.line;::WeaponProfileLocation.column=input.column;return ::WeaponProfileReject(index,input.error);
 }
 U unsupportedSlot=0;if(!WeaponProfile::Supported(index,record.profile,unsupportedSlot)){::WeaponProfileLocation.stage=2;::WeaponProfileLocation.slot=unsupportedSlot;return ::WeaponProfileReject(index,WeaponProfile::UnsupportedValue);}
 record.status=1;::WeaponProfileDebug.status=1;++::WeaponProfileDebug.accepted;return true;
}

