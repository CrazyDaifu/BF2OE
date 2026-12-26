#include "crawl_rig.hpp"
#include "plane_kernel.hpp"
#include "grip_references.hpp"
#include "canonical_grip.hpp"
extern "C" int _fltused=0;
extern "C" void* __cdecl memcpy(void*,const void*,u32);
#pragma function(memcpy)
#ifndef P17_FIXTURE
extern "C" void* __cdecl memcpy(void* a,const void* b,u32 n){volatile unsigned char* d=(volatile unsigned char*)a;const unsigned char* s=(const unsigned char*)b;for(u32 i=0;i<n;++i)d[i]=s[i];return a;}
#endif
struct PlaneStats{char magic[8];u32 preCalls,postCalls,off,scopeDenied,rigDenied,matrixDenied,poolFull,staged,restored,bindings,mismatched,reason,lastOwner,lastWeapon,lastSkeleton,lastRenderer,lastSource,lastDisplay,lastTick,thread;};
extern "C" __declspec(dllexport) PlaneStats PlaneTelemetry={{'P','L','A','N','E','0','1','0'}};
static_assert(sizeof(PlaneStats)==88,"plane stats ABI");
struct PlaneSlot{u32 owner,weapon,skeleton,renderer,source,pending,thread,tick;LV planeNormal;u32 lastGround;LV filteredTarget;u32 partCount;LM world;LM saved[69];LM grip,fingerLocal[20],replacement[70];u32 gripValid,gripTemplate,gripContext,gripPadding[1];LM previousLocal[54],anchorLocal[54],pose[70];float gain;u32 poseReady,directionA,directionB,directionMs,definition,posePadding[1],partMask;LM* display;};
static_assert(sizeof(PlaneSlot)==21812,"plane slot ABI");
// Scratch owner state is reusable; renderer-borrowed palettes have process lifetime.
// Never dereference a retired owner/renderer and never overwrite its retained palette.
struct PlaneLifetimeStats{char magic[8];u32 recycled,palettes,bytes,allocationDenied,fallbackFrames;};
extern "C" __declspec(dllexport) PlaneLifetimeStats PlaneLifetimeTelemetry={{'C','R','L','I','F','0','1','6'}};
static unsigned char* PlaneArena=0;static u32 PlaneArenaUsed=65536;
static LM* PlaneNewDisplay(){
 const u32 bytes=(sizeof(LM)*70+15)&~15u;
 if(PlaneArenaUsed+bytes>65536){
  if(PlaneLifetimeTelemetry.bytes>=16u*1024*1024){++PlaneLifetimeTelemetry.allocationDenied;return 0;}
#ifdef P17_FIXTURE
  static __declspec(align(16)) unsigned char fixtureArena[4*65536];
  if(PlaneLifetimeTelemetry.bytes>=sizeof(fixtureArena)){++PlaneLifetimeTelemetry.allocationDenied;return 0;}
  PlaneArena=fixtureArena+PlaneLifetimeTelemetry.bytes;
#else
  void* kernel=(*(void*(__stdcall**)(const char*))0x87f148)("kernel32.dll");
  typedef void* (__stdcall* Allocate)(void*,u32,u32,u32);
  Allocate allocate=kernel?(Allocate)(*(void*(__stdcall**)(void*,const char*))0x87f14c)(kernel,"VirtualAlloc"):0;
  PlaneArena=allocate?(unsigned char*)allocate(0,65536,0x3000,4):0;
  if(!PlaneArena){++PlaneLifetimeTelemetry.allocationDenied;return 0;}
#endif
  PlaneLifetimeTelemetry.bytes+=65536;PlaneArenaUsed=0;
 }
 LM* result=(LM*)(PlaneArena+PlaneArenaUsed);PlaneArenaUsed+=bytes;++PlaneLifetimeTelemetry.palettes;return result;
}
static PlaneSlot PlaneSlots[8];static u32 PlaneThread=0;static u32 ExtraRecoveryAttempts=0,ExtraRecoveryTick=0;
#ifdef P17_FIXTURE
static void* PlaneFixtureActor=0;static void* PlaneFixtureWeapon=0;static void* PlaneActor(){return PlaneFixtureActor;}static void* PlaneWeapon(void*){return PlaneFixtureWeapon;}
#else
static void* PlaneActor(){return LocalActor();}
static void* PlaneWeapon(void* owner){void* c=(unsigned char*)owner+0x154;return ((void*(__thiscall*)(void*,u32))(*(u32**)c)[0x74/4])(c,0);}
#endif
#ifdef P17_FIXTURE
static void* PlaneFixtureRenderer=0;static u32 PlaneFixtureTick=1000;
static u32 PlaneTick(){return PlaneFixtureTick;}
#else
static u32 PlaneTick(){return (*(u32(__stdcall**)())0x87f0ac)();}
#endif
static bool PlaneRenderer(void* r){
#ifdef P17_FIXTURE
 return r==PlaneFixtureRenderer;
#else
 void* m=(*(void*(__stdcall**)(const char*))0x87f148)("RendDX9.dll");if(!m||Field<u32>(r,0)!=(u32)m+0x221410)return false;u32 fn=(*(u32**)r)[0x54/4];if(fn!=(u32)m+0x1a8f30)return false;
 const unsigned char b[25]={0x55,0x8b,0xec,0x8b,0x45,0x08,0x8b,0x55,0x0c,0x89,0x81,0x74,0x01,0x00,0x00,0x89,0x91,0x78,0x01,0x00,0x00,0x5d,0xc2,0x08,0x00};for(u32 i=0;i<25;++i)if(((unsigned char*)fn)[i]!=b[i])return false;return true;
#endif
}
static void PlaneBind(void* r,const LM* b){
#ifdef P17_FIXTURE
 *(u32*)((unsigned char*)r+0x174)=(u32)b;*(u32*)((unsigned char*)r+0x178)=70;
#else
 ((void(__thiscall*)(void*,const LM*,u32))(*(u32**)r)[0x54/4])(r,b,70);
#endif
}
static bool PlaneEligible(void* owner,void*& weapon,u32& mode){
 PlaneTelemetry.reason=1;if(!owner||owner!=PlaneActor()||Field<u32>(owner,0x2b8)!=0)return false;
 weapon=PlaneWeapon(owner);void* tpl=weapon?Field<void*>(weapon,0x14):0;
 if(!weapon||Field<u32>(weapon,0)!=0x8ed768||!tpl)return false;mode=EquipmentMode(weapon);if(!mode)return false;
 PlaneTelemetry.reason=2;void* comp=Field<void*>(weapon,0x1a4);ProfileTelemetry.lastComponent=(u32)comp;ProfileTelemetry.lastComponentVtable=comp?Field<u32>(comp,0):0;void* ctx=comp&&(Field<u32>(comp,0)==0x8f6ca0||Field<u32>(comp,0)==0x8f6ef8)?Field<void*>(comp,4):0;
 if(!ctx||Field<unsigned char>(ctx,0x59)||Field<unsigned char>(ctx,0x5a)||Field<unsigned char>(ctx,0x5b))return false;
 void* zoom=Field<void*>(weapon,0x18c);void* ammo=Field<void*>(weapon,0x194);
 if(zoom&&(Field<u32>(zoom,0)!=0x8f58f8))return false;if(ammo){u32 type=Field<u32>(ammo,0);if(type==0x8f5420){if(Field<u32>(ammo,0x3c)==2)return false;}else if(!(mode==2&&type==0x8f5798))return false;}return true;
}
struct MotionStats{char magic[8];u32 samples,moving,stationary,unknown,lastContext,lastSpeedBits,lastAttach,lastGainBits,lastDirectionXBits,lastDirectionZBits;};
extern "C" __declspec(dllexport) MotionStats MotionTelemetry={{'C','R','M','O','V','0','2','3'}};
// Native 7F6370 writes context+20 speed; 7FF552 consumes it for movement playback.
static bool PlaneMoving(void* weapon){
 ++MotionTelemetry.samples;void* comp=weapon?Field<void*>(weapon,0x1a4):0;
 void* context=comp?Field<void*>(comp,4):0;MotionTelemetry.lastContext=(u32)context;
 if(!context){++MotionTelemetry.unknown;return false;}
 float speed=Field<float>(context,0x20);MotionTelemetry.lastSpeedBits=Field<u32>(context,0x20);
 float x=Field<float>(context,0x14),z=Field<float>(context,0x1c);
 MotionTelemetry.lastDirectionXBits=Field<u32>(context,0x14);MotionTelemetry.lastDirectionZBits=Field<u32>(context,0x1c);
 bool moving=speed==speed&&speed>.01f&&speed<100.0f&&x==x&&z==z&&x*x+z*z>.0001f;
 if(moving)++MotionTelemetry.moving;else ++MotionTelemetry.stationary;return moving;
}
static bool PlaneActionReleased(void* weapon){void* zoom=Field<void*>(weapon,0x18c);return zoom&&Field<u32>(zoom,0xc)!=0;}
static bool PlaneAdvanceMotion(PlaneSlot* slot,u32 now,u32 ms,bool moving,bool zoomed){
 if(moving)slot->posePadding[0]=now;
 bool attach=!zoomed&&(moving||(slot->posePadding[0]&&now-slot->posePadding[0]<80));
 slot->gain=Clamp(slot->gain+(attach?(float)ms/234.0f:-(float)ms/156.0f),0,1);return attach;
}
static PlaneSlot* PlaneFind(void* owner){for(u32 i=0;i<8;++i)if(PlaneSlots[i].owner==(u32)owner)return &PlaneSlots[i];return 0;}
struct CrawlBlendStats{char magic[8];u32 directionChanges,entryFrames,exitFrames,lastGainBits,lastDirectionMs,lastMode;};
extern "C" __declspec(dllexport) CrawlBlendStats CrawlBlendTelemetry={{'C','R','B','L','0','0','1','4'}};
static_assert(sizeof(CrawlBlendStats)==32,"blend telemetry ABI");
static void DirectionPose(PlaneSlot* slot,const LM* source,void* weapon,u32 ms,bool active,bool replacement){
 Copy((u32*)slot->pose,(const u32*)source,70*16);if(!replacement){slot->poseReady=0;return;}
 void* comp=Field<void*>(weapon,0x1a4);void* context=comp?Field<void*>(comp,4):0;
 bool direction=active&&context==(void*)DirectionTelemetry.lastContext&&DirectionTelemetry.lastInstance&&DirectionTelemetry.lastA<4&&DirectionTelemetry.lastB<4;
 u32 a=direction?DirectionTelemetry.lastA:slot->directionA,b=direction?DirectionTelemetry.lastB:slot->directionB;
 if(!active||!slot->poseReady){slot->directionMs=120;slot->directionA=a;slot->directionB=b;}
 else if(direction&&(a!=slot->directionA||b!=slot->directionB)){
  Copy((u32*)slot->anchorLocal,(u32*)slot->previousLocal,54*16);slot->directionMs=0;slot->directionA=a;slot->directionB=b;++CrawlBlendTelemetry.directionChanges;
 }
 float blend=Ease((float)slot->directionMs/120.0f);LM invCamera=Inverse(source[0]);
 for(u32 bone=1;bone<=53;++bone){u32 parent=(u32)RootParents[bone];LM local=bone==1?MM(source[bone],invCamera):MM(source[bone],Inverse(source[parent]));
  if(slot->poseReady&&active&&slot->directionMs<120)local=BlendRigid(slot->anchorLocal[bone],local,blend);
  slot->previousLocal[bone]=local;slot->pose[bone]=MM(local,bone==1?source[0]:slot->pose[parent]);
 }
 // Keep the right-hand grip and every independent equipment part rigid while arms crossfade.
 LM grip=MM(source[54],Inverse(source[33]));slot->pose[54]=MM(grip,slot->pose[33]);LM invGun=Inverse(source[54]);
 for(u32 bone=55;bone<70;++bone)if(PlanePartValid(bone,slot->partMask))slot->pose[bone]=MM(MM(source[bone],invGun),slot->pose[54]);
 slot->poseReady=active?1:0;if(slot->directionMs<120)slot->directionMs=slot->directionMs+ms>120?120:slot->directionMs+ms;
 CrawlBlendTelemetry.lastDirectionMs=slot->directionMs;
}
static bool ReplacementReady(void* owner,void* weapon,void* context,u32* parts){
 void* held=0;u32 mode=0;if(!PlaneEligible(owner,held,mode)||held!=weapon||PlaneActionReleased(weapon)||mode!=1)return false;void* comp=Field<void*>(weapon,0x1a4);
 if(!comp||Field<void*>(comp,4)!=context)return false;
 PlaneSlot* slot=PlaneFind(owner);
 // Low 15 bits validate the matrix. High 15 record the exact part setters
 // seen on that pass. A high part index does not prove the lower ones exist.
 if(!slot||slot->pending)return false;
 if(parts)*parts=slot->partMask>>16;
 return slot->weapon==(u32)weapon&&slot->gripTemplate==(u32)Field<void*>(weapon,0x14)&&slot->skeleton==(u32)Field<void*>(owner,0x288)&&slot->definition==Field<u32>((void*)slot->skeleton,8)&&slot->gripContext==(u32)context&&slot->gripValid;
}
#include "crawl_parts.hpp"
static bool ActiveReplacement(void* weapon){
 void* comp=Field<void*>(weapon,0x1a4);void* context=comp?Field<void*>(comp,4):0;if(!context)return false;u32* sentinel=Field<u32*>(context,0x60);if(!sentinel)return false;
 for(u32* node=(u32*)sentinel[0],visits=0;node&&node!=sentinel&&visits<1024;++visits,node=(u32*)node[0]){
  void* instance=(void*)node[2];if(!instance)continue;void* bundle=Field<void*>(instance,8);
  for(u32 i=0;i<CloneCapacity;++i)if(clones[i].context==(u32)context&&bundle==clones[i].bundle&&Field<float>(instance,0x28)*Field<float>(instance,0x24)*Field<float>(instance,0x20)>.00001f)return true;
 }return false;
}
static void RestorePlane(PlaneSlot* slot,LM* source){
 for(u32 i=1;i<=54;++i)Copy((u32*)&source[i],(u32*)&slot->saved[i-1],16);
 // The native component loop converts these local matrices to world matrices.
 // Restore their original uncorrected world pose, not a local matrix in a world slot.
 for(u32 i=55;i<70;++i)if(PlanePartValid(i,slot->partMask)){if(i-54<=slot->partCount)source[i]=MM(slot->saved[i-1],slot->world);else Copy((u32*)&source[i],(u32*)&slot->saved[i-1],16);}
 slot->pending=0;++PlaneTelemetry.restored;
}
// Declining a new frame must not leave the previous private pose displayed.
// Only return our own binding on the current live owner; retained palettes stay allocated.
static void PlaneDecline(void* owner){
 if(!owner||owner!=PlaneActor()||(PlaneThread&&PlaneThread!=ThreadId()))return;
 PlaneSlot* slot=PlaneFind(owner);if(!slot||slot->pending)return;
 slot->gain=0;slot->poseReady=0;slot->tick=0;slot->lastGround=0;
 slot->planeNormal=slot->filteredTarget=V(0,1,0);slot->directionA=slot->directionB=0xffffffff;
 slot->directionMs=120;slot->posePadding[0]=0;slot->partMask=0;
 void* weapon=PlaneWeapon(owner);void* skeleton=Field<void*>(owner,0x288);void* renderer=Field<void*>(owner,0x38);
 if(!weapon||!skeleton||!renderer||!slot->source||!slot->display||slot->weapon!=(u32)weapon||slot->skeleton!=(u32)skeleton||slot->renderer!=(u32)renderer)return;
 if(Field<u32>(skeleton,0x14)!=70||Field<u32>(skeleton,0x10)!=slot->source||!PlaneRenderer(renderer))return;
 if(Field<u32>(renderer,0x178)==70&&Field<u32>(renderer,0x174)==(u32)slot->display)PlaneBind(renderer,(LM*)slot->source);
}
static void __cdecl PlanePre(void* owner){
 SyncCrawlConfig(); ++PlaneTelemetry.preCalls;if(owner&&owner==PlaneActor()){PlaneTelemetry.lastOwner=(u32)owner;void* held=PlaneWeapon(owner);PlaneSlot* cached=PlaneFind(owner);void* heldComp=held?Field<void*>(held,0x1a4):0;u32 heldContext=heldComp?(u32)Field<void*>(heldComp,4):0;if(cached&&(cached->weapon!=(u32)held||cached->gripTemplate!=(u32)(held?Field<void*>(held,0x14):0)||cached->gripContext!=heldContext)){cached->gripValid=0;cached->gripPadding[0]=0;cached->poseReady=0;cached->gain=0;}PlaneTelemetry.lastWeapon=(u32)held;void* sk=Field<void*>(owner,0x288);ProfileTelemetry.lastSkeletonCount=sk?Field<u32>(sk,0x14):0;}
 void* weapon=0;u32 mode=0;
 if(!PlaneEligible(owner,weapon,mode)){PlaneDecline(owner);if(!mode)++PlaneTelemetry.off;else ++PlaneTelemetry.scopeDenied;return;}
 void* skeleton=Field<void*>(owner,0x288);void* renderer=Field<void*>(owner,0x38);PlaneTelemetry.reason=3;
 if(!skeleton||Field<u32>(skeleton,0x14)!=70||!renderer||!PlaneRenderer(renderer)){PlaneDecline(owner);++PlaneTelemetry.rigDenied;return;}
 const CrawlRig rig=CurrentCrawlRig(owner,skeleton);
 if(rig==CrawlRig::Invalid){
  PlaneSlot* stale=PlaneFind(owner);
  if(stale&&!stale->pending&&stale->thread==ThreadId())stale->gripValid=stale->gripPadding[0]=0;
  PlaneDecline(owner);++PlaneTelemetry.rigDenied;return;
 }
 const bool allowReplacement=mode==1&&rig==CrawlRig::Standard;
 LM* source=Field<LM*>(skeleton,0x10);if(!source){PlaneDecline(owner);return;}u32 tid=ThreadId();if(PlaneThread&&PlaneThread!=tid)return;PlaneThread=tid;
 const bool prone=Field<u32>(owner,0x230)==2;
 if(prone&&allowReplacement&&!extrasReady&&ExtraRecoveryAttempts<8){
  u32 retryNow=PlaneTick();if(!ExtraRecoveryAttempts||retryNow-ExtraRecoveryTick>=500){
   ExtraRecoveryTick=retryNow;++ExtraRecoveryAttempts;EnsureExtrasAt(0);
  }
 }
 // Missing replacement resources do not disable the original-animation plane repair.
 PlaneSlot* slot=PlaneFind(owner);if(slot&&slot->pending){++PlaneTelemetry.mismatched;return;}
 if(!slot){
  for(u32 i=0;i<8;++i)if(!PlaneSlots[i].owner){slot=&PlaneSlots[i];break;}
  if(!slot){for(u32 i=0;i<8;++i)if(!PlaneSlots[i].pending&&(!slot||PlaneSlots[i].tick<slot->tick))slot=&PlaneSlots[i];}
  if(!slot){++PlaneTelemetry.poolFull;return;}
  LM* display=PlaneNewDisplay();if(!display)return;
  if(slot->owner)++PlaneLifetimeTelemetry.recycled;
  volatile unsigned char* bytes=(volatile unsigned char*)slot;for(u32 i=0;i<sizeof(PlaneSlot);++i)bytes[i]=0;
  slot->owner=(u32)owner;slot->display=display;
 }
 if(Field<u32>(renderer,0x178)!=70||(Field<u32>(renderer,0x174)!=(u32)source&&Field<u32>(renderer,0x174)!=(u32)slot->display)){PlaneDecline(owner);PlaneTelemetry.reason=4;return;}
 if(slot->definition!=Field<u32>(skeleton,8)||slot->weapon!=(u32)weapon||slot->skeleton!=(u32)skeleton||slot->renderer!=(u32)renderer||slot->gripTemplate!=(u32)Field<void*>(weapon,0x14)||slot->gripContext!=(u32)Field<void*>(Field<void*>(weapon,0x1a4),4)){slot->planeNormal=V(0,1,0);slot->filteredTarget=V(0,1,0);slot->lastGround=0;slot->tick=0;slot->gain=0;slot->poseReady=0;slot->directionA=slot->directionB=0xffffffff;slot->directionMs=120;slot->posePadding[0]=0;slot->gripValid=0;slot->gripPadding[0]=0;}
 for(u32 bone=0;bone<=54;++bone)if(!MV(source[bone])){PlaneDecline(owner);++PlaneTelemetry.matrixDenied;return;}
 // Extras are independent equipment parts. Keep invalid native entries out of our math and transaction.
 slot->partMask=0;for(u32 bone=55;bone<70;++bone)if(MV(source[bone]))slot->partMask|=1u<<(bone-55);
 slot->definition=Field<u32>(skeleton,8);
 // Stock wrist-local tracks cannot replace the short chain. Its native matrices can still move together.
 if(rig==CrawlRig::ShortWrist){slot->gripValid=0;slot->gripPadding[0]=0;}
 if(allowReplacement&&extrasReady&&!slot->gripValid&&!slot->gripPadding[0]){
  void* context=Field<void*>(Field<void*>(weapon,0x1a4),4);
  LM calibrated,fingers[20];slot->gripPadding[0]=1;
  if(CalibrateGrip(context,calibrated,fingers)){slot->grip=calibrated;for(u32 finger=0;finger<20;++finger)slot->fingerLocal[finger]=fingers[finger];slot->gripValid=1;}
 }
 slot->gripContext=(u32)Field<void*>(Field<void*>(weapon,0x1a4),4);slot->gripTemplate=(u32)Field<void*>(weapon,0x14);slot->weapon=(u32)weapon;slot->skeleton=(u32)skeleton;slot->renderer=(u32)renderer;slot->source=(u32)source;
 u32 now=PlaneTick();int ms=slot->tick?(int)(now-slot->tick):16;if(ms<0||ms>50)ms=16;slot->tick=now;
 if(!prone){if(slot->gain>0)++CrawlBlendTelemetry.exitFrames;PlaneDecline(owner);return;}bool attach=PlaneAdvanceMotion(slot,now,(u32)ms,PlaneMoving(weapon),PlaneActionReleased(weapon));
 ++CrawlBlendTelemetry.entryFrames;
 MotionTelemetry.lastAttach=attach?1:0;MotionTelemetry.lastGainBits=*(u32*)&slot->gain;
 float easedGain=Ease(slot->gain);CrawlBlendTelemetry.lastGainBits=*(u32*)&easedGain;CrawlBlendTelemetry.lastMode=mode;
 bool validNormal=false;LV target=V(0,1,0);void* response=Field<void*>(owner,0x48);
 if(response&&Field<u32>(response,0)==0x9179f8&&Field<unsigned char>(response,0xfa)){
  LV sample=Field<LV>(response,0xc4),unit;if(UnitV(sample,unit)&&unit.y>.5f){target=unit;slot->lastGround=now;validNormal=true;}
 }
 if(!slot->lastGround||now-slot->lastGround>180)target=V(0,1,0);else if(!validNormal)target=slot->planeNormal;
 slot->planeNormal=AdvancePlaneNormal(slot->planeNormal,target,slot->filteredTarget,(float)ms*.001f);
 LM world=Field<LM>(owner,0x88);if(!MV(world)){PlaneDecline(owner);++PlaneTelemetry.matrixDenied;return;}LV localNormal=Vector(slot->planeNormal,Inverse(world));
 slot->world=world;
 for(u32 bone=0;bone<70;++bone)if(PlanePartValid(bone,slot->partMask)&&!MV(source[bone])){PlaneDecline(owner);++PlaneTelemetry.matrixDenied;return;}
 Copy((u32*)slot->replacement,(u32*)source,70*16);
 bool replacement=allowReplacement&&extrasReady&&slot->gripValid&&ActiveReplacement(weapon);
 if(mode==1&&!replacement)++PlaneLifetimeTelemetry.fallbackFrames;
 if(replacement){
  for(u32 bone=34;bone<=53;++bone)slot->replacement[bone]=BlendRigid(source[bone],MM(slot->fingerLocal[bone-34],slot->replacement[(u32)RootParents[bone]]),easedGain);
  LM originalGun=source[54],inverseGun=Inverse(originalGun);slot->replacement[54]=BlendRigid(originalGun,MM(slot->grip,source[33]),easedGain);
  for(u32 bone=55;bone<70;++bone)if(PlanePartValid(bone,slot->partMask))slot->replacement[bone]=MM(MM(source[bone],inverseGun),slot->replacement[54]);
 }
 DirectionPose(slot,slot->replacement,weapon,(u32)ms,prone&&attach,replacement);
 if(!PlaneTransform(slot->pose,localNormal,slot->display,easedGain,replacement,slot->partMask)){PlaneDecline(owner);++PlaneTelemetry.matrixDenied;PlaneTelemetry.reason=5;return;}
 slot->gripContext=(u32)Field<void*>(Field<void*>(weapon,0x1a4),4);slot->gripTemplate=(u32)Field<void*>(weapon,0x14);slot->weapon=(u32)weapon;slot->skeleton=(u32)skeleton;slot->renderer=(u32)renderer;slot->source=(u32)source;slot->thread=tid;
 for(u32 i=1;i<=69;++i)Copy((u32*)&slot->saved[i-1],(u32*)&source[i],16);
 slot->partCount=0;slot->pending=(u32)rig;for(u32 i=1;i<=69;++i)if(PlanePartValid(i,slot->partMask))Copy((u32*)&source[i],(u32*)&slot->display[i],16);
 ++PlaneTelemetry.staged;PlaneTelemetry.reason=0;PlaneTelemetry.lastOwner=(u32)owner;PlaneTelemetry.lastWeapon=(u32)weapon;PlaneTelemetry.lastSkeleton=(u32)skeleton;PlaneTelemetry.lastRenderer=(u32)renderer;PlaneTelemetry.lastSource=(u32)source;PlaneTelemetry.lastDisplay=(u32)slot->display;PlaneTelemetry.thread=tid;PlaneTelemetry.lastTick=now;
}
static void __cdecl PlanePost(void* owner){
 ++PlaneTelemetry.postCalls;PlaneSlot* slot=owner?PlaneFind(owner):0;if(!slot||!slot->pending)return;
 if(slot->thread!=ThreadId()){++PlaneTelemetry.mismatched;PlaneTelemetry.reason=7;return;}
 void* skeleton=Field<void*>(owner,0x288);if(skeleton!=(void*)slot->skeleton||Field<u32>(skeleton,0x14)!=70||Field<void*>(skeleton,0x10)!=(void*)slot->source){++PlaneTelemetry.mismatched;PlaneTelemetry.reason=6;return;}
 // Return our temporary matrices even when the rig receipt expired.
 const CrawlRig stagedRig=(CrawlRig)slot->pending;
 LM* source=(LM*)slot->source;Copy((u32*)slot->display,(u32*)source,70*16);RestorePlane(slot,source);
 void* weapon=0;u32 mode=0;void* renderer=Field<void*>(owner,0x38);if(slot->definition!=Field<u32>(skeleton,8)||Field<u32>(owner,0x230)!=2||!PlaneEligible(owner,weapon,mode)||weapon!=(void*)slot->weapon||renderer!=(void*)slot->renderer||!PlaneRenderer(renderer)){PlaneDecline(owner);return;}
 if(CurrentCrawlRig(owner,skeleton)!=stagedRig){
  slot->gripValid=slot->gripPadding[0]=0;
  PlaneDecline(owner);++PlaneTelemetry.rigDenied;PlaneTelemetry.reason=3;return;
 }
 PlaneBind(renderer,slot->display);++PlaneTelemetry.bindings;PlaneTelemetry.reason=0;
}

