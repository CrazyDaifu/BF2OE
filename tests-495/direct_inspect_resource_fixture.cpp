#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>
#include "AmmoProfilePolicy.h"
#include "DirectBafValidation.h"

namespace {
using U = unsigned;
using B = unsigned char;
using Bytes = std::vector<B>;
using NativeStub = void(*)();

template<class T> T& field(void* object,U offset){
 return *reinterpret_cast<T*>(static_cast<B*>(object)+offset);
}
template<class T> T engine(U address);

struct Counters {
 U open,read,close,load,ctor,dtor,stringCtor,stringDtor,create,insert,mark,init;
};
static Counters counts{};
static std::map<std::string,Bytes> files;
static std::set<void*> allocations;
static std::set<void*> clips;
static std::vector<void*> bundles;
static std::map<void*,std::string> names;
static bool vfsPresent=true,failLoad=false,failCreate=false,failInsert=false,invalidLoaded=false;
static bool mockFault=false;
static std::string lastOpened,lastLoaded;

static void* __cdecl MockAllocate(U bytes){
 void* result=std::calloc(1,bytes);
 if(result)allocations.insert(result);
 return result;
}
static void __cdecl MockFree(void* address){
 if(allocations.erase(address))std::free(address);
 else mockFault=true;
}
static void __fastcall MockClipCtor(void* address,void*){
 ++counts.ctor;
 clips.insert(address);
 field<B>(address,1)=1;
}
static void __fastcall MockClipDtor(void* address,void*){
 ++counts.dtor;
 if(!clips.erase(address))mockFault=true;
}
static bool WeaponFireAsset(void* address){
 return clips.count(address)&&field<B>(address,0)&&!invalidLoaded;
}
}

namespace MockEnvironment {
struct Str {U proxy;union{char text[16];const char* data;};U length,capacity;};
using Ctor = void (__thiscall*)(Str*,const char*);
using Dtor = void (__thiscall*)(Str*);
static_assert(sizeof(Str)==28,"fixture follows the native x86 string layout");

static const char* StringData(const Str* text){
 return text->capacity<16?text->text:text->data;
}
static void __fastcall MockStringCtor(Str* text,void*,const char* value){
 ++counts.stringCtor;
 const U length=static_cast<U>(std::strlen(value));
 text->length=length;
 text->capacity=length<16?15:length;
 if(length<16)std::memcpy(text->text,value,length+1);
 else text->data=value;
}
static void __fastcall MockStringDtor(Str*,void*){++counts.stringDtor;}
static Ctor stringCtor=reinterpret_cast<Ctor>(MockStringCtor);
static Dtor stringDtor=reinterpret_cast<Dtor>(MockStringDtor);

static bool __fastcall MockLoadClip(void* address,void*,const Str* path){
 ++counts.load;
 lastLoaded=StringData(path);
 const auto found=files.find(lastLoaded);
 DirectBafInfo info{};
 if(found==files.end()||!DirectBafValidate(found->second.data(),static_cast<U>(found->second.size()),info)){
  mockFault=true;return false;
 }
 if(failLoad)return false;
 field<B>(address,0)=1;
 field<float>(address,8)=float(info.frames)/24.0f;
 field<unsigned short>(address,0x3c)=static_cast<unsigned short>(info.frames);
 return true;
}

static void* WeaponProfileVfs(){return vfsPresent?&files:nullptr;}
static void* WeaponProfileOpen(void* fs,const char* path){
 ++counts.open;
 lastOpened=path;
 if(fs!=&files){mockFault=true;return nullptr;}
 const auto found=files.find(path);
 return found==files.end()?nullptr:&found->second;
}
static U WeaponProfileReadBounded(void* file,char* bytes,U capacity){
 ++counts.read;
 auto* contents=static_cast<Bytes*>(file);
 const U length=static_cast<U>(contents->size());
 if(length>=capacity)return capacity;
 std::memcpy(bytes,contents->data(),length);
 return length;
}
static void WeaponProfileClose(void*){++counts.close;}
}

