#include "crawl_loader.cpp"
#include "profile.hpp"
template<class T>static T Field(void* p,u32 off){return *(T*)((unsigned char*)p+off);}
#include "crawl_rig.hpp"
#include "crawl_camera.hpp"
// Read-only callback patched and relocated with the other native bindings.
// Never fall back to a second name cache or a parent-only check.
using CrawlRigLookup=u32 (__cdecl*)(void*,void*);
extern "C" __declspec(dllexport) CrawlRigLookup CrawlRigQuery=0;
static CrawlRig CurrentCrawlRig(void* actor,void* skeleton){
 if(!actor||!skeleton||!CrawlRigQuery||Field<void*>(actor,0x288)!=skeleton||Field<u32>(skeleton,0x14)!=70)
  return CrawlRig::Invalid;
 const u32 shape=CrawlRigQuery(actor,skeleton);
 return shape==1?CrawlRig::Standard:shape==2?CrawlRig::ShortWrist:CrawlRig::Invalid;
}
struct DirectionStats{char magic[8];u32 visits,eligible,redirected,fallback,extraAttempts,extraParsed,extraFailed,cloneCreated,cloneFull,directionMask,lastTrigger,lastContext,lastBundle,lastClone,lastInstance,lastA,lastB,lastAlphaBits,epoch,scopeDenied,lastScopeReason,lastExpectedContext,lastThread,threadDenied,sourcePass,sourceFail;};
extern "C" long __cdecl _InterlockedCompareExchange(long volatile*,long,long);
#pragma intrinsic(_InterlockedCompareExchange)
static long DirectionThread=0;
extern "C" __declspec(dllexport) DirectionStats DirectionTelemetry={{'C','R','D','I','R','0','0','6'}};
static u32 epoch=0;static bool extrasReady=false,extrasAttempted=false;
static u32 extras[4][20];
extern "C" __declspec(dllexport) u32 CrawlMode=1;
#include "slot_policy.hpp"
// runtime ABI is generated and included by crawl_loader.cpp

extern "C" __declspec(dllexport) void SyncCrawlConfig(){
#ifndef P17_FIXTURE
 volatile u32* p=IntegratedCrawlConfig;
 CrawlConfigReady=false;
 if(!p||p[-76]!=0x32434642u||p[-75]!=CrawlExpectedConfigVersion||p[0]>1||p[1]<1||p[1]>2){CrawlEnabled=0;return;}
 for(u32 i=0;i<8;i++)if(p[2+i]>2){CrawlEnabled=0;return;}
 CrawlEnabled=p[0];CrawlMode=p[1];for(u32 i=1;i<=8;i++)CrawlSlotModes[i]=p[1+i];
 CrawlConfigReady=true;
#endif
}

static bool ReplacementReady(void*,void*,void*,u32*); // 1 replacement default; 2 original-animation plane repair
struct ExtraProfile{u32 epoch;bool ready,attempted;u32 records[4][20];};
static ExtraProfile extraProfiles[2];
static u32 EpochAt(u32 p){return p?extraProfiles[p-1].epoch:epoch;}
static bool ReadyAt(u32 p){return p?extraProfiles[p-1].ready:extrasReady;}
static u32 (*RecordsAt(u32 p))[20]{return p?extraProfiles[p-1].records:extras;}