struct PartStats{char magic[8];u32 calls,redirected,denied,lastOwner,lastRenderer,lastIndex,lastOriginal,lastReplacement;};
extern "C" __declspec(dllexport) PartStats PartTelemetry={{'P','A','R','T','0','0','1','2'}};
static_assert(sizeof(PartStats)==40,"part stats ABI");
static void* __cdecl PlanePartPointer(void* owner,void* renderer,u32 index,void* original){
 ++PartTelemetry.calls;
 PlaneSlot* slot=owner?PlaneFind(owner):0;
 if(!slot||!slot->pending||slot->thread!=ThreadId()||!renderer||index<1||index>15||original!=(void*)((LM*)slot->source+54+index)){
  ++PartTelemetry.denied;return original;
 }
 // Native renderer may retain the matrix address; keep it in owned persistent storage.
 if(index>slot->partCount)slot->partCount=index;
 if(!PlanePartValid(54+index,slot->partMask)){++PartTelemetry.denied;return original;}
 slot->partMask|=1u<<(15+index);
 Copy((u32*)&slot->display[54+index],(u32*)original,16);
 void* replacement=&slot->display[54+index];++PartTelemetry.redirected;
 PartTelemetry.lastOwner=(u32)owner;PartTelemetry.lastRenderer=(u32)renderer;PartTelemetry.lastIndex=index;PartTelemetry.lastOriginal=(u32)original;PartTelemetry.lastReplacement=(u32)replacement;
 return replacement;
}
#ifndef PLANE_PART_CONTINUATION
#define PLANE_PART_CONTINUATION 061F9BEh
#endif
extern "C" __declspec(dllexport,naked) void PlanePartHook(){__asm{
 pushfd
 pushad
 mov ebx,esp
 sub esp,528
 and esp,-16
 fxsave [esp]
 mov eax,[ebx+8]
 push dword ptr [eax+8]
 push dword ptr [ebx]
 push dword ptr [ebx+16]
 push dword ptr [ebx+4]
 call PlanePartPointer
 add esp,16
 mov [ebx+24],eax
 fxrstor [esp]
 mov esp,ebx
 popad
 popfd
 mov eax,[ebx]
 push PLANE_PART_CONTINUATION
 ret
}}
#ifndef PLANE_PRE_CONTINUATION
#define PLANE_PRE_CONTINUATION 061F83Dh
#endif
#ifndef PLANE_POST_CONTINUATION
#define PLANE_POST_CONTINUATION 061F9D3h
#endif
extern "C" __declspec(dllexport,naked) void PlanePreHook(){__asm{
 pushfd
 pushad
 mov ebx,esp
 sub esp,528
 and esp,-16
 fxsave [esp]
 push esi
 call PlanePre
 add esp,4
 fxrstor [esp]
 mov esp,ebx
 popad
 popfd
 mov ecx,[esi+2b8h]
 push PLANE_PRE_CONTINUATION
 ret
}}
extern "C" __declspec(dllexport,naked) void PlanePostHook(){__asm{
 pushfd
 pushad
 mov ebx,esp
 sub esp,528
 and esp,-16
 fxsave [esp]
 push esi
 call PlanePost
 add esp,4
 fxrstor [esp]
 mov esp,ebx
 popad
 popfd
 pop edi
 pop esi
 pop ebx
 mov esp,ebp
 pop ebp
 push PLANE_POST_CONTINUATION
 ret
}}
