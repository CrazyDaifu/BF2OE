#include "bridge.cpp"
#include "resource_bindings.hpp"
static bool PackIdentityMatches(const unsigned char* bytes,uint32_t size){if(!bytes||size!=sizeof(PackExpectedIdentity))return false;for(uint32_t i=0;i<size;++i)if(bytes[i]!=PackExpectedIdentity[i])return false;return true;}
#include "drop_config.hpp"
struct Telemetry {char magic[8];uint32_t matches,particle,result;BridgeLedger bridge;};
extern "C" Telemetry BridgeTelemetry={{'W','F','C','F','G','0','0','1'},0,0,0,{0,0,0,0}};
typedef void (__thiscall *StringCtor)(EngineString*,const char*);
typedef void (__thiscall *StringDtor)(EngineString*);
struct FallbackStats {char magic[8];uint32_t own,fallback,unavailable,lastChild;};
extern "C" FallbackStats FallbackTelemetry={{'W','F','M','4','F','0','0','1'},0,0,0,0};

extern "C" int _fltused=0;
typedef void (__thiscall *Ref)(void*);
typedef bool (__thiscall *SetComponent)(void*,uint32_t,void*);
static void Release(void* p){if(p)((Ref)(*(uint32_t**)p)[2])(p);}
static void Retain(void* p){if(p)((Ref)(*(uint32_t**)p)[0])(p);}
static bool Set(void* root,uint32_t iid,void* component){return ((SetComponent)(*(uint32_t**)root)[21])(root,iid,component);}
struct PortableStats {char magic[8];uint32_t modFallback,staticOnly,swapArmed,templateBorrowed,blockedPhysics;};
extern "C" PortableStats PortableTelemetry={{'W','F','P','O','R','0','0','1'},0,0,0,0,0};
struct BootstrapStats {char magic[8];uint32_t attempts,created,existing,failed,earlyPrepared,earlyFailed,poseSaved,noTemplate,unsafeCollision,skipKit,skipSelection,skipWeapon,skipRender,skipGeometry,lastStage,lastActor,lastKit,lastWeapon,lastPrivate;};
extern "C" BootstrapStats BootstrapTelemetry={{'W','F','B','O','O','0','0','1'},0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
struct Slot {uint32_t actor,kit;void* render;void* collision;uint32_t armed,patched;void* particle;void* oldRender;uint32_t hidden,timed,expiryRequested,physicsDurationMs,modelDurationMs,originalRenderMissing,endPoseReady;uint32_t endPose[16];volatile uint32_t clockValid;volatile double startClock;uint32_t physicsStarted;uint32_t lethalArmor;};
static_assert(sizeof(Slot)==144,"R34 diagnostic slot stride");
extern "C" {__declspec(dllexport) Slot RealEquipmentDropSlots[256]={};}
// Root owns the short receive scope and exact outgoing Kit identity. This
// optional bridge suppresses only its enhanced drop, not normal death/pickup.
extern "C" {__declspec(dllexport) uint32_t TravelerSuppressDropCallback=0;}
extern "C" {__declspec(dllexport) uint32_t CustomKitDestructCallback=0;}
static bool SuppressTravelerDrop(uint32_t actor,uint32_t kit){
 typedef uint32_t (__cdecl *Suppress)(uint32_t,uint32_t);
 return TravelerSuppressDropCallback&&((Suppress)TravelerSuppressDropCallback)(actor,kit)!=0;
}
#define slots RealEquipmentDropSlots
#include "natural_motion.hpp"
struct RecoveryStats {char magic[8];uint32_t attempts,prepared,failed,nativePoseHandoff;};
extern "C" {__declspec(dllexport) RecoveryStats RecoveryTelemetry={{'W','F','R','E','C','0','0','1'}};}

struct RouteStats {char magic[8];uint32_t groundVisits,matched,untracked,actorMismatch,sourceIndexValid,lastActor,lastKit,lastSlotActor,lastSelected,lastActorVptr,lastKitVptr,lastParent;};
extern "C" {__declspec(dllexport) RouteStats RouteTelemetry={{'W','F','R','T','E','0','0','1'}};}
static void RecordGroundRoute(uint32_t actor,uint32_t kit,Slot* slot){
 ++RouteTelemetry.groundVisits;if(slot&&slot->actor==actor){++RouteTelemetry.matched;return;}
 if(slot)++RouteTelemetry.actorMismatch;else ++RouteTelemetry.untracked;
 RouteTelemetry.lastActor=actor;RouteTelemetry.lastKit=kit;RouteTelemetry.lastSlotActor=slot?slot->actor:0;
 RouteTelemetry.lastActorVptr=actor?*(uint32_t*)actor:0;RouteTelemetry.lastKitVptr=kit?*(uint32_t*)kit:0;
 RouteTelemetry.lastSelected=actor&&*(uint32_t*)actor==0x8E80F8?*(uint32_t*)(actor+0x1E0):0xFFFFFFFF;
 RouteTelemetry.lastParent=kit&&*(uint32_t*)kit==0x8E5FB0?*(uint32_t*)(kit+0x28):0;
 if(RouteTelemetry.lastSelected<=63)++RouteTelemetry.sourceIndexValid;
}

struct Stats {char magic[8];uint32_t lethal,dropBegin,prepared,missingOwn,unsupported,capacity,applied,failed,rollback,received,restored,restoreFailed,lastKit,lastWeapon,lastRender,lastCollision;};
extern "C" Stats KitSwapTelemetry={{'W','F','K','S','W','0','0','1'},0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
static Slot* ActorSlot(uint32_t actor,bool create=false){for(uint32_t i=0;i<256;++i)if(slots[i].actor==actor&&!slots[i].patched&&(!create||!slots[i].timed))return &slots[i];if(!create)return 0;for(uint32_t i=0;i<256;++i)if(!slots[i].actor){slots[i].physicsStarted=0;slots[i].lethalArmor=0;slots[i].actor=actor;return &slots[i];}return 0;}
static bool HasMesh(void* child){
 if(!child || *(uint32_t*)child!=0x919758)return false;
 unsigned char* p=(unsigned char*)child;if(p[0x60]!=1)return false;
 uint32_t begin=*(uint32_t*)(p+8),end=*(uint32_t*)(p+12);if(!begin||end<=begin||end-begin>36*64||(end-begin)%36||*(uint32_t*)(p+16)<end)return false;
 for(uint32_t a=begin;a<end;a+=36){uint32_t pb=*(uint32_t*)(a+4),pe=*(uint32_t*)(a+8);if(!pb||pe<=pb||pe-pb>4*64||(pe-pb)%4||*(uint32_t*)(a+12)<pe)continue;for(uint32_t q=pb;q<pe;q+=4)if(*(uint32_t*)q)return true;}
 return false;
}
static bool HasPhysicsMesh(void* child,uint32_t lod=0){
 if(!HasMesh(child))return false;unsigned char* p=(unsigned char*)child;uint32_t begin=*(uint32_t*)(p+8),end=*(uint32_t*)(p+12);if(lod>=(end-begin)/36)return false;
 uint32_t* record=(uint32_t*)(begin+lod*36);uint32_t pb=record[1],pe=record[2],selector=record[5];if(!pb||pe<=pb||pe-pb>4*64||(pe-pb)%4||record[3]<pe||selector>=(pe-pb)/4)return false;return *(uint32_t*)(pb+selector*4)!=0;
}
struct PackStats {char magic[8];uint32_t mountAttempts,mounted,mountFailed,registerAttempts,configured,registerFailed,phaseSkipped,ready,lastChild,lastFileManager,lastCollisionManager,loadAttempts,loadReady,loadFailed,loadRejected,renderBindAttempts,renderBindReady,renderBindFailed,identityReady,identityFailed;};
extern "C" {__declspec(dllexport) PackStats PackTelemetry={{'W','F','P','A','K','0','0','1'}};}
#ifndef BF2_KIT_MOCK
static void* volatile mountedPackService=0;static void* volatile registeredPackParticle=0;
static void* PackM4Lookup(void* cm){EngineString name;(*(StringCtor*)0x87F46C)(&name,PackCollisionName);void* child=((Lookup)0x6FBA80)(cm,&name);(*(StringDtor*)0x87F228)(&name);return child;}
// X096: wrapper lookup marks registered collision child for native retention.
// Use exact loaded private entry only; release the temporary wrapper immediately.
static void* MarkLoadedPackM4(void* cm,void* child){
 if(!HasPhysicsMesh(child))return 0;EngineString name;(*(StringCtor*)0x87F46C)(&name,PackCollisionName);
 void* wrapper=((void* (__thiscall *)(void*,const EngineString*,int))0x6FC190)(cm,&name,0);
 (*(StringDtor*)0x87F228)(&name);bool ok=wrapper&&*(uint32_t*)wrapper==0x9174D8&&*(void**)((unsigned char*)wrapper+12)==child;
 if(wrapper&&*(uint32_t*)wrapper==0x9174D8)Release(wrapper);return ok?child:0;
}
static bool MountEquipmentPack(){
 void* fs=*(void**)0x9FFCA8;if(!fs||*(uint32_t*)fs!=0x910950)return false;
 static char path[512];typedef uint32_t (__stdcall *ModulePath)(void*,char*,uint32_t);uint32_t n=(*(ModulePath*)0x87F134)(0,path,sizeof(path));if(!n||n>=sizeof(path))return false;
 uint32_t root=n;while(root&&path[root-1]!=92&&path[root-1]!='/')--root;if(!root)return false;const char directory[]="BF2OE\\resources\\";for(uint32_t j=0;directory[j];++j){if(root+1>=sizeof(path))return false;path[root++]=directory[j];}const char* suffix=PackArchiveName;uint32_t i=0;while(suffix[i]){if(root+i+1>=sizeof(path))return false;path[root+i]=suffix[i];++i;}path[root+i]=0;
 ++PackTelemetry.mountAttempts;PackTelemetry.lastFileManager=(uint32_t)fs;EngineString zip,mount,test;StringCtor ctor=*(StringCtor*)0x87F46C;StringDtor dtor=*(StringDtor*)0x87F228;ctor(&zip,path);ctor(&mount,PackMountPrefix);ctor(&test,PackCollisionPath);
 void* file=((void* (__thiscall *)(void*,const EngineString*,uint32_t,uint32_t,uint32_t))(*(uint32_t**)fs)[6])(fs,&test,2,0,0);
 if(!file&&*((unsigned char*)fs+0x6d)){
  ((void (__thiscall *)(void*,const EngineString*,const EngineString*,uint32_t))(*(uint32_t**)fs)[31])(fs,&zip,&mount,1);
  file=((void* (__thiscall *)(void*,const EngineString*,uint32_t,uint32_t,uint32_t))(*(uint32_t**)fs)[6])(fs,&test,2,0,0);
 }bool ok=false;
 if(file){static volatile unsigned char bytes[PackCollisionBytes];for(uint32_t j=0;j<sizeof(bytes);++j)bytes[j]=0;((uint32_t (__thiscall *)(void*,void*,uint32_t))(*(uint32_t**)file)[4])(file,(void*)bytes,sizeof(bytes));uint32_t hash=2166136261u;for(uint32_t j=0;j<sizeof(bytes);++j)hash=(hash^bytes[j])*16777619u;ok=hash==PackCollisionFNV;
  ((void (__thiscall *)(void*))(*(uint32_t**)file)[2])(file);}
 if(ok){EngineString id;ctor(&id,PackIdentityPath);void* identityFile=((void* (__thiscall *)(void*,const EngineString*,uint32_t,uint32_t,uint32_t))(*(uint32_t**)fs)[6])(fs,&id,2,0,0);static volatile unsigned char identity[56];for(uint32_t j=0;j<56;++j)identity[j]=0;ok=false;
 if(identityFile){((uint32_t (__thiscall *)(void*,void*,uint32_t))(*(uint32_t**)identityFile)[4])(identityFile,(void*)identity,56);ok=PackIdentityMatches((const unsigned char*)identity,56);((void (__thiscall *)(void*))(*(uint32_t**)identityFile)[2])(identityFile);}dtor(&id);if(ok)++PackTelemetry.identityReady;else ++PackTelemetry.identityFailed;}
 dtor(&test);dtor(&mount);dtor(&zip);mountedPackService=ok?fs:0;if(ok)++PackTelemetry.mounted;else ++PackTelemetry.mountFailed;return ok;
}
// Load only the real owning vector of our exact private tree entry. Never a local vector.
static void* LoadPrivatePackM4(void* cm){
 void* child=PackM4Lookup(cm);if(!child||!PackTelemetry.mounted||!registeredPackParticle)return 0;
 if(*(uint32_t*)child!=0x919758||!ExactPath((EngineString*)((unsigned char*)child+0x24),PackCollisionPrefix)||*(void**)((unsigned char*)child+0x5C)!=registeredPackParticle){++PackTelemetry.loadRejected;return 0;}if(HasPhysicsMesh(child))return MarkLoadedPackM4(cm,child);
 static void* attemptedChild=0;static bool loading=false;if(loading||attemptedChild==child)return child;
 EngineString name;(*(StringCtor*)0x87F46C)(&name,PackCollisionName);void* node=0;
 ((void* (__thiscall *)(void*,void**,const EngineString*))0x6C99A0)((unsigned char*)cm+0x0C,&node,&name);
 bool valid=node&&node!=*(void**)((unsigned char*)cm+0x10)&&Exact((EngineString*)((unsigned char*)node+0x0C),PackCollisionName)&&*(uint32_t*)child==0x919758&&ExactPath((EngineString*)((unsigned char*)child+0x24),PackCollisionPrefix)&&*(void**)((unsigned char*)child+0x5C)==registeredPackParticle;
 if(valid){uint32_t begin=*(uint32_t*)((unsigned char*)node+0x2C),end=*(uint32_t*)((unsigned char*)node+0x30),cap=*(uint32_t*)((unsigned char*)node+0x34);valid=begin&&end==begin+4&&cap>=end&&*(void**)begin==child;}
 (*(StringDtor*)0x87F228)(&name);
 if(!valid){++PackTelemetry.loadRejected;return child;}
 attemptedChild=child;loading=true;++PackTelemetry.loadAttempts;
 // Native registration passes node+28 and this=CM; callee ret4, return ignored.
 ((void (__thiscall *)(void*,void*))0x6FC730)(cm,(unsigned char*)node+0x28);
 loading=false;child=PackM4Lookup(cm);if(HasPhysicsMesh(child)){++PackTelemetry.loadReady;return MarkLoadedPackM4(cm,child);}else ++PackTelemetry.loadFailed;return child;
}
static void ConfigurePackM4(void* particle){
 if(!particle||*(uint32_t*)particle!=0x9016C8||!MountEquipmentPack())return;void* cm=*(void**)0xA05F90;void* tm=*(void**)0xA08F5C;
 if(!cm||*(uint32_t*)cm!=0x919160||(*(uint32_t**)cm)[10]!=0x6FC190||!tm||*(uint32_t*)tm!=0x920708)return;
 void* child=PackM4Lookup(cm);if(registeredPackParticle==particle&&child)return;
 if(!*((unsigned char*)cm+0x28)){++PackTelemetry.phaseSkipped;return;}
 ++PackTelemetry.registerAttempts;PackTelemetry.lastCollisionManager=(uint32_t)cm;
 EngineString name,prefix,mat0,mat1;StringCtor ctor=*(StringCtor*)0x87F46C;StringDtor dtor=*(StringDtor*)0x87F228;ctor(&name,PackCollisionName);ctor(&prefix,PackCollisionPrefix);ctor(&mat0,"Collision_Material");ctor(&mat1,"lambert1");
 bool ok=!child||(*(uint32_t*)child==0x919758&&ExactPath((EngineString*)((unsigned char*)child+0x24),PackCollisionPrefix));
 if(ok){void* active=*(void**)((unsigned char*)tm+0x54);((void (__thiscall *)(void*,void*))0x5C9490)(tm,particle);((SetCollision)0x649BF0)(particle,&name);((void (__thiscall *)(void*,void*))0x5C9490)(tm,active);child=PackM4Lookup(cm);
  ok=child&&*(uint32_t*)child==0x919758;
  if(ok&&!*((unsigned char*)child+0x60)){ok=*(void**)((unsigned char*)child+0x5C)==particle;if(ok)(*(Assign*)0x87F318)((unsigned char*)child+0x24,&prefix);}
  if(ok){((MapMaterial)0x64B9E0)(particle,0,&mat0,68);((MapMaterial)0x64B9E0)(particle,1,&mat1,68);ok=ExactPath((EngineString*)((unsigned char*)child+0x24),PackCollisionPrefix)&&Exact((EngineString*)((unsigned char*)particle+0x88),PackCollisionName);
   if(ok){void* wrapper=((void* (__thiscall *)(void*,const EngineString*,int))0x6FC190)(cm,&name,0);ok=wrapper&&*(uint32_t*)wrapper==0x9174D8&&*(void**)((unsigned char*)wrapper+12)==child;if(wrapper&&*(uint32_t*)wrapper==0x9174D8)Release(wrapper);}
  }
 }
 if(ok){registeredPackParticle=particle;PackTelemetry.lastChild=(uint32_t)child;++PackTelemetry.configured;}else ++PackTelemetry.registerFailed;
 dtor(&mat1);dtor(&mat0);dtor(&prefix);dtor(&name);
}
#else
static void ConfigurePackM4(void*){}
#endif

static void* GetM4Fallback(){
#ifdef BF2_KIT_MOCK
 extern void* MockFallbackChild;return MockFallbackChild;
#else
 void* cm=*(void**)0xA05F90;if(!cm||*(uint32_t*)cm!=0x919160)return 0;
 void* child=LoadPrivatePackM4(cm);if(HasPhysicsMesh(child)){if(PackTelemetry.lastChild!=(uint32_t)child||!PackTelemetry.ready)++PackTelemetry.ready;PackTelemetry.lastChild=(uint32_t)child;}return child;
#endif
}
static void* ChooseDropChild(void* wrapper,unsigned char* actor=0){
 void* own=wrapper&&*(uint32_t*)wrapper==0x9174D8?*(void**)((unsigned char*)wrapper+12):0;
 if(HasPhysicsMesh(own)){++FallbackTelemetry.own;FallbackTelemetry.lastChild=(uint32_t)own;return own;}
 void* fallback=GetM4Fallback();if(HasPhysicsMesh(fallback)){++FallbackTelemetry.fallback;FallbackTelemetry.lastChild=(uint32_t)fallback;return fallback;}
 (void)actor;
 ++FallbackTelemetry.unavailable;return 0;
}
struct PhysicsStats {char magic[8];uint32_t configured,created,deferred,handoff,cancelled,expired,scheduled,failures,massBits,ttlBits,lastParticle;};
extern "C" PhysicsStats PhysicsTelemetry={{'W','F','P','H','Y','0','0','1'},0,0,0,0,0,0,0,0,0,0,0};
struct CleanupStats {char magic[8];uint32_t requested,entered,destroyed,lastKit,overflow;};
extern "C" CleanupStats KitCleanupTelemetry={{'W','F','K','C','L','0','0','1'},0,0,0,0,0};
static uint32_t pendingDestruction[256]={};
static void ConfigureParticleParameters(void* particle,uint32_t durationMs){
 EquipmentDropMotionConfig settings;if(!ReadDropMotion(settings))return;
 *(float*)((unsigned char*)particle+0xD0)=(float)settings.massMilli*.001f;uint32_t* ttl=(uint32_t*)((unsigned char*)particle+0x114);union{float value;uint32_t bits;} seconds;seconds.value=(float)durationMs*0.001f;
 ttl[0]=0;ttl[1]=seconds.bits;ttl[2]=ttl[3]=ttl[4]=0;++PhysicsTelemetry.configured;PhysicsTelemetry.massBits=*(uint32_t*)((unsigned char*)particle+0xD0);PhysicsTelemetry.ttlBits=ttl[1];
}

extern "C" void __cdecl OnKitDtor(uint32_t kit);
struct AuditRecord {uint32_t kit,rootSeen,dtorSeen,reserved;};
extern "C" AuditRecord KitAuditRecords[256]={};
struct AuditStats {char magic[8];uint32_t requests,dtorAll,expiredDtor,freeAll,expiredFree,overflow,lastKit,lastFlags,lastLogicVA,lastRootType,lastAssociation,lastRef,lastParent,lastObjectFlags,rootMatched;};
extern "C" AuditStats KitAuditTelemetry={{'W','F','K','A','U','0','0','1'},0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
static AuditRecord* AuditFind(uint32_t kit){for(uint32_t i=0;i<256;++i)if(KitAuditRecords[i].kit==kit)return &KitAuditRecords[i];return 0;}
static void AuditRequest(uint32_t kit){
 ++KitAuditTelemetry.requests;KitAuditTelemetry.lastKit=kit;
#ifndef BF2_KIT_MOCK
 KitAuditTelemetry.lastRootType=*(uint32_t*)kit;KitAuditTelemetry.lastAssociation=*(uint32_t*)(kit+0x24);KitAuditTelemetry.lastRef=*(uint32_t*)(kit+0x158);KitAuditTelemetry.lastParent=*(uint32_t*)(kit+0x28);KitAuditTelemetry.lastObjectFlags=*(uint32_t*)(kit+4);
 void* logic=*(void**)0x99E348;KitAuditTelemetry.lastLogicVA=logic?(*(uint32_t**)logic)[39]:0;
#endif
 if(AuditFind(kit))return;for(uint32_t i=0;i<256;++i)if(!KitAuditRecords[i].kit){KitAuditRecords[i].kit=kit;KitAuditRecords[i].rootSeen=KitAuditRecords[i].dtorSeen=0;
#ifndef BF2_KIT_MOCK
 KitAuditRecords[i].reserved=*(uint32_t*)(kit+0x10);
#endif
 return;}++KitAuditTelemetry.overflow;
}
static void AuditRoot(uint32_t kit){AuditRecord* a=AuditFind(kit);if(a){++KitAuditTelemetry.rootMatched;a->rootSeen=1;}}
extern "C" void __cdecl AuditDtor(uint32_t kit,uint32_t flags){
 // Shared destruction notification precedes all optional drop bookkeeping.
 typedef void (__cdecl *Notify)(uint32_t);if(CustomKitDestructCallback)((Notify)CustomKitDestructCallback)(kit);
 ++KitAuditTelemetry.dtorAll;KitAuditTelemetry.lastFlags=flags;AuditRecord* a=AuditFind(kit);if(a&&!a->dtorSeen){a->dtorSeen=1;++KitAuditTelemetry.expiredDtor;}OnKitDtor(kit);}
extern "C" void __cdecl AuditFreeComplete(uint32_t kit){++KitAuditTelemetry.freeAll;AuditRecord* a=AuditFind(kit);if(a){++KitAuditTelemetry.expiredFree;a->kit=0;a->rootSeen=0;a->dtorSeen=0;}}

static Slot* currentRequest=0;
static Slot* KitSlot(uint32_t kit){for(uint32_t i=0;i<256;++i)if(slots[i].kit==kit&&slots[i].actor)return &slots[i];return 0;}
static void DestroyRoot(void* root){
#ifdef BF2_KIT_MOCK
 extern void MockDestroyRoot(void*);MockDestroyRoot(root);
#else
 typedef uint32_t (__thiscall *Associations)(void*);unsigned char* object=(unsigned char*)root;if(object[0x13D])return;if((*(uint32_t*)(object+4)&0x20)||((Associations)(*(uint32_t**)root)[10])(root)){++PhysicsTelemetry.failures;return;}
 typedef void (__thiscall *Destroy)(void*,uint32_t);((Destroy)(*(uint32_t**)root)[12])(root,1);
#endif
}
static bool ScheduleKit(uint32_t kit,uint32_t durationMs){
 float seconds=(float)durationMs*0.001f;
#ifdef BF2_KIT_MOCK
 extern bool MockScheduleKit(uint32_t,float);return MockScheduleKit(kit,seconds);
#else
 void* manager=*(void**)0xA08F58;if(!manager||(*(uint32_t**)manager)[52]!=0x7252D0)return false;
 typedef void (__thiscall *Schedule)(void*,void*,uint32_t,float);((Schedule)0x7252D0)(manager,(void*)kit,0x7F16,seconds);return true;
#endif
}
static void CancelParticle(Slot* s){void* particle=s->particle;s->particle=0;if(!particle)return;++PhysicsTelemetry.cancelled;DestroyRoot(particle);Release(particle);}
static bool RestoreHidden(Slot* s){if(!s->hidden)return true;bool renderOk=(*(void**)(s->kit+0x38)==s->oldRender)||Set((void*)s->kit,*(uint32_t*)0x94F704,s->oldRender);bool ok=renderOk&&(*(void**)(s->kit+0x40)!=s->collision||Set((void*)s->kit,*(uint32_t*)0x9174A4,0));if(!ok){++PhysicsTelemetry.failures;return false;}s->hidden=0;Release(s->oldRender);s->oldRender=0;return true;}
extern "C" void __cdecl CaptureParticle(void* particle){if(!currentRequest||!particle||*(uint32_t*)particle!=0x9012E0||currentRequest->particle)return;Retain(particle);currentRequest->particle=particle;++PhysicsTelemetry.created;PhysicsTelemetry.lastParticle=(uint32_t)particle;}
static bool HasStandardDropMaterials(void* particle){
 if(!particle)return false;uint32_t* vector=(uint32_t*)((unsigned char*)particle+0x83C);if(!vector[0]||vector[1]<vector[0]||vector[1]-vector[0]!=64)return false;
 return *(uint32_t*)(vector[0]+28)==68&&*(uint32_t*)(vector[0]+60)==68;
}
static bool EnsureLoadedParticleCollision(void* particle,void* selected){
#ifndef BF2_KIT_MOCK
 if(!particle||*(uint32_t*)particle!=0x9016C8||!HasPhysicsMesh(selected))return false;
 void* cm=*(void**)0xA05F90;if(!cm||*(uint32_t*)cm!=0x919160)return false;
 EngineString* binding=(EngineString*)((unsigned char*)particle+0x88);
 if(binding->length>0&&binding->length<=64&&binding->capacity>=binding->length&&binding->capacity<=1048576){void* current=((Lookup)0x6FBA80)(cm,binding);if(current==selected&&HasPhysicsMesh(current,*(uint32_t*)((unsigned char*)particle+0xC0))&&HasStandardDropMaterials(particle))return true;}
 EngineString* name=(EngineString*)((unsigned char*)selected+0x40);if(!name->length||name->length>64||name->capacity<name->length||name->capacity>1048576||((Lookup)0x6FBA80)(cm,name)!=selected)return false;
 uint32_t* materials=(uint32_t*)((unsigned char*)particle+0x83C);if(materials[1]<materials[0]||materials[1]-materials[0]>64||(materials[1]-materials[0])%32)return false;
 if(materials[0]!=materials[1]){typedef void (__thiscall *Erase)(void*,uint32_t*,uint32_t,uint32_t);uint32_t ignored=0;((Erase)0x5EC540)((unsigned char*)particle+0x838,&ignored,materials[0],materials[1]);}
 (*(Assign*)0x87F318)(binding,name);EngineString mat0,mat1;(*(StringCtor*)0x87F46C)(&mat0,"Collision_Material");(*(StringCtor*)0x87F46C)(&mat1,"lambert1");((MapMaterial)0x64B9E0)(particle,0,&mat0,68);((MapMaterial)0x64B9E0)(particle,1,&mat1,68);(*(StringDtor*)0x87F228)(&mat1);(*(StringDtor*)0x87F228)(&mat0);++PortableTelemetry.templateBorrowed;return ((Lookup)0x6FBA80)(cm,binding)==selected&&HasPhysicsMesh(selected,*(uint32_t*)((unsigned char*)particle+0xC0));
#else
 (void)particle;return HasPhysicsMesh(selected);
#endif
}
static void ConfigurePrivateParticle(void* particle,uint32_t durationMs){
 unsigned char* p=(unsigned char*)particle;p[0xA4]=1;p[0xB4]=1;p[0xAC]=p[0xAD]=0;p[0xAE]=1;*(uint32_t*)(p+0xB0)=3;ConfigureParticleParameters(particle,durationMs);
}
static void* PrivateParticle(bool create){
#ifndef BF2_KIT_MOCK
 void* manager=*(void**)0xA08F5C;if(!manager||*(uint32_t*)manager!=0x920708||(*(uint32_t**)manager)[23]!=0x72F6A0||(*(uint32_t**)manager)[22]!=0x5C9490)return 0;
 EngineString name,type;StringCtor ctor=*(StringCtor*)0x87F46C;StringDtor dtor=*(StringDtor*)0x87F228;ctor(&name,PackParticleName);
 void* result=((Lookup)(*(uint32_t**)manager)[13])(manager,&name);
 if(!result&&create&&*(void**)0x9FF960&&*(void**)0x978F14){++BootstrapTelemetry.attempts;ctor(&type,"Particle");uint32_t kind=((uint32_t (__thiscall *)(void*,const EngineString*))(*(uint32_t**)manager)[8])(manager,&type);
 if(kind){void* saved=*(void**)((unsigned char*)manager+0x54);typedef void* (__thiscall *Create)(void*,const EngineString*,const EngineString*);result=((Create)0x72F6A0)(manager,&type,&name);((void (__thiscall *)(void*,void*))0x5C9490)(manager,saved);
 if(result&&*(uint32_t*)result==0x9016C8){uint32_t pm,mm;if(ReadDropConfiguration(pm,mm)){ConfigurePrivateParticle(result,pm);++BootstrapTelemetry.created;BootstrapTelemetry.lastPrivate=(uint32_t)result;}}else{++BootstrapTelemetry.failed;result=0;}}
 else ++BootstrapTelemetry.failed;dtor(&type);
 }else if(result&&create)++BootstrapTelemetry.existing;
 if(result&&(*(uint32_t*)result!=0x9016C8||!Exact((EngineString*)((unsigned char*)result+0x0C),PackParticleName)))result=0;
 dtor(&name);return result;
#else
 extern void* volatile MockPrivateParticle;(void)create;return MockPrivateParticle;
#endif
}
static bool GameClock(volatile double& value){
#ifdef BF2_KIT_MOCK
 extern double MockGameClock;value=MockGameClock;return true;
#else
 unsigned char* manager=*(unsigned char**)0xA08F58;if(!manager||(*(uint32_t**)manager)[52]!=0x7252D0)return false;value=*(double*)(manager+0x108);return true;
#endif
}
static bool BindParticleRenderer(void* particle);
static void StartPhysics(Slot* s,unsigned char* actor){
#ifndef BF2_KIT_MOCK
 EquipmentDropMotionConfig settings;if(!ReadDropMotion(settings))return;
 if(s->particle||s->physicsStarted||!s->collision)return;void* host=*(void**)(actor+0x164);if(!host||*(uint32_t*)(actor+0x15C)!=0x8E7EA0||(*(uint32_t**)(actor+0x15C))[25]!=0x61CF60)return;
 void** binding=(void**)((unsigned char*)host+0x36C);void* original=*binding;void* particle=PrivateParticle(false);if(!particle||*(uint32_t*)particle!=0x9016C8||*((unsigned char*)particle+0xB4)!=1||*(uint32_t*)((unsigned char*)particle+0xB0)<1||*(uint32_t*)((unsigned char*)particle+0xB0)>4){++BootstrapTelemetry.noTemplate;return;}
 void* child=*(void**)((unsigned char*)s->collision+12);if(!EnsureLoadedParticleCollision(particle,child)){++BootstrapTelemetry.unsafeCollision;return;}
 BridgeTelemetry.particle=(uint32_t)particle;ConfigureParticleParameters(particle,s->physicsDurationMs);float impulse[3]={0,0,0};typedef void (__thiscall *Drop)(void*,uint32_t,float*,uint32_t);
 Slot* previous=currentRequest;currentRequest=s;*binding=particle;((Drop)0x61CF60)(actor+0x15C,0,impulse,0);*binding=original;currentRequest=previous;
 if(s->particle){s->physicsStarted=1;BindParticleRenderer(s->particle);s->clockValid=GameClock(s->startClock)?1:0;ApplyNaturalMotion(s,s->particle,settings);}
#else
 extern void MockStartPhysics(Slot*,unsigned char*);if(!s->physicsStarted){MockStartPhysics(s,actor);s->physicsStarted=1;}
#endif
}
extern "C" bool __cdecl AllowNativeWeaponFall(unsigned char* iface){
 uint32_t physicsMs,modelMs;if(!ReadDropConfiguration(physicsMs,modelMs))return true;
 if(!iface||*(uint32_t*)iface!=0x8E7EA0)return true;unsigned char* host=*(unsigned char**)(iface+8);if(!host)return true;
 unsigned char* particle=*(unsigned char**)(host+0x36C);if(!particle||*(uint32_t*)particle!=0x9016C8)return true;
 if(particle[0xB4]!=1||*(uint32_t*)(particle+0xB0)<1||*(uint32_t*)(particle+0xB0)>4){++PortableTelemetry.blockedPhysics;return false;}
#ifndef BF2_KIT_MOCK
 void* cm=*(void**)0xA05F90;EngineString* name=(EngineString*)(particle+0x88);
 if(cm&&*(uint32_t*)cm==0x919160&&name->length>0&&name->length<=64&&name->capacity>=name->length&&name->capacity<=1048576){void* child=((Lookup)0x6FBA80)(cm,name);if(HasPhysicsMesh(child,*(uint32_t*)(particle+0xC0)))return true;}
#else
 if(HasPhysicsMesh(GetM4Fallback(),*(uint32_t*)(particle+0xC0)))return true;
#endif
 ++PortableTelemetry.blockedPhysics;return false;
}
extern "C" __declspec(naked) void HookNativeWeaponFallGuard(){__asm {
 pushfd
 pushad
 mov eax,esp
 sub esp,528
 and esp,-16
 fxsave [esp]
 push eax
 push dword ptr [eax+18h]
 call AllowNativeWeaponFall
 add esp,4
 pop ecx
 test al,al
 jz blocked
 fxrstor [esp]
 mov esp,ecx
 popad
 popfd
 push ebp
 mov ebp,esp
 sub esp,30h
 push 0061CF66h
 ret
blocked:
 fxrstor [esp]
 mov esp,ecx
 popad
 popfd
 ret 0Ch
}}
extern "C" void* __cdecl ChooseCollision(void* wrapper,void* particle){
 typedef void* (__thiscall *Get)(void*);void* child=((Get)(*(uint32_t**)wrapper)[7])(wrapper);
 uint32_t physicsMs,modelMs;if(!ReadDropConfiguration(physicsMs,modelMs)||!particle)return child;
 if(currentRequest&&currentRequest->collision){void* chosen=*(void**)((unsigned char*)currentRequest->collision+12);return HasPhysicsMesh(chosen)?chosen:0;}
 return HasPhysicsMesh(child)?child:0;
}
static void* SelectedEquipment(unsigned char* actor,uint32_t index){
#ifdef BF2_KIT_MOCK
 extern void* MockSelectedEquipment;(void)actor;(void)index;return MockSelectedEquipment;
#else
 typedef void* (__thiscall *Selected)(void*,uint32_t);return ((Selected)0x5A8C50)(actor+0x158,index);
#endif
}
extern "C" void __cdecl PrepareDrop(unsigned char* actor);
static void CaptureDrop(unsigned char* actor,bool startPhysics);
extern "C" void __cdecl MarkLethal(void* armor,uint32_t newBits){uint32_t physicsMs,modelMs;if(!ReadDropConfiguration(physicsMs,modelMs))return;union{uint32_t bits;float value;} hp;hp.bits=newBits;if(!armor)return;unsigned char* actor=*(unsigned char**)((unsigned char*)armor+12);if(!actor||*(uint32_t*)actor!=0x8E80F8)return;if(!(*(float*)((unsigned char*)armor+16)>0)||!(hp.value<=0))return;++KitSwapTelemetry.lethal;Slot* s=ActorSlot((uint32_t)actor,true);if(!s){++KitSwapTelemetry.capacity;return;}if(s->render&&!s->timed&&!s->patched){CancelParticle(s);Release(s->render);Release(s->collision);s->render=0;s->collision=0;}s->kit=*(uint32_t*)(actor+0x1F0);s->armed=s->kit?1:0;s->physicsDurationMs=physicsMs;s->modelDurationMs=modelMs;s->endPoseReady=0;s->clockValid=0;s->physicsStarted=0;s->lethalArmor=(uint32_t)armor;CaptureDrop(actor,true);if(s->render){++BootstrapTelemetry.earlyPrepared;}else{s->armed=1;++BootstrapTelemetry.earlyFailed;}}
static void PrepareDropForKit(unsigned char* actor,uint32_t kit,Slot* s,bool emit=true){
 uint32_t physicsMs,modelMs;if(!ReadDropConfiguration(physicsMs,modelMs))return;++KitSwapTelemetry.dropBegin;if(!s||!s->armed||s->render)return;s->armed=0;BootstrapTelemetry.lastActor=(uint32_t)actor;
 if(!kit||kit!=s->kit||*(uint32_t*)kit!=0x8E5FB0||*(uint32_t*)(kit+0x44)){++KitSwapTelemetry.unsupported;++BootstrapTelemetry.skipKit;BootstrapTelemetry.lastStage=1;BootstrapTelemetry.lastKit=kit;return;}
 uint32_t index=*(uint32_t*)(actor+0x1E0);if(index>63||(*(uint32_t**)(actor+0x158))[5]!=0x5A8C50){++KitSwapTelemetry.unsupported;++BootstrapTelemetry.skipSelection;BootstrapTelemetry.lastStage=2;return;}
 void* weapon=SelectedEquipment(actor,index);KitSwapTelemetry.lastKit=kit;KitSwapTelemetry.lastWeapon=(uint32_t)weapon;
 if(!weapon||*(uint32_t*)weapon!=0x8ED768){++KitSwapTelemetry.unsupported;++BootstrapTelemetry.skipWeapon;BootstrapTelemetry.lastStage=3;BootstrapTelemetry.lastWeapon=(uint32_t)weapon;return;}
 void* wrapper=*(void**)((unsigned char*)weapon+0x40);void* own=wrapper&&*(uint32_t*)wrapper==0x9174D8?*(void**)((unsigned char*)wrapper+12):0;if(!HasMesh(own))++KitSwapTelemetry.missingOwn;void* child=ChooseDropChild(wrapper,actor);if(!child){++KitSwapTelemetry.unsupported;++BootstrapTelemetry.unsafeCollision;return;}
 void* sourceRender=*(void**)((unsigned char*)weapon+0x38);if(!sourceRender){++KitSwapTelemetry.unsupported;++BootstrapTelemetry.skipRender;BootstrapTelemetry.lastStage=4;return;}
 typedef void* (__thiscall *Get)(void*);void* geometry=((Get)(*(uint32_t**)sourceRender)[14])(sourceRender);if(!geometry){++KitSwapTelemetry.unsupported;++BootstrapTelemetry.skipGeometry;BootstrapTelemetry.lastStage=5;return;}
 void* newRender=((Get)(*(uint32_t**)geometry)[9])(geometry);if(!newRender){++KitSwapTelemetry.failed;return;}
 void* newCollision=0;
#ifndef BF2_KIT_MOCK
 typedef void* (__cdecl *Allocate)(uint32_t);void* allocation=((Allocate)0x402CD0)(0x24);if(!allocation){Release(newRender);++KitSwapTelemetry.failed;return;}
 typedef void* (__thiscall *Construct)(void*,void*);newCollision=((Construct)0x6E9DF0)(allocation,child);
#else
 extern void* MockCreateDropCollision(void*);newCollision=MockCreateDropCollision(child);
#endif
 if(!newCollision){Release(newRender);++KitSwapTelemetry.failed;return;}
 s->render=newRender;s->collision=newCollision;++KitSwapTelemetry.prepared;if(emit)StartPhysics(s,actor);
}
struct DropEntryStats {char magic[8];uint32_t calls,fromSnapshot,fromEntry,failed;};
extern "C" {__declspec(dllexport) DropEntryStats DropEntryTelemetry={{'W','F','D','R','P','0','0','1'}};}
static void CaptureDrop(unsigned char* actor,bool startPhysics){
 uint32_t pm,mm;if(!actor||!ReadDropConfiguration(pm,mm)||*(uint32_t*)actor!=0x8E80F8)return;uint32_t kit=*(uint32_t*)(actor+0x1F0);if(!kit||*(uint32_t*)kit!=0x8E5FB0)return;if(SuppressTravelerDrop((uint32_t)actor,kit))return;if(startPhysics)++DropEntryTelemetry.calls;
 Slot* slot=KitSlot(kit);if(slot&&slot->actor!=(uint32_t)actor)return;
 if(!slot){for(uint32_t i=0;i<256;++i)if(!slots[i].actor&&!slots[i].kit){slot=&slots[i];slot->physicsStarted=0;slot->lethalArmor=0;slot->actor=(uint32_t)actor;slot->kit=kit;break;}}
 if(!slot){++KitSwapTelemetry.capacity;return;}
 if(slot->render){if(startPhysics)++DropEntryTelemetry.fromSnapshot;if(startPhysics&&!slot->particle&&!slot->endPoseReady&&!slot->timed)StartPhysics(slot,actor);return;}
 slot->armed=1;slot->physicsDurationMs=pm;slot->modelDurationMs=mm;PrepareDropForKit(actor,kit,slot,startPhysics);if(startPhysics){if(slot->render)++DropEntryTelemetry.fromEntry;else ++DropEntryTelemetry.failed;}
}
extern "C" void __cdecl PrepareDrop(unsigned char* actor){CaptureDrop(actor,true);}

static bool DrawReady(void* render){
#ifdef BF2_KIT_MOCK
 extern bool MockDrawReady(void*);return MockDrawReady(render);
#else
 unsigned char* p=(unsigned char*)render;uint32_t getter=(*(uint32_t**)render)[14];const unsigned char* code=(const unsigned char*)getter;
 if(code[0]!=0x8B||code[1]!=0x81||*(uint32_t*)(code+2)!=0x258||code[6]!=0xC3)return false;
 void* geometry=*(void**)(p+0x258);return geometry&&*((unsigned char*)geometry+0x4C)==1&&*(void**)(p+0x25C)!=0;
#endif
}
static bool CanBindTransform(void* render){
#ifdef BF2_KIT_MOCK
 (void)render;return true;
#else
 uint32_t* table=*(uint32_t**)render;const unsigned char* getter=(const unsigned char*)table[14];const unsigned char* setter=(const unsigned char*)table[20];
 if(getter[0]!=0x8B||getter[1]!=0x81||*(uint32_t*)(getter+2)!=0x258||getter[6]!=0xC3)return false;
 if(setter[0]!=0x55||setter[1]!=0x8B||setter[2]!=0xEC||setter[3]!=0x56||setter[4]!=0x8B||setter[5]!=0xF1||setter[6]!=0x8B||setter[7]!=0x86||*(uint32_t*)(setter+8)!=0x258)return false;
 unsigned char* geometry=*(unsigned char**)((unsigned char*)render+0x258);if(!geometry||geometry[0x4C]!=1)return false;uint32_t count=*(uint32_t*)(geometry+0x120);return count>0&&count<=4096;
#endif
}
static bool BindParticleRenderer(void* particle){
#ifdef BF2_KIT_MOCK
 extern bool MockDrawReady(void*);return particle&&MockDrawReady(particle);
#else
 ++PackTelemetry.renderBindAttempts;if(!particle||*(uint32_t*)particle!=0x9012E0){++PackTelemetry.renderBindFailed;return false;}void* render=*(void**)((unsigned char*)particle+0x38);if(!render||!CanBindTransform(render)){++PackTelemetry.renderBindFailed;return false;}
 typedef void* (__thiscall *Pose)(void*);typedef void (__thiscall *Bind)(void*,void*);typedef void (__thiscall *Lod)(void*,uint32_t);
 void* pose=((Pose)(*(uint32_t**)particle)[32])(particle);if(!pose){++PackTelemetry.renderBindFailed;return false;}
 ((Bind)(*(uint32_t**)render)[20])(render,pose);((Lod)(*(uint32_t**)render)[30])(render,0);bool ready=DrawReady(render);if(ready)++PackTelemetry.renderBindReady;else ++PackTelemetry.renderBindFailed;return ready;
#endif
}
extern "C" void __cdecl ApplyGround(uint32_t actor,uint32_t kit){
 Slot* s=KitSlot(kit);if(!s||s->actor!=actor||!s->render)return;
 void* render=s->render;void* collision=s->collision;s->render=0;s->collision=0;
 if(!kit||*(uint32_t*)kit!=0x8E5FB0||*(uint32_t*)(kit+0x44)){Release(render);Release(collision);++KitSwapTelemetry.failed;return;}
 if(s->endPoseReady&&!*(uint32_t*)(kit+0x28)){
  typedef void (__thiscall *SetPose)(void*,const void*);((SetPose)(*(uint32_t**)kit)[34])((void*)kit,s->endPose);
  s->endPoseReady=0;
 }
 void* old=*(void**)(kit+0x38);s->originalRenderMissing=old?0:1;
 Retain(old);uint32_t collisionId=*(uint32_t*)0x9174A4,renderId=*(uint32_t*)0x94F704;
 bool keepCollision=*(void**)(kit+0x40)!=0;bool collisionOk=keepCollision||!collision||(Set((void*)kit,collisionId,collision)&&*(void**)(kit+0x40)==collision);
 bool renderOk=collisionOk&&Set((void*)kit,renderId,render)&&*(void**)(kit+0x38)==render;
 if(!renderOk){if(*(void**)(kit+0x38)!=old)Set((void*)kit,renderId,old);if(!keepCollision)Set((void*)kit,collisionId,0);++KitSwapTelemetry.failed;if(*(void**)(kit+0x38)==old&&!*(uint32_t*)(kit+0x40))++KitSwapTelemetry.rollback;}
 else{typedef void (__thiscall *Init)(void*,void*);((Init)(*(uint32_t**)render)[39])(render,(void*)kit);typedef void* (__thiscall *GetTransform)(void*);typedef void (__thiscall *BindTransform)(void*,void*);
 void* transform=((GetTransform)(*(uint32_t**)kit)[32])((void*)kit);bool bindAllowed=transform&&CanBindTransform(render);if(bindAllowed)((BindTransform)(*(uint32_t**)render)[20])(render,transform);
 if(!bindAllowed||!DrawReady(render)){Set((void*)kit,renderId,old);if(!keepCollision)Set((void*)kit,collisionId,0);++KitSwapTelemetry.failed;if(*(void**)(kit+0x38)==old&&!*(uint32_t*)(kit+0x40))++KitSwapTelemetry.rollback;}
 else{typedef void (__thiscall *Lod)(void*,uint32_t);((Lod)(*(uint32_t**)render)[30])(render,0);s->render=render;s->collision=keepCollision?0:collision;s->patched=1;++KitSwapTelemetry.applied;KitSwapTelemetry.lastRender=(uint32_t)render;KitSwapTelemetry.lastCollision=(uint32_t)collision;}}
 Release(old);Release(render);Release(collision);
}
static bool ScheduleSlotKit(Slot* s){
 if(!s->clockValid)return ScheduleKit(s->kit,s->modelDurationMs);double now;if(!GameClock(now))return ScheduleKit(s->kit,s->modelDurationMs);
 double elapsed=now-s->startClock;if(elapsed<0)return ScheduleKit(s->kit,s->modelDurationMs);float seconds=(float)s->modelDurationMs*0.001f-(float)elapsed;if(seconds<0)seconds=0;
#ifdef BF2_KIT_MOCK
 extern bool MockScheduleKit(uint32_t,float);return MockScheduleKit(s->kit,seconds);
#else
 void* manager=*(void**)0xA08F58;typedef void (__thiscall *Schedule)(void*,void*,uint32_t,float);((Schedule)0x7252D0)(manager,(void*)s->kit,0x7F16,seconds);return true;
#endif
}
extern "C" void __cdecl GroundWithPhysics(uint32_t actor,uint32_t kit){
 if(SuppressTravelerDrop(actor,kit))return;
 Slot* s=KitSlot(kit);RecordGroundRoute(actor,kit,s);
 if(!s&&actor&&kit&&*(uint32_t*)actor==0x8E80F8&&*(uint32_t*)kit==0x8E5FB0&&!*(uint32_t*)(kit+0x28)){
  uint32_t pm,mm;if(ReadDropConfiguration(pm,mm)){++RecoveryTelemetry.attempts;
   for(uint32_t i=0;i<256;++i)if(!slots[i].actor&&!slots[i].kit){s=&slots[i];s->actor=actor;s->kit=kit;s->armed=1;s->physicsDurationMs=pm;s->modelDurationMs=mm;s->endPoseReady=s->clockValid=0;PrepareDropForKit((unsigned char*)actor,kit,s);if(s->render)++RecoveryTelemetry.prepared;else{++RecoveryTelemetry.failed;s->actor=s->kit=s->armed=0;s=0;}break;}
  }
 }
 if(!s||s->actor!=actor)return;
 if(!s->timed){s->timed=ScheduleSlotKit(s)?1:0;if(s->timed)++PhysicsTelemetry.scheduled;else ++PhysicsTelemetry.failures;}
 if(s->endPoseReady){++RecoveryTelemetry.nativePoseHandoff;ApplyGround(actor,kit);if(s->patched)++PhysicsTelemetry.handoff;return;}
 if(s->particle&&s->render&&s->collision&&BindParticleRenderer(s->particle)&&*(uint32_t*)kit==0x8E5FB0&&!*(uint32_t*)(kit+0x44)){
  void* old=*(void**)(kit+0x38);{s->originalRenderMissing=old?0:1;Retain(old);bool keepCollision=*(void**)(kit+0x40)!=0;bool ok=(keepCollision||Set((void*)kit,*(uint32_t*)0x9174A4,s->collision))&&(!old||Set((void*)kit,*(uint32_t*)0x94F704,0));
   if(ok&&!*(void**)(kit+0x38)){s->oldRender=old;s->hidden=1;++PhysicsTelemetry.deferred;return;}
   Set((void*)kit,*(uint32_t*)0x94F704,old);if(!keepCollision)Set((void*)kit,*(uint32_t*)0x9174A4,0);Release(old);++PhysicsTelemetry.failures;
  }
 }
 CancelParticle(s);ApplyGround(actor,kit);
}
struct EarlyDropStats {char magic[8];uint32_t attempted,completed,denied,failed;};
extern "C" EarlyDropStats EarlyDropTelemetry={{'W','F','E','A','R','0','0','1'},0,0,0,0};
static bool CompletePendingDeathKit(Slot* s){
 if(!s->lethalArmor||!s->endPoseReady||s->patched||!s->kit||!s->actor)return false;
 if(*(uint32_t*)s->kit!=0x8E5FB0||*(uint32_t*)(s->kit+0x28)!=s->actor||*(uint32_t*)(s->kit+0x44))return false;
#ifdef BF2_KIT_MOCK
 extern bool MockDeathKitOwned(Slot*);extern bool MockNativeDropDeathKit(Slot*);
 if(!MockDeathKitOwned(s)){++EarlyDropTelemetry.denied;return false;}
 ++EarlyDropTelemetry.attempted;bool ok=MockNativeDropDeathKit(s);
#else
 if(*(uint32_t*)s->actor!=0x8E80F8||*(uint32_t*)(s->actor+0x1F0)!=s->kit||*(uint32_t*)(s->lethalArmor+12)!=s->actor||!(*(float*)(s->lethalArmor+16)<=0)){++EarlyDropTelemetry.denied;return false;}
 ++EarlyDropTelemetry.attempted;
 typedef unsigned char (__thiscall *DropKit)(void*);((DropKit)0x5A8F50)((void*)s->actor);
 bool ok=*(uint32_t*)(s->actor+0x1F0)!=s->kit&&!*(uint32_t*)(s->kit+0x28);
#endif
 if(ok)++EarlyDropTelemetry.completed;else ++EarlyDropTelemetry.failed;return ok;
}
extern "C" void __cdecl OnParticleMessage(void* particle,uint32_t event){
 if(event!=0x1D)return;for(uint32_t i=0;i<256;++i){Slot* s=&slots[i];if(s->particle!=particle)continue;s->particle=0;
  {typedef void* (__thiscall *Pose)(void*);void* pose=((Pose)(*(uint32_t**)particle)[32])(particle);if(pose){for(uint32_t k=0;k<16;++k)s->endPose[k]=((uint32_t*)pose)[k];s->endPoseReady=1;++BootstrapTelemetry.poseSaved;}}
  CompletePendingDeathKit(s);
  if(s->hidden&&*(uint32_t*)s->kit==0x8E5FB0&&!*(uint32_t*)(s->kit+0x28)){
   ++RecoveryTelemetry.nativePoseHandoff;
   if(RestoreHidden(s)){ApplyGround(s->actor,s->kit);++PhysicsTelemetry.handoff;}
  }
  Release(particle);return;
 }
}
extern "C" uint32_t __cdecl OnKitMessage(uint32_t kit,uint32_t event){
 uint32_t physicsMs,modelMs;if(!ReadDropConfiguration(physicsMs,modelMs))return 0;Slot* s=KitSlot(kit);if(event!=0x7F16){if((event==0x18||event==0x1D)&&s&&s->timed&&*(uint32_t*)kit==0x8E5FB0&&!*(uint32_t*)(kit+0x28))return 1;return 0;}if(s&&s->timed){s->timed=0;if(*(uint32_t*)kit==0x8E5FB0&&!*(uint32_t*)(kit+0x28)){++PhysicsTelemetry.expired;s->expiryRequested=1;AuditRequest(kit);++KitCleanupTelemetry.requested;KitCleanupTelemetry.lastKit=kit;return 2;}}return 1;
}
static void BeforeReceive(uint32_t kit){Slot* s=KitSlot(kit);if(!s)return;s->timed=0;s->expiryRequested=0;CancelParticle(s);s->endPoseReady=s->clockValid=0;if(!s->patched&&!s->hidden){Release(s->render);Release(s->collision);s->render=0;s->collision=0;s->actor=s->kit=s->armed=0;return;}if(s->hidden){if(!RestoreHidden(s))return;Release(s->render);Release(s->collision);s->render=0;s->collision=0;s->actor=0;s->kit=0;s->armed=0;}}

static bool RestoreSlotGeometry(Slot* s);
extern "C" void __cdecl RestoreReceived(uint32_t kit){
 BeforeReceive(kit);++KitSwapTelemetry.received;for(uint32_t i=0;i<256;++i){Slot* s=&slots[i];if(!s->patched||s->kit!=kit)continue;
 if(*(uint32_t*)kit!=0x8E5FB0||(s->collision&&*(void**)(kit+0x40)!=s->collision)){s->patched=0;s->actor=0;s->render=0;s->collision=0;++KitSwapTelemetry.restoreFailed;return;}
 bool ok=(*(void**)(kit+0x38)!=s->render)||RestoreSlotGeometry(s);
 if(ok&&(!s->collision||(Set((void*)kit,*(uint32_t*)0x9174A4,0)&&!*(uint32_t*)(kit+0x40))))++KitSwapTelemetry.restored;else ++KitSwapTelemetry.restoreFailed;
 s->patched=0;s->actor=0;s->kit=0;s->render=0;s->collision=0;s->originalRenderMissing=0;return;
 }
}
extern "C" __declspec(naked) void OriginalHealthCommit(){__asm {
 push ebp
 mov ebp,esp
 sub esp,8
 push 006889A6h
 ret
}}
extern "C" __declspec(naked) void HookHealthCommit(){__asm {
 pushfd
 pushad
 mov eax,esp
 sub esp,528
 and esp,-16
 fxsave [esp]
 push eax
 push dword ptr [eax+28h]
 push ecx
 call MarkLethal
 add esp,8
 pop eax
 fxrstor [esp]
 mov esp,eax
 popad
 popfd
 push dword ptr [esp+4]
 call OriginalHealthCommit
 ret 4
}}
extern "C" __declspec(naked) void HookKitGround(){__asm {
 pushfd
 pushad
 mov eax,esp
 sub esp,528
 and esp,-16
 fxsave [esp]
 push eax
 push edi
 push esi
 call GroundWithPhysics
 add esp,8
 pop eax
 fxrstor [esp]
 mov esp,eax
 popad
 popfd
 mov dword ptr [esi+1E0h],-1
 push 005A920Ch
 ret
}}
extern "C" unsigned int EquipmentLifecycleKitAcceptedCallback=0;
extern "C" __declspec(naked) void HookKitReceived(){__asm {
 pushfd
 pushad
 mov eax,esp
 sub esp,528
 and esp,-16
 fxsave [esp]
 push eax
 push ebx
 call RestoreReceived
 add esp,4
 pop eax
 fxrstor [esp]
 mov esp,eax
 popad
 popfd
 mov dword ptr [esi+1F0h],ebx
 pushfd
 pushad
 mov eax,esp
 sub esp,528
 and esp,-16
 fxsave [esp]
 push eax
 cmp dword ptr [EquipmentLifecycleKitAcceptedCallback],0
 je noLifecycle
 push ebx
 push esi
 call dword ptr [EquipmentLifecycleKitAcceptedCallback]
 add esp,8
 noLifecycle:
 pop eax
 fxrstor [esp]
 mov esp,eax
 popad
 popfd
 push 005A9B7Dh
 ret
}}
extern "C" __declspec(naked) void HookKitDropBegin(){__asm {
 pushfd
 pushad
 mov eax,esp
 sub esp,528
 and esp,-16
 fxsave [esp]
 push eax
 push ecx
 call PrepareDrop
 add esp,4
 pop eax
 fxrstor [esp]
 mov esp,eax
 popad
 popfd
 push ebp
 mov ebp,esp
 sub esp,94h
 push 005A8F59h
 ret
}}

extern "C" void __cdecl OnKitDtor(uint32_t kit);
extern "C" void __cdecl ForgetKit(uint32_t kit){for(uint32_t i=0;i<256;++i){Slot* s=&slots[i];if(s->kit!=kit)continue;CancelParticle(s);Release(s->oldRender);s->oldRender=0;s->hidden=0;s->timed=0;s->expiryRequested=0;if(!s->patched){Release(s->render);Release(s->collision);}s->actor=0;s->kit=0;s->render=0;s->collision=0;s->armed=0;s->patched=0;s->physicsStarted=0;s->lethalArmor=0;}}
extern "C" __declspec(naked) void HookKitDestroy(){__asm {
 pushfd
 pushad
 mov eax,esp
 sub esp,528
 and esp,-16
 fxsave [esp]
 push eax
 push dword ptr [eax+28h]
 push ecx
 call AuditDtor
 add esp,8
 pop eax
 fxrstor [esp]
 mov esp,eax
 popad
 popfd
 push ebp
 mov ebp,esp
 push esi
 mov esi,ecx
 push 00597696h
 ret
}}

extern "C" void __cdecl InitPhase(const EngineString* file) {
#ifndef BF2_KIT_MOCK
 uint32_t pm,mm;if(!ReadDropConfiguration(pm,mm))return;(void)file;ConfigurePackM4(PrivateParticle(true));void* cm=*(void**)0xA05F90;if(cm&&*(uint32_t*)cm==0x919160){void* child=LoadPrivatePackM4(cm);if(HasPhysicsMesh(child)&&!PackTelemetry.ready)++PackTelemetry.ready;}return;
#else
 uint32_t physicsMs,modelMs;if(!ReadDropConfiguration(physicsMs,modelMs))return;

 ConfigurePackM4(PrivateParticle(true));
 if(!file || file->length<18 || file->length>512 || file->capacity<file->length || file->capacity>1048576)return;
 const char* text=file->capacity<16?file->inlineData:file->data;if(!text)return;
 const char* suffix="fallingweapons.con";
 for(uint32_t i=0;i<18;++i) {unsigned char c=text[file->length-18+i];if(c>='A' && c<='Z')c+=32;if(c!=(unsigned char)suffix[i])return;}
 ++BridgeTelemetry.matches;
 void* manager=*(void**)0x00A08F5C;if(!manager)return;
 void* particle=*(void**)((unsigned char*)manager+0x54);
 if(!particle || *(uint32_t*)particle!=0x009016C8 || !Exact((EngineString*)((unsigned char*)particle+0x0C),"fallingWeapon"))return;
 bool changed=BridgeTelemetry.particle!=(uint32_t)particle;
 bool resetBinding=BridgeTelemetry.bridge.status==2 && ((EngineString*)((unsigned char*)particle+0x88))->length==0;
 if(changed || resetBinding){BridgeTelemetry.bridge.entered=0;BridgeTelemetry.bridge.status=0;BridgeTelemetry.bridge.owned=0;BridgeTelemetry.bridge.rollback=0;BridgeTelemetry.result=0;
 }
 ConfigureParticleParameters(particle,physicsMs);
 if(BridgeTelemetry.bridge.entered)return;
 BridgeTelemetry.particle=(uint32_t)particle;
 EngineString name,prefix,mat0,mat1,empty;
 StringCtor ctor=*(StringCtor*)0x0087F46C;StringDtor dtor=*(StringDtor*)0x0087F228;
 ctor(&name,"usrif_m4");ctor(&prefix,"Objects/Weapons/Handheld/USRIF_M4/Meshes/");ctor(&mat0,"Collision_Material");ctor(&mat1,"lambert1");ctor(&empty,"");
 BridgeInputs input={particle,&name,&prefix,&mat0,&mat1};
 BridgeTelemetry.result=(uint32_t)ConfigureWithRollback(&input,&BridgeTelemetry.bridge,&empty);
 dtor(&empty);dtor(&mat1);dtor(&mat0);dtor(&prefix);dtor(&name);

#endif
}
extern "C" __declspec(naked) void HookInit() {
 __asm {
  pushfd
  pushad
  mov eax,esp
  sub esp,528
  and esp,-16
  fxsave [esp]
  push eax
  lea eax,[ebp-3Ch]
  push eax
  call InitPhase
  add esp,4
  pop eax
  fxrstor [esp]
  mov esp,eax
  popad
  popfd
  mov ecx,dword ptr ds:[00978F14h]
  push 006A1951h
  ret
 }
}
extern "C" __declspec(naked) void HookCaptureParticle(){__asm {
 pushfd
 pushad
 mov eax,esp
 sub esp,528
 and esp,-16
 fxsave [esp]
 push eax
 push dword ptr [eax+1Ch]
 call CaptureParticle
 add esp,4
 pop ecx
 fxrstor [esp]
 mov esp,ecx
 popad
 popfd
 mov esi,eax
 mov eax,[esi]
 mov ecx,esi
 push 0061CFC1h
 ret
}}
extern "C" __declspec(naked) void HookCollision(){__asm {
 pushfd
 pushad
 mov eax,esp
 sub esp,528
 and esp,-16
 fxsave [esp]
 push eax
 push esi
 push ecx
 call ChooseCollision
 add esp,8
 pop ecx
 mov [ecx+1Ch],eax
 fxrstor [esp]
 mov esp,ecx
 popad
 popfd
 push 0061CFF1h
 ret
}}
extern "C" __declspec(naked) void HookParticleMessage(){__asm {
 pushfd
 pushad
 mov eax,esp
 sub esp,528
 and esp,-16
 fxsave [esp]
 push eax
 push dword ptr [eax+28h]
 push ecx
 call OnParticleMessage
 add esp,8
 pop ecx
 fxrstor [esp]
 mov esp,ecx
 popad
 popfd
 push ebp
 mov ebp,esp
 cmp dword ptr [ebp+8],1Dh
 push 00649B07h
 ret
}}
extern "C" __declspec(naked) void HookKitMessage(){__asm {
 pushfd
 pushad
 mov eax,esp
 sub esp,528
 and esp,-16
 fxsave [esp]
 push eax
 push dword ptr [eax+28h]
 push ecx
 call OnKitMessage
 add esp,8
 pop ecx
 mov [ecx+1Ch],eax
 fxrstor [esp]
 mov esp,ecx
 popad
 popfd
 cmp eax,2
 jne otherResult
 mov dword ptr [esp+4],1Dh
 jmp originalMessage
otherResult:
 test eax,eax
 jnz consumed
originalMessage:
 push ebp
 mov ebp,esp
 mov eax,[ebp+8]
 push 00594406h
 ret
consumed:
 ret 0Ch
}}

static bool ArmSwapDrop(unsigned char* actor,uint32_t incoming){
 uint32_t physicsMs,modelMs;if(!ReadDropConfiguration(physicsMs,modelMs)||!actor||*(uint32_t*)actor!=0x8E80F8||!incoming||*(uint32_t*)incoming!=0x8E5FB0||*(uint32_t*)(incoming+0x28))return false;
 uint32_t outgoing=*(uint32_t*)(actor+0x1F0);if(!outgoing||outgoing==incoming||*(uint32_t*)outgoing!=0x8E5FB0)return false;
 Slot* s=ActorSlot((uint32_t)actor,true);if(!s)return false;if(s->render||s->particle){if(s->timed||s->patched||s->hidden)return false;CancelParticle(s);Release(s->render);Release(s->collision);s->render=0;s->collision=0;}s->endPoseReady=s->clockValid=0;s->physicsStarted=0;s->lethalArmor=0;s->kit=outgoing;s->armed=1;s->physicsDurationMs=physicsMs;s->modelDurationMs=modelMs;++PortableTelemetry.swapArmed;return true;
}
extern "C" void __cdecl BeforePickup(unsigned char* actor,uint32_t kit){BeforeReceive(kit);uint32_t outgoing=actor&&*(uint32_t*)actor==0x8E80F8?*(uint32_t*)(actor+0x1F0):0;if(!SuppressTravelerDrop((uint32_t)actor,outgoing))ArmSwapDrop(actor,kit);}
extern "C" __declspec(naked) void HookKitPickupBegin(){__asm {
 pushfd
 pushad
 mov eax,esp
 sub esp,528
 and esp,-16
 fxsave [esp]
 push eax
 push dword ptr [eax+2Ch]
 push dword ptr [eax+18h]
 call BeforePickup
 add esp,8
 pop ecx
 fxrstor [esp]
 mov esp,ecx
 popad
 popfd
 push ebp
 mov ebp,esp
 push esi
 mov esi,ecx
 push 005A9A46h
 ret
}}

extern "C" void __cdecl BeforeRootDestroy(void* root){if(*(uint32_t*)root==0x8E80F8){for(uint32_t i=0;i<256;++i){Slot* s=&slots[i];if(s->actor==(uint32_t)root&&!s->timed&&!s->patched&&!s->hidden){CancelParticle(s);Release(s->render);Release(s->collision);s->render=0;s->collision=0;s->actor=s->kit=s->armed=0;s->endPoseReady=s->clockValid=0;}}}AuditRoot((uint32_t)root);if(*(uint32_t*)root==0x9012E0)OnParticleMessage(root,0x1D);else if(*(uint32_t*)root==0x8E5FB0){Slot* s=KitSlot((uint32_t)root);if(s){if(s->expiryRequested){++KitCleanupTelemetry.entered;bool recorded=false;for(uint32_t i=0;i<256;++i)if(!pendingDestruction[i]){pendingDestruction[i]=(uint32_t)root;recorded=true;break;}if(!recorded)++KitCleanupTelemetry.overflow;}RestoreHidden(s);ForgetKit((uint32_t)root);}}}
extern "C" __declspec(naked) void HookRootDestroy(){__asm {
 pushfd
 pushad
 mov eax,esp
 sub esp,528
 and esp,-16
 fxsave [esp]
 push eax
 push ecx
 call BeforeRootDestroy
 add esp,4
 pop ecx
 fxrstor [esp]
 mov esp,ecx
 popad
 popfd
 push ebp
 mov ebp,esp
 sub esp,10h
 push 0071FB86h
 ret
}}

extern "C" void __cdecl OnKitDtor(uint32_t kit){for(uint32_t i=0;i<256;++i)if(pendingDestruction[i]==kit){pendingDestruction[i]=0;++KitCleanupTelemetry.destroyed;break;}ForgetKit(kit);}

extern "C" __declspec(naked) void HookKitFreeComplete(){__asm {
 pushfd
 pushad
 mov eax,esp
 sub esp,528
 and esp,-16
 fxsave [esp]
 push eax
 push esi
 call AuditFreeComplete
 add esp,4
 pop ecx
 fxrstor [esp]
 mov esp,ecx
 popad
 popfd
 add esp,4
 mov eax,esi
 push 005976C4h
 ret
}}

struct RecycleStats {char magic[8];uint32_t prepareVisits,metaCleared,expiredRecycled,geometryRestored,collisionRemoved,failed,idMismatch,lastKit,lastOldId,lastNewId;};
extern "C" RecycleStats KitRecycleTelemetry={{'W','F','K','R','C','0','0','1'},0,0,0,0,0,0,0,0,0,0};
static bool RestoreRecycleGeometry(uint32_t kit){
#ifdef BF2_KIT_MOCK
 extern bool MockRecycleGeometry(void*);return MockRecycleGeometry((void*)kit);
#else
 void* kt=*(void**)(kit+0x14);if(!kt)return false;typedef uint32_t (__thiscall *GetName)(void*);uint32_t name=((GetName)(*(uint32_t**)((unsigned char*)kt+0x60))[5])((unsigned char*)kt+0x60);typedef bool (__fastcall *Restore)(void*,uint32_t);return ((Restore)0x71B150)((void*)kit,name);
#endif
}
static bool RestoreSlotGeometry(Slot* s){
 if(s->originalRenderMissing)return !*(void**)(s->kit+0x38)||(Set((void*)s->kit,*(uint32_t*)0x94F704,0)&&!*(void**)(s->kit+0x38));
 return RestoreRecycleGeometry(s->kit);
}
extern "C" void __cdecl BeforeKitRenew(uint32_t kit){
 if(*(uint32_t*)kit!=0x8E5FB0)return;++KitRecycleTelemetry.prepareVisits;Slot* s=KitSlot(kit);if(!s)return;
 s->timed=0;CancelParticle(s);if(!RestoreHidden(s))++KitRecycleTelemetry.failed;
 if(s->patched){
  if(*(void**)(kit+0x38)==s->render){if(RestoreSlotGeometry(s))++KitRecycleTelemetry.geometryRestored;else ++KitRecycleTelemetry.failed;}
  if(s->collision&&*(void**)(kit+0x40)==s->collision){if(Set((void*)kit,*(uint32_t*)0x9174A4,0)&&!*(void**)(kit+0x40))++KitRecycleTelemetry.collisionRemoved;else ++KitRecycleTelemetry.failed;}
 }
 ForgetKit(kit);++KitRecycleTelemetry.metaCleared;
}
extern "C" void __cdecl OnKitRenewed(uint32_t kit,uint32_t newId){
 if(*(uint32_t*)kit!=0x8E5FB0)return;AuditRecord* a=AuditFind(kit);if(!a)return;
 uint32_t oldId=*(uint32_t*)(kit+0x10);KitRecycleTelemetry.lastKit=kit;KitRecycleTelemetry.lastOldId=oldId;KitRecycleTelemetry.lastNewId=newId;
 if(a->reserved!=oldId||oldId==newId)++KitRecycleTelemetry.idMismatch;else ++KitRecycleTelemetry.expiredRecycled;
 a->kit=0;a->rootSeen=0;a->dtorSeen=0;
}
extern "C" __declspec(naked) void HookKitRenewBegin(){__asm {
 pushfd
 pushad
 mov eax,esp
 sub esp,528
 and esp,-16
 fxsave [esp]
 push eax
 push ecx
 call BeforeKitRenew
 add esp,4
 pop ecx
 fxrstor [esp]
 mov esp,ecx
 popad
 popfd
 push esi
 mov esi,ecx
 mov ecx,dword ptr ds:[00A08F58h]
 push 007207E9h
 ret
}}
// Restore our components before the cache handler invokes native Kit reset.
extern "C" __declspec(naked) void HookKitPoolPrepare(){__asm {
 pushfd
 pushad
 mov eax,esp
 sub esp,528
 and esp,-16
 fxsave [esp]
 push eax
 push ebx
 call BeforeKitRenew
 add esp,4
 pop ecx
 fxrstor [esp]
 mov esp,ecx
 popad
 popfd
 mov ecx,dword ptr [ebx+14h]
 mov eax,dword ptr [ecx]
 push 00728955h
 ret
}}
extern "C" __declspec(naked) void HookKitRenewId(){__asm {
 pushfd
 pushad
 mov eax,esp
 sub esp,528
 and esp,-16
 fxsave [esp]
 push eax
 push dword ptr [eax+1Ch]
 push esi
 call OnKitRenewed
 add esp,8
 pop ecx
 fxrstor [esp]
 mov esp,ecx
 popad
 popfd
 mov dword ptr [esi+10h],eax
 mov ecx,dword ptr ds:[00A08F58h]
 push 00720809h
 ret
}}