namespace {
using MockEnvironment::Str;

static void* __fastcall MockCreateBundle(void* manager,void*,const Str* name){
 ++counts.create;
 if(failCreate){
  field<void*>(manager,0xc)=nullptr; // Failure may still change the active cursor.
  return nullptr;
 }
 void* bundle=std::calloc(1,0x30);
 void* head=std::calloc(1,16);
 bundles.push_back(bundle);
 names[bundle]=MockEnvironment::StringData(name);
 field<void*>(bundle,4)=head;
 field<void*>(head,0)=head;
 field<void*>(head,4)=head;
 field<B>(bundle,0x2b)=1;
 field<B>(bundle,0x2e)=1;
 field<void*>(manager,0xc)=bundle;
 return bundle;
}
struct NativeAnimationEntry {float start;void* animation;};
static void* __fastcall MockCreateNode(void* bundle,void*,void* next,void* previous,const NativeAnimationEntry* entry){
 ++counts.insert;
 if(failInsert)return nullptr;
 if(next!=previous||next!=field<void*>(bundle,4)||!clips.count(entry->animation)){
  mockFault=true;return nullptr;
 }
 void* node=std::calloc(1,16);
 field<void*>(node,0)=next;
 field<void*>(node,4)=previous;
 field<float>(node,8)=entry->start;
 field<void*>(node,12)=entry->animation;
 return node;
}
static void __fastcall MockIncrement(void* bundle,void*,U count){
 ++counts.mark;
 field<U>(bundle,8)+=count;
}
static void __fastcall MockInitBundle(void* bundle,void*){
 ++counts.init;
 void* head=field<void*>(bundle,4);
 void* node=field<void*>(head,0);
 // Both links and the list count must already be committed when init runs.
 if(node==head||field<void*>(node,0)!=head||field<void*>(node,4)!=head||
    field<void*>(head,4)!=node||field<U>(bundle,8)!=1||
    field<B>(bundle,0x2b)||field<B>(bundle,0x2e)){
  mockFault=true;return;
 }
 field<float>(bundle,0x1c)=field<float>(field<void*>(node,12),8);
}

template<class T> T engine(U address){
 NativeStub result=nullptr;
 switch(address){
  case 0x402cd0:result=reinterpret_cast<NativeStub>(MockAllocate);break;
  case 0x402d10:result=reinterpret_cast<NativeStub>(MockFree);break;
  case 0x7fcc30:result=reinterpret_cast<NativeStub>(MockClipCtor);break;
  case 0x7fcce0:result=reinterpret_cast<NativeStub>(MockClipDtor);break;
  case 0x87f46c:return reinterpret_cast<T>(&MockEnvironment::stringCtor);
  case 0x87f228:return reinterpret_cast<T>(&MockEnvironment::stringDtor);
  case 0x7fd1f0:result=reinterpret_cast<NativeStub>(MockEnvironment::MockLoadClip);break;
  case 0x7fb290:result=reinterpret_cast<NativeStub>(MockCreateBundle);break;
  case 0x7f9d90:result=reinterpret_cast<NativeStub>(MockCreateNode);break;
  case 0x818ff0:result=reinterpret_cast<NativeStub>(MockIncrement);break;
  case 0x7fa070:result=reinterpret_cast<NativeStub>(MockInitBundle);break;
  default:ExitProcess(3);
 }
 return reinterpret_cast<T>(result);
}
}

namespace MockEnvironment {
#include "DirectInspectResource.hpp"
}

namespace {
struct Checks {
 U count=0;
 const char* failure=nullptr;
 void Verify(bool result,const char* label){if(result)++count;else if(!failure)failure=label;}
};
static void Append(Bytes& bytes,U value,U width){
 for(U i=0;i<width;++i)bytes.push_back(static_cast<B>(value>>(8*i)));
}
static Bytes MakeBaf(U bone){
 Bytes bytes;
 Append(bytes,4,4);
 Append(bytes,1,2);
 Append(bytes,bone,2);
 Append(bytes,24,4);
 Append(bytes,14,1);
 Append(bytes,14,2);
 for(U channel=0;channel<7;++channel){
  Append(bytes,2,2);
  Append(bytes,0x0298,2);
  Append(bytes,0,2);
 }
 return bytes;
}
static void* BundleClip(void* bundle){
 if(!bundle||field<U>(bundle,8)!=1)return nullptr;
 void* head=field<void*>(bundle,4);
 void* node=field<void*>(head,0);
 return node==head?nullptr:field<void*>(node,12);
}
static void DestroyBundles(){
 for(void* bundle:bundles){
  void* head=field<void*>(bundle,4);
  void* node=field<void*>(head,0);
  if(node!=head){
   MockEnvironment::DirectInspectReleaseHook(nullptr,nullptr,field<void*>(node,12));
   std::free(node);
  }
  std::free(head);
  std::free(bundle);
 }
 bundles.clear();
}
}