struct ProfileStats{char magic[8];u32 loadedMask,readyMask,lastProfile,lastClip,lastPrimary,lastComponent,lastComponentVtable,lastSkeletonCount;};
extern "C" __declspec(dllexport) ProfileStats ProfileTelemetry={{'C','R','P','F','0','0','1','5'}};
static_assert(sizeof(ProfileStats)==40,"profile telemetry ABI");
// Native list order corrected from user input/selection capture. Resource order is unchanged.
static const u32 NativeClipOrder[4]={3,2,1,0};
static void NoteOriginalAnimation(void* animation,u32 profile){
 
 if(!animation){++DirectionTelemetry.sourceFail;return;}
 if(profile)++extraProfiles[profile-1].epoch;
 else ++epoch;
 ProfileTelemetry.loadedMask|=1u<<profile;DirectionTelemetry.epoch=EpochAt(profile);++DirectionTelemetry.sourcePass;
}
static bool UniversalReady(){return extrasReady||extrasAttempted;}
static bool EnsureExtrasAt(u32 profile){
 if(ReadyAt(profile))return true;
 bool& attempted=profile?extraProfiles[profile-1].attempted:extrasAttempted;attempted=true;
 u32 (*records)[20]=RecordsAt(profile);
 for(u32 i=0;i<4;++i){++DirectionTelemetry.extraAttempts;
  const ClipBinding& clip=ProfileDirections[profile][i];if(*(unsigned char*)records[i]&&Field<u32>(records[i],0x28)==(profile?70u:53u)&&Field<unsigned short>(records[i],0x3c)==60)continue;if(!MountAndVerify(clip)){++DirectionTelemetry.extraFailed;return false;}
  ((void* (__thiscall *)(void*))0x7fcc30)(records[i]);EngineString name;(*(Ctor*)0x87f46c)(&name,clip.privatePath);
  bool ok=((Loader)OriginalLoader)(records[i],&name);(*(Dtor*)0x87f228)(&name);
  if(!ok||!*(unsigned char*)records[i]||Field<u32>(records[i],0x28)!=(profile?70u:53u)||Field<unsigned short>(records[i],0x3c)!=60){++DirectionTelemetry.extraFailed;return false;}
  ++DirectionTelemetry.extraParsed;
 }
 ProfileTelemetry.readyMask|=1u<<profile;if(profile)extraProfiles[profile-1].ready=true;else{extrasReady=true;CrawlStats.parsedMask=1;}return true;
}
struct ClipSource {
 u32 animation, mapping, tracks, format, length, inverseLength, loop, firstBone;
 u32 ids, count, maximum, camera, cameraData;
};
struct Clone {
 u32 originalTrigger,originalBundle,context,epoch,profile;
 ClipSource sourceClips[4];
 u32 sourceTrigger[14],sourceBundle[12],trigger[14],bundle[12],nodes[5][4],bundleVector[1],records[4][20];
 CrawlCamera::Storage camera[4];
 u32 testedParts,movingParts;
 volatile long sourceState; // 0 unpublished, 1 current, 2 reloaded.
 bool ready;
};
static const u32 CloneCapacity=64;
static Clone clones[CloneCapacity];
static volatile long anyCloneSources;
static void Copy(u32* dst,const u32* src,u32 words){volatile u32* d=dst;for(u32 i=0;i<words;++i)d[i]=src[i];}
static bool SameWords(const u32* a,const u32* b,u32 words){for(u32 i=0;i<words;++i)if(a[i]!=b[i])return false;return true;}

static void InvalidateCrawlClip(void* animation){
 if(!anyCloneSources)return;
 // Existing native instances may still hold these records. Only retire cache reuse.
 for(auto& clone:clones){
  if(clone.sourceState!=1)continue;
  for(const auto& clip:clone.sourceClips)if(clip.animation==(u32)animation){
   _InterlockedCompareExchange(&clone.sourceState,2,1);
   break;
  }
 }
}

static bool ReadClipSources(void* bundle, ClipSource (&sources)[4]) {
 const u32 count=Field<u32>(bundle,8);
 if(count!=1&&count!=4)return false;
 auto* head=Field<u32*>(bundle,4);
 if(!head)return false;
 auto* previous=head;
 auto* node=Field<u32*>(head,0);
 for(u32 i=0;i<count;++i){
  if(!node||node==head||Field<u32*>(node,4)!=previous)return false;
  void* animation=Field<void*>(node,12);
  if(!animation||!Field<unsigned char>(animation,0))return false;
  const u32 tracks=Field<u32>(animation,0x28),maximum=Field<u32>(animation,0x34);
  auto* map=Field<const unsigned short*>(animation,0x30);
  auto* ids=Field<const unsigned short*>(animation,0x2c);
  auto* data=Field<const CrawlCamera::Track*>(animation,0x40);
  if(!map||!ids||!data||!tracks||tracks>255||maximum>255)return false;
  const u32 camera=map[0];
  if(camera!=0xffff&&(camera>=tracks||ids[camera]!=0))return false;
  sources[i]={(u32)animation,(u32)map,(u32)data,Field<u32>(animation,0x3c),
              Field<u32>(animation,8),Field<u32>(animation,12),Field<unsigned char>(animation,1),Field<u32>(animation,0x24),
              (u32)ids,tracks,maximum,camera,camera==0xffff?0u:(u32)data[camera].data};
  previous=node;
  node=Field<u32*>(node,0);
 }
 if(node!=head||Field<u32*>(head,4)!=previous)return false;
 if(count==1)for(u32 i=1;i<4;++i)sources[i]=sources[0];
 return true;
}

