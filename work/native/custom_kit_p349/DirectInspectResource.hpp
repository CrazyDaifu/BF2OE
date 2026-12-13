#pragma once
#include "../action_core/DirectBafValidation.h"

// BundleManager owns the Bundle. Its destructor calls the release wrapper
// below for the single, privately decoded clip. Stock clips are never edited.
struct DirectInspectResource {
 void *manager,*bundle,*clip;
 U slot;
 char source[AmmoProfile::PathBytes],path[288];
};
static DirectInspectResource directInspectResources[AmmoProfile::Limit*WeaponProfile::InspectCount];
static U directInspectCount=0;
static U nextDirectInspectName=0;

static void* DirectInspectAllocate(U size){return ::engine<void* (__cdecl*)(U)>(0x402cd0)(size);}
static void DirectInspectFree(void* p){if(p)::engine<void (__cdecl*)(void*)>(0x402d10)(p);}
static void DirectInspectDestroyClip(void* p){
 ::engine<void (__thiscall*)(void*)>(0x7fcce0)(p);
 DirectInspectFree(p);
}
extern "C" __declspec(dllexport) int __fastcall DirectInspectReleaseHook(void*,void*,void* clip){
 if(!clip)return 0;
 for(U i=0;i<directInspectCount;++i)if(directInspectResources[i].clip==clip){
  --directInspectCount;
  if(i!=directInspectCount)directInspectResources[i]=directInspectResources[directInspectCount];
  DirectInspectDestroyClip(clip);
  break;
 }
 return 0; // The stock AnimationManager::release body returns zero.
}

static bool DirectInspectPath(const char* source,const char* name,char (&path)[288]){
 const char* p=source;
 if(!p||!AmmoProfile::TakePrefix(p,AmmoProfile::HandheldRoot)||!WeaponProfile::InspectBafName(name))return false;
 unsigned directory=0;
 while(directory<95&&AmmoProfile::DirectoryChar(p[directory]))++directory;
 if(!directory||!AmmoProfile::Slash(p[directory]))return false;
 const char* tail=p+directory;
 if(!AmmoProfile::TakePrefix(tail,AmmoProfile::ProfileDirectory)||!*tail)return false;
 unsigned n=AmmoProfile::WriteHandheldDirectory(path,p,directory);
 for(const char* s="/Animations/1p/";*s;++s)path[n++]=*s;
 while(*name&&n+1<sizeof(path))path[n++]=*name++;
 path[n]=0;
 return !*name;
}

static bool DirectInspectValidate(const char* path,DirectBafInfo& info){
 void* fs=WeaponProfileVfs();
 void* file=fs?WeaponProfileOpen(fs,path):0;
 if(!file)return false; // The native BAF loader aborts on an absent file.
 const U capacity=4*1024*1024+1;
 char* bytes=(char*)DirectInspectAllocate(capacity);
 if(!bytes){WeaponProfileClose(file);return false;}
 U length=WeaponProfileReadBounded(file,bytes,capacity);
 WeaponProfileClose(file);
 bool ok=length<capacity&&DirectBafValidate((const B*)bytes,length,info)&&
         info.tracks<=70&&info.maximumBone<70;
 DirectInspectFree(bytes);
 return ok;
}

static void DirectInspectName(char (&name)[36]){
 const char prefix[]="__bf2oe_direct_inspect_";
 for(U i=0;i<sizeof(prefix)-1;++i)name[i]=prefix[i];
 const U sequence=++nextDirectInspectName;
 for(U i=0;i<8;++i)name[sizeof(prefix)-1+i]="0123456789abcdef"[(sequence>>((7-i)*4))&15];
 name[sizeof(prefix)-1+8]=0;
}

static void* DirectInspectLoad(void* factory,const char* source,U slot,const char* name){
 char path[288];
 if(!factory||!DirectInspectPath(source,name,path))return 0;
 void* manager=::field<void*>(factory,8);
 if(!manager)return 0;
 for(U i=0;i<directInspectCount;++i){
  const auto& item=directInspectResources[i];
  if(item.manager==manager&&item.slot==slot&&AmmoProfile::Same(item.source,source)&&AmmoProfile::Same(item.path,path))
   return item.bundle;
 }
 if(directInspectCount==sizeof(directInspectResources)/sizeof(directInspectResources[0]))return 0;
 DirectBafInfo info;
 if(!DirectInspectValidate(path,info))return 0;
 void* clip=DirectInspectAllocate(0x50);
 if(!clip)return 0;
 ::engine<void (__thiscall*)(void*)>(0x7fcc30)(clip);
 Str file;
 (*::engine<Ctor*>(0x87f46c))(&file,path);
 bool loaded=::engine<bool (__thiscall*)(void*,const Str*)>(0x7fd1f0)(clip,&file);
 (*::engine<Dtor*>(0x87f228))(&file);
 if(!loaded||!::WeaponFireAsset(clip)||::field<unsigned short>(clip,0x3c)!=info.frames||
    !(::field<float>(clip,8)>0&&::field<float>(clip,8)<=60)){
  DirectInspectDestroyClip(clip);
  return 0;
 }
 ((B*)clip)[1]=0; // Native clips default to looping. This clip is private.

 char bundleName[36];
 DirectInspectName(bundleName);
 Str nativeName;
 (*::engine<Ctor*>(0x87f46c))(&nativeName,bundleName);
 void* previous=::field<void*>(manager,0xc);
 void* bundle=::engine<void* (__thiscall*)(void*,const Str*)>(0x7fb290)(manager,&nativeName);
 *(void**)((B*)manager+0xc)=previous; // Leave the native editor cursor alone.
 (*::engine<Dtor*>(0x87f228))(&nativeName);
 if(!bundle){DirectInspectDestroyClip(clip);return 0;}

 // Same native list insertion as Bundle::addAnimation, with an owned clip
 // instead of looking up and changing the globally cached copy by pathname.
 void* head=::field<void*>(bundle,4);
 struct AnimationEntry {float start;void* animation;} value={0.0f,clip};
 void* node=::engine<void* (__thiscall*)(void*,void*,void*,const AnimationEntry*)>(0x7f9d90)(bundle,head,head,&value);
 if(!node){DirectInspectDestroyClip(clip);return 0;}
 ::engine<void (__thiscall*)(void*,U)>(0x818ff0)(bundle,1);
 ((void**)head)[0]=node;
 ((void**)head)[1]=node;
 ((B*)bundle)[0x2b]=0;
 ((B*)bundle)[0x2e]=0;
 ::engine<void (__thiscall*)(void*)>(0x7fa070)(bundle);
 auto& entry=directInspectResources[directInspectCount++];
 entry.manager=manager;entry.bundle=bundle;entry.clip=clip;entry.slot=slot;
 AmmoProfile::Copy(entry.source,source);
 AmmoProfile::Copy(entry.path,path);
 return bundle;
}