extern "C" void CALLBACK Run(HWND,HINSTANCE,LPSTR,int){
 using MockEnvironment::DirectInspectLoad;
 using MockEnvironment::DirectInspectReleaseHook;
 Checks checks;
 B factory[16]{},secondFactory[16]{},manager[20]{},secondManager[20]{};
 field<void*>(factory,8)=manager;
 field<void*>(secondFactory,8)=secondManager;
 B stockAnimation[0x50],before[0x50];
 std::memset(stockAnimation,0x53,sizeof(stockAnimation));
 std::memcpy(before,stockAnimation,sizeof(before));
 void* cursor=stockAnimation;
 field<void*>(manager,0xc)=cursor;
 field<void*>(secondManager,0xc)=cursor;
 const char source[]="Objects/Weapons/Handheld/fixture/BF2OE/first.ini";
 const char otherSource[]="Objects/Weapons/Handheld/fixture/BF2OE/second.ini";
 const char file[]="coyote/Inspect.baf";
 const char mounted[]="Objects/Weapons/Handheld/fixture/Animations/1p/coyote/Inspect.baf";

 checks.Verify(!DirectInspectLoad(factory,source,0,file)&&counts.open==1&&counts.load==0&&counts.close==0,
               "missing BAF never invokes the fatal native loader");
 files[mounted]={4,0,0,0};
 checks.Verify(!DirectInspectLoad(factory,source,0,file)&&counts.load==0&&counts.close==1&&allocations.empty(),
               "malformed BAF never invokes native load and frees read buffer");
 files[mounted]=MakeBaf(70);
 checks.Verify(!DirectInspectLoad(factory,source,0,file)&&counts.load==0&&allocations.empty(),
               "out of range weapon bone never invokes native load");
 files[mounted]=MakeBaf(62);
 vfsPresent=false;
 checks.Verify(!DirectInspectLoad(factory,source,0,file)&&counts.open==3&&counts.load==0,
               "missing VFS is rejected");
 vfsPresent=true;
 checks.Verify(!DirectInspectLoad(factory,source,0,"inspect.inc")&&
               !DirectInspectLoad(factory,"Objects/Vehicles/fixture/BF2OE/first.ini",0,file)&&counts.open==3,
               "only handheld profile and BAF reference are accepted");

 void* first=DirectInspectLoad(factory,source,0,file);
 void* clip=BundleClip(first);
 checks.Verify(first&&clip&&counts.load==1&&counts.create==1&&counts.init==1,"native singleton registration");
 checks.Verify(lastOpened==mounted&&lastLoaded==mounted,"VFS path uses same-profile weapon and 1P subfolder");
 checks.Verify(field<void*>(manager,0xc)==cursor,"native BundleManager cursor is restored");
 if(first&&clip){
  checks.Verify(!field<B>(clip,1)&&!field<B>(first,0x2b)&&!field<B>(first,0x2e)&&
                field<float>(first,0x1c)==1.0f&&clips.count(clip),"non-looping private clip and native duration");
  checks.Verify(field<float>(field<void*>(field<void*>(first,4),0),8)==0.0f,
                "zero start time of the native singleton animation entry");
 }
 checks.Verify(DirectInspectLoad(factory,source,0,file)==first&&counts.load==1&&counts.open==4,
               "same source and slot reuse the same Bundle without VFS or native load");
 checks.Verify(DirectInspectLoad(factory,"objects/weapons/handheld/FIXTURE/bf2oe/FIRST.ini",0,"COYOTE/inspect.BAF")==first&&
               counts.load==1&&counts.open==4,"VFS case aliases share the same cached Bundle");
 void* otherSlot=DirectInspectLoad(factory,source,1,file);
 void* otherProfile=DirectInspectLoad(factory,otherSource,0,file);
 void* otherFactory=DirectInspectLoad(secondFactory,source,0,file);
 checks.Verify(otherSlot&&otherProfile&&otherFactory&&otherSlot!=first&&otherProfile!=first&&otherFactory!=first&&
               otherSlot!=otherProfile&&counts.load==4,"source, slot and factory each partition cache");
 checks.Verify(BundleClip(first)!=BundleClip(otherSlot)&&BundleClip(first)!=BundleClip(otherProfile)&&
               BundleClip(first)!=BundleClip(otherFactory)&&names.size()==4,"native clips and Bundle names are private");
 checks.Verify(field<void*>(secondManager,0xc)==cursor,"second factory retains its active cursor");

 failLoad=true;
 checks.Verify(!DirectInspectLoad(factory,source,5,file)&&clips.size()==4&&allocations.size()==4&&counts.dtor==1,
               "failure from native load destroys the private entry before registration");
 failLoad=false;
 invalidLoaded=true;
 checks.Verify(!DirectInspectLoad(factory,source,5,file)&&clips.size()==4&&counts.dtor==2,
               "loaded clip rejection destroys the private entry before registration");
 invalidLoaded=false;
 failCreate=true;
 checks.Verify(!DirectInspectLoad(factory,source,5,file)&&field<void*>(manager,0xc)==cursor&&
               clips.size()==4&&counts.dtor==3,"failed Bundle creation restores active cursor and clip lifetime");
 failCreate=false;
 failInsert=true;
 checks.Verify(!DirectInspectLoad(factory,source,5,file)&&field<void*>(manager,0xc)==cursor&&
               clips.size()==4&&counts.dtor==4,"failed list insertion frees clip and preserves cursor");
 failInsert=false;

 checks.Verify(DirectInspectReleaseHook(nullptr,nullptr,stockAnimation)==0&&counts.dtor==4&&
               !std::memcmp(stockAnimation,before,sizeof(before)),"stock release and clip bytes remain untouched");
 if(first&&clip){
  void* head=field<void*>(first,4);
  void* node=field<void*>(head,0);
  checks.Verify(DirectInspectReleaseHook(nullptr,nullptr,clip)==0&&counts.dtor==5&&
                clips.size()==3,"native Bundle release destroys its exact private clip");
  checks.Verify(DirectInspectReleaseHook(nullptr,nullptr,clip)==0&&counts.dtor==5,
                "repeated release cannot destroy the private clip twice");
  // Bundle destructor frees list nodes immediately after the release call.
  std::free(node);
  field<void*>(head,0)=head;
  field<void*>(head,4)=head;
  field<U>(first,8)=0;
  void* reloaded=DirectInspectLoad(factory,source,0,file);
  checks.Verify(reloaded&&reloaded!=first&&BundleClip(reloaded)&&counts.load==9,
                "release invalidates cache and the next load creates a fresh Bundle");
  files["Objects/Weapons/Handheld/fixture/Animations/1p/Other.baf"]=MakeBaf(62);
  void* changed=DirectInspectLoad(factory,source,0,"Other.baf");
  checks.Verify(changed&&changed!=reloaded&&counts.load==10,
                "changing the reference in a source slot registers the new clip");
 }
 DestroyBundles();
 checks.Verify(clips.empty()&&allocations.empty()&&!mockFault&&counts.ctor==counts.dtor&&
               counts.stringCtor==counts.stringDtor,"all privately allocated native objects are recovered");
 checks.Verify(!std::memcmp(stockAnimation,before,sizeof(before)),"stock clip still bit-identical");

 FILE* report=std::fopen("direct-inspect-resource-fixture.txt","wb");
 if(!report)ExitProcess(2);
 std::fprintf(report,"%u\n%s\n",checks.count,checks.failure?checks.failure:"");
 std::fclose(report);
 if(checks.failure)ExitProcess(1);
}