static Clone* MakeClone(void* trigger,void* bundle,void* context,u32 profile=0){
 ClipSource sources[4];
 if(!ReadClipSources(bundle,sources))return 0;
 const ClipSource& primary=sources[0];
 u32 (*records)[20]=RecordsAt(profile);
 const u32 selectedEpoch=EpochAt(profile);
 for(auto& clone:clones)if(clone.sourceState==1&&clone.originalTrigger==(u32)trigger&&clone.originalBundle==(u32)bundle&&
    clone.context==(u32)context&&clone.epoch==selectedEpoch&&clone.profile==profile&&
    SameWords(clone.sourceTrigger,(u32*)trigger,14)&&SameWords(clone.sourceBundle,(u32*)bundle,12)&&
    SameWords((const u32*)clone.sourceClips,(const u32*)sources,sizeof(sources)/sizeof(u32)))
    return clone.ready?&clone:0;
 Clone* c=0;for(u32 i=0;i<CloneCapacity;++i)if(!clones[i].originalTrigger){c=&clones[i];break;}if(!c){++DirectionTelemetry.cloneFull;return 0;}
 c->originalTrigger=(u32)trigger;c->originalBundle=(u32)bundle;c->context=(u32)context;c->epoch=selectedEpoch;c->profile=profile;
 Copy(c->sourceTrigger,(u32*)trigger,14);Copy(c->sourceBundle,(u32*)bundle,12);
 for(u32 i=0;i<4;++i)c->sourceClips[i]=sources[i];
 _InterlockedCompareExchange(&c->sourceState,1,0);
 if(!anyCloneSources)_InterlockedCompareExchange(&anyCloneSources,1,0);
 Copy(c->trigger,(u32*)trigger,14);Copy(c->bundle,(u32*)bundle,12);
 u32* head=Field<u32*>(bundle,4);u32* first=(u32*)head[0];
 c->nodes[0][0]=(u32)c->nodes[1];c->nodes[0][1]=(u32)c->nodes[4];
 u32 cameras=0;
 for(u32 i=0;i<4;++i){
  Copy(c->nodes[i+1],first,4);
  c->nodes[i+1][0]=(u32)c->nodes[i==3?0:i+2];
  c->nodes[i+1][1]=(u32)c->nodes[i];
  u32* record=c->records[i];
  Copy(record,records[NativeClipOrder[i]],20);
  record[5]=0xbf800000;
  record[2]=primary.length;
  record[3]=primary.inverseLength;
  reinterpret_cast<unsigned char*>(record)[1]=(unsigned char)primary.loop;
  // The original list and the clone share native directional indices.
  if(!CrawlCamera::merge((void*)sources[i].animation,record,c->camera[i],(CrawlCamera::Sample)0x7fcd10))return 0;
  if(record[0x28/4]==CrawlCamera::Tracks)++cameras;
  c->nodes[i+1][3]=(u32)record;
 }
 // The native mixer enumerates A's tracks before sampling B. A split camera
 // bundle must stay native so that changing the direction cannot add identity blends.
 if((cameras&&cameras!=4)||c->sourceState!=1)return 0;
 c->bundle[1]=(u32)c->nodes[0];c->bundle[2]=4;c->bundleVector[0]=(u32)c->bundle;
 c->trigger[2]=(u32)c->bundleVector;c->trigger[3]=(u32)(c->bundleVector+1);c->trigger[4]=(u32)(c->bundleVector+1);
 // Each clone owns duration and cache words; parsed arm-track storage remains process-owned.
 c->ready=true;
 ++DirectionTelemetry.cloneCreated;return c;
}
static bool PreserveMovingParts(Clone& clone,u32 parts);
static inline bool ScopedRig(void* actor,void* weapon,void* context,u32* parts=nullptr){
 DirectionTelemetry.lastScopeReason=6;
 if(CurrentCrawlRig(actor,Field<void*>(actor,0x288))!=CrawlRig::Standard)return false;
 DirectionTelemetry.lastScopeReason=7;
 if(!ReplacementReady(actor,weapon,context,parts))return false;
 DirectionTelemetry.lastScopeReason=0;return true;
}
static inline void* LocalActor(){void* m=*(void**)0xa08f60;if(!m)return 0;void* p=((void*(__thiscall*)(void*))(*(u32**)m)[12])(m);if(!p)return 0;
 if(!((bool(__thiscall*)(void*))(*(u32**)p)[0x184/4])(p)||!((bool(__thiscall*)(void*))(*(u32**)p)[0x68/4])(p))return 0;
 return ((void*(__thiscall*)(void*))(*(u32**)p)[0x44/4])(p);}
#ifdef P17_FIXTURE
static void* FixtureContext=0;
static u32 FixtureThread=1;
static u32 ThreadId(){return FixtureThread;}
static bool Scoped(void* context,u32*){return CrawlEnabled&&CrawlMode==1&&context==FixtureContext;}
#else
static u32 ThreadId(){return (*(u32 (__stdcall **)())0x87f104)();}
static bool Scoped(void* context,u32* parts){DirectionTelemetry.lastScopeReason=1;void* actor=LocalActor();if(!actor||Field<u32>(actor,0x2b8)!=0)return false;
 DirectionTelemetry.lastScopeReason=2;if(Field<u32>(actor,0x230)!=2)return false;
 void* control=(unsigned char*)actor+0x154;void* weapon=((void*(__thiscall*)(void*,u32))(*(u32**)control)[0x74/4])(control,0);
 DirectionTelemetry.lastScopeReason=3;if(!weapon||Field<u32>(weapon,0)!=0x8ed768||!Field<void*>(weapon,0x14))return false;
 DirectionTelemetry.lastScopeReason=4;void* component=Field<void*>(weapon,0x1a4);if(!component)return false;
 
 DirectionTelemetry.lastExpectedContext=(u32)Field<void*>(component,4);DirectionTelemetry.lastScopeReason=5;if(Field<void*>(component,4)!=context)return false;
 return ScopedRig(actor,weapon,context,parts);}
#endif
#ifndef MOVE_CONTINUATION
#define MOVE_CONTINUATION 07FF497h
#endif
extern "C" __declspec(naked) u32 OriginalMovement(){__asm{
 push ebp
 mov ebp,esp
 push ecx
 mov eax,[ecx+8]
 push MOVE_CONTINUATION
 ret
}}
typedef u32 (__thiscall *Move)(void*,void*);
extern "C" __declspec(dllexport) u32 __fastcall MovementDispatch(void* trigger,void*,void* context){
 SyncCrawlConfig();
 ++DirectionTelemetry.visits;
 DirectionTelemetry.lastTrigger=(u32)trigger;DirectionTelemetry.lastContext=(u32)context;
 if(!CrawlConfigReady||!extrasReady||!trigger||!context||Field<u32>(trigger,0)!=0x941468)return ((Move)OriginalMovement)(trigger,context);
 u32* begin=Field<u32*>(trigger,8);if(!begin||Field<u32*>(trigger,12)!=begin+1)return ((Move)OriginalMovement)(trigger,context);
 void* bundle=(void*)begin[0];if(!bundle||(Field<u32>(bundle,8)!=1&&Field<u32>(bundle,8)!=4))return ((Move)OriginalMovement)(trigger,context);
 u32* head=Field<u32*>(bundle,4);if(!head||!head[0]||head[0]==(u32)head)return ((Move)OriginalMovement)(trigger,context);
 u32 profile=0;void* originalClip=Field<void*>((void*)head[0],12);ProfileTelemetry.lastClip=(u32)originalClip;
 if(!originalClip)return ((Move)OriginalMovement)(trigger,context);
 ProfileTelemetry.lastProfile=profile;ProfileTelemetry.lastPrimary=(u32)originalClip;
 u32 parts=0;
 if(!Scoped(context,&parts)){++DirectionTelemetry.scopeDenied;return ((Move)OriginalMovement)(trigger,context);}
 ++DirectionTelemetry.eligible;u32 tid=ThreadId();DirectionTelemetry.lastThread=tid;long previous=_InterlockedCompareExchange(&DirectionThread,(long)tid,0);
 if(previous&&previous!=(long)tid){++DirectionTelemetry.threadDenied;return ((Move)OriginalMovement)(trigger,context);}
 Clone* c=MakeClone(trigger,bundle,context,profile);if(!c||PreserveMovingParts(*c,parts)){++DirectionTelemetry.fallback;return ((Move)OriginalMovement)(trigger,context);}
 ++DirectionTelemetry.redirected;DirectionTelemetry.lastTrigger=(u32)trigger;DirectionTelemetry.lastContext=(u32)context;DirectionTelemetry.lastBundle=(u32)bundle;DirectionTelemetry.lastClone=(u32)c->bundle;
 for(u32 i=0;i<4;++i)c->records[i][5]=0xbf800000;
 u32 result=((Move)OriginalMovement)(c->trigger,context);
 u32* sentinel=Field<u32*>(context,0x60);if(sentinel){u32* node=(u32*)sentinel[0];for(u32 i=0;node&&node!=sentinel&&i<1024;++i,node=(u32*)node[0]){
  void* instance=(void*)node[2];if(instance&&Field<void*>(instance,8)==c->bundle){u32 a=Field<u32>(instance,0x44),b=Field<u32>(instance,0x48),alpha=Field<u32>(instance,0x40);
   DirectionTelemetry.lastInstance=(u32)instance;DirectionTelemetry.lastA=a;DirectionTelemetry.lastB=b;DirectionTelemetry.lastAlphaBits=alpha;
   if(a<4&&alpha>0x3a83126fu)DirectionTelemetry.directionMask|=1u<<a;if(b<4&&alpha<0x3f7fbe77u)DirectionTelemetry.directionMask|=1u<<b;break;
  }
 }}return result;
}

#include "plane_runtime.hpp"
