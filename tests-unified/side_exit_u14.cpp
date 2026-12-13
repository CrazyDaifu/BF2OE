// Focused U14 fixture. Native sampling/asset IO are explicit synthetic adapters.
#include <cstdio>
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <intrin.h>
#include <initializer_list>
typedef unsigned int u32;typedef unsigned char u8;
template<class T>T field(void* p,u32 n){return *(T*)((u8*)p+n);}
template<class T>T method(void* p,u32 n){return field<T>(field<void*>(p,0),n); }
template<class T>T& slot(void* p,u32 n){return *(T*)((u8*)p+n);}
#include "../work/native/action_core/UniversalRigidPose.h"
static u8 actor[1024],weapon[1024],ac[64],ctx[256],factory[64],skel[128],pose[70*72],defs[70*36],z[96],templ[64],root[96],still[96],zoomNode[96],transition[96],idle[96],animation[128],idleAnimation[128],rootHead[24],idleHead[24],rootNode[24],idleNode[24],listHead[24],listNodes[3][24],instances[3][96],packet[512],ring[128],foreign[128];
static void *rootChildren[2],*zoomChildren[1],*rootBundles[1],*idleBundles[1];static float factors[2]={0,.6f};
static void (*fixturePoseQueue)(void*,void*)=0;
static u32 now=100,checks=0,queueCalls=0,originalCalls=0;static float queuedTime,queuedWeight,queuedFactor,fovTarget,fovDuration;static void* queuedAsset;static bool live=true,dedicated=false,gesture=false,alive=true,holster=false,nativeEarlyReturn=false;
struct {u32 aimModeSwitch,defaultSideLoweringMm,defaultSideMaxMagnificationPermille,defaultSideRollMilliDegrees,slideEnabled,equipmentLifecycle,genericHolsterEnabled,defaultSideHorizontalMm;u32 genericHolsterDurationMs,genericHolsterPitchMilliDegrees,genericHolsterAdsRollMilliDegrees,genericHolsterScreenRollMilliDegrees,genericHolsterLoweringMm,genericHolsterRetreatMm,genericHolsterRotationLeadPercent,genericHolsterLoweringExponent,genericHolsterRetreatExponent;u32 defaultSideDirectionLimitEnabled,defaultSideDirectionLimitMilliDegrees;}RuntimeConfig={1,50,1500,5000,1,1,1,0,600,20000,20000,13000,650,280,22,3,2,0,4000};
struct ActionOwnerSession {void* actor;void* weapon;bool valid;void* context;};
static void ActionOwnerClear(ActionOwnerSession& s){s=ActionOwnerSession();}
static bool ActionOwnerCapture(ActionOwnerSession& s,void* a,void* w){s.actor=a;s.weapon=w;s.valid=live;s.context=ctx;return live;}
static bool ActionOwnerLive(const ActionOwnerSession& s,void* a,void* w){return live&&s.valid&&s.actor==a&&s.weapon==w;}
typedef ActionOwnerSession ActionBareOwner;static void ActionBareClear(ActionBareOwner& s){ActionOwnerClear(s);}static bool ActionBareCapture(ActionBareOwner& s,void*a,void*w){return ActionOwnerCapture(s,a,w);}static bool ActionBareLive(const ActionBareOwner& s,void*a,void*w){return ActionOwnerLive(s,a,w);}
static bool GenericHolsterDisplayOwns(void*,void*);
static bool NativeIdentityLive(void* x,void* y){return live&&x==y;}
static void AimModeNotifyGuiIndex(){}
static void* local_actor(){return actor;}static void* inspect_weapon(void*){return weapon;}static u32 clock_ms(){return now;}
static u32 fixtureThread=1;static u32 __stdcall tid(){return fixtureThread;}
static void __fastcall sample(void*,void*,void* asset,float time,float weight,float factor){++queueCalls;queuedAsset=asset;queuedTime=time;queuedWeight=weight;queuedFactor=factor;}
extern "C" unsigned int __cdecl NativeTransitionChooseWeightBits(void*);
static void __fastcall original(void* instance,void*,void* output){
 if((u8*)instance>=instances[0]&&(u8*)instance<instances[0]+sizeof(instances)){++originalCalls;if(!fixturePoseQueue)return;}
 u32 selectedBits=NativeTransitionChooseWeightBits(instance);if(selectedBits!=slot<u32>(instance,0x28))std::exit(9);
 if(nativeEarlyReturn)return;
 // Explicit native-call adapter. Real B420 record/window/fade execution is a
 // separate Unicorn replay; this adapter checks only the production snapshot.
 void* bundle=slot<void*>(instance,8);void* record=slot<void*>(instance,0);
 queuedAsset=slot<void*>(record,12);queuedTime=slot<float>(instance,0x10)-slot<float>(record,8);
 if(slot<u8>(bundle,0x2c))queuedTime=slot<float>(bundle,0x1c)-queuedTime;
 queuedWeight=slot<float>(instance,0x28)*slot<float>(instance,0x24)*slot<float>(instance,0x20);queuedFactor=1;++queueCalls;if(fixturePoseQueue)fixturePoseQueue(instance,output);
}
static int __stdcall fixtureQpf(long long* p){*p=1000000;return 1;}
static long long fixtureHighResolution=-1;static bool fixtureCounterOk=true;
static int __stdcall fixtureQpc(long long* p){*p=fixtureHighResolution>=0?fixtureHighResolution:(long long)now*1000;return fixtureCounterOk;}
template<class T>T engine(u32 va){static void* qpf=(void*)&fixtureQpf;static void* qpc=(void*)&fixtureQpc;if(va==0x87f120)return (T)&qpf;if(va==0x87f124)return (T)&qpc;static void* threadFn=(void*)&tid;if(va==0x87f104)return (T)&threadFn;if(va==0x7f5690)return (T)&sample;if(va==0x7fe200)return (T)&original;return (T)va;}
namespace LocalInfantryAccess {static void* currentLocalPlayer(){return foreign;}static bool aliveAndControlled(void*){return alive;}}
namespace PlayerFovAccess {static bool validPlayerFovPath(void*){return true;}static float resolveNativeFov(void*,float f){return f?f:1.2f;}}
namespace SlideP1 {enum {Active=2};struct{u32 mode;void *actor,*weapon;u32 activeAt;}state={0};static u32 durationMs(){return 1200;}}namespace DiveP0{struct{u32 active;}state={0};}
static bool mcx_live(void*){return dedicated;}static bool mcx_fov_scope(void*){return dedicated;}static u32 mcx_variant(void*){return 0;}static bool McxM3PresentationSide(void*,bool s){return s;}
struct{void *actor,*weapon,*context,*root;u32 checked;}aim_mode_switch_state={actor,weapon,ctx,root,1};static ActionOwnerSession aim_switch_owner={actor,weapon,true};
static u32 zoom_level_count(void*){return 2;}
static bool DefaultSideMapFov(void*,float&,float&);static bool DefaultSideFovHandover();
extern "C" void __fastcall SlideP1PlayerFov(void*,void*,float,float);
#include "profile_disabled_fov_fixture.h"
#include "../work/native/action_core/UnifiedAimFov.h"
extern "C" void __fastcall SlideP1PlayerFov(void* p,void*,float target,float duration){UnifiedAimMapFov(p,target,duration);fovTarget=target;fovDuration=duration;}
struct AimModeContract{void* context;};static bool aim_mode_capability(void*,AimModeContract&){return dedicated;}
static u8 normalNode[96],hipStill[96],adsFire[96],hipFire[96],adsMove[96],hipMove[96];
static void* registeredHip=0;static u8 registeredTable[16];
static void* aim_mode_named_object(void* table,const char* n){if(table==registeredTable)return !std::strcmp(n,"still")?registeredHip:0;return !std::strcmp(n,"root")?root:!std::strcmp(n,"zoom_still")?still:!std::strcmp(n,"zoom")?zoomNode:!std::strcmp(n,"normal")?normalNode:!std::strcmp(n,"still")?hipStill:0;}
static bool RootSkeletonProfile(void* s){return s&&slot<u32>(s,0x14)==70;}
static bool aim_mode_input_allowed(void*,void*,void*){return slot<u32>(z,12)!=0;}
static bool EquipmentReloadBlockedFor(void*,void*){return holster;}
struct AimModeMemorySlot{u32 side,variant,defaultSide;};static AimModeMemorySlot rememberedDefault={0};static bool hasRemembered=false;
static AimModeMemorySlot* aim_memory_find(void*){return hasRemembered?&rememberedDefault:0;}static AimModeMemorySlot* aim_memory_store_slot(void*){hasRemembered=true;return &rememberedDefault;}
static bool SlideSideDefaultOwns();static float SlideSideDefaultPhase(float);static float SlideSideDefaultLowering(float);static void SlideSideDefaultUserEdge();static void SlideSideObserveAction(void*);
static struct{void *context,*weapon,*bundle;u32 stage,work,variant,presentSide,hudSide,gestureDown,keyDown;}mcx_m3={0};
static bool mcx_deploy_pending(void*){return false;}static bool mcx_start(u32,u32,u32,bool){return false;}
static void* mcx_named(void*,const char* n,bool=false){return std::strstr(n,"tozoom")?transition:registeredHip;}
#include "slide_pose_profile_disabled_fixture.h"
#include "../work/native/action_core/DefaultSideInput.h"
static bool protectedReload=false;static bool playing_reload(void*){return protectedReload;}
static void aim_mode_sync_entry(){}
#include "../work/native/action_core/SlideSidePresentation.h"
static u32 RootBytesHash(const u8* p,u32 n){u32 h=2166136261u;while(n--)h=(h^*p++)*16777619u;return h;}
#include "../work/native/action_core/UnifiedDisplayScope.h"
static void RootLocalRestoreOwned(void*){}
static bool GestureOwnsPresentation(){return gesture;}static void* RootHierarchyReturnAddress=(void*)0x1234;
static bool (*fixtureReadAsset)(void*,u32,u32,PoseMatrix*)=0;
static bool RootReadAssetFrame(void* asset,u32 bone,u32 frame,PoseMatrix* out){if(fixtureReadAsset)return fixtureReadAsset(asset,bone,frame,out);if(slot<void*>(asset,0x30)&&(slot<u32>(asset,0x34)<bone||slot<unsigned short*>(asset,0x30)[bone]==65535))return false;*out=PoseIdentity();if(asset==animation&&bone){out->a[12]=(float)frame*.01f;out->a[14]=(float)bone*.001f;}return true;}
static PoseMatrix RootArmInterpolate(const PoseMatrix& a,const PoseMatrix& b,float t){PoseMatrix out=PoseFromQuat(PoseSlerp(PoseFromMatrix(a),PoseFromMatrix(b),t));for(u32 i=12;i<15;i++)out.a[i]=a.a[i]+(b.a[i]-a.a[i])*t;return out;}
static struct {u32 active;void* skeleton;}root_temporary={0};
static float RootSmooth(float x){if(x<0)x=0;if(x>1)x=1;return x*x*(3-2*x);}
static u32 RootReloadBlendMs(){return 180;}
static bool mechanicalPresentation=false;static bool DefaultSideMechanicalPresentation(void*){return mechanicalPresentation;}
#include "../work/native/action_core/GenericHolsterPresentation.h"
static void* RootNamedTrigger(void*,const char*){return still;}
#include "../work/native/action_core/DefaultSidePresentation.h"
static u32 image_base(){return 0x400000;}
static u32 NativeFirstPersonTransitionMode=1;
namespace OwnedMotion {enum{Required=1};struct Input{void *actor,*weapon,*context,*skeleton,*pose,*definition;u32 proof,thread;};}
namespace MotionDiagnostic {
static u32 Thread(){return 1;}
static OwnedMotion::Input Input(u32 thread,void* context,void* skeleton=0){OwnedMotion::Input in={actor,weapon,context,skeleton?skeleton:skel,pose,defs,1,thread};return in;}
}
extern "C" unsigned int __cdecl NativeTransitionChooseWeightBits(void* instance){return field<u32>(instance,0x28);}

static void ck(bool ok,const char* label){++checks;if(!ok){std::printf("FAIL %s\n",label);std::exit(2);}}
static bool near(float a,float b){return std::fabs(a-b)<.00001f;}
static void list(unsigned n){slot<void*>(ctx,0x60)=listHead;slot<u32>(ctx,0x64)=n;slot<void*>(listHead,0)=n?listNodes[0]:listHead;for(unsigned i=0;i<n;i++){slot<void*>(listNodes[i],0)=i+1<n?listNodes[i+1]:listHead;slot<void*>(listNodes[i],8)=instances[i];}}
static void bundle(u8* b,u8* h,u8* n,u8* a){slot<void*>(b,4)=h;slot<u32>(b,8)=1;slot<float>(b,0x1c)=.4f;slot<void*>(h,0)=n;slot<void*>(h,4)=n;slot<void*>(n,0)=h;slot<void*>(n,12)=a;slot<u8>(a,0)=1;slot<float>(a,8)=.4f;slot<unsigned short>(a,0x3c)=8;}

static bool McxM3HudSide(void*,bool s){return s;}
#pragma once
// Test presentation rule for the existing native index53 AimPoint reticle.
// The native update still chooses equipment/zoom HUD; only its final output is
// filtered. Do not change WeaponHud templates shared by other actors.
static bool UnifiedSideHud(){
 if(!RuntimeConfig.aimModeSwitch)return false;if(DefaultSideHud())return true;
 void *p,*a,*w,*c,*z;AimModeContract contract;
 return AimFovBinding(p,a,w,c,z)&&field<u32>(z,0xc)&&aim_mode_capability(w,contract)&&contract.context==c&&McxM3HudSide(c,(field<u32>(c,8)&16)!=0);
}
struct SideConsumerDebugData {volatile u32 hudHip,hudNative,filtered,lastNativeIndex,lastChosenIndex,movementHip,movementNative;};
extern "C" SideConsumerDebugData SideConsumerDebug={0};
static u32 SideHipHudIndex(u32 fallback){
 void* a=local_actor();void* w=a?inspect_weapon(a):0;void* hud=w?field<void*>(w,0x5c):0;
 void* vt=hud?field<void*>(hud,0):0;if(!vt||!field<void*>(vt,0x38))return fallback;
 typedef u32 (__thiscall* Index)(void*,u32);return method<Index>(hud,0x38)(hud,0);
}
extern "C" u32 __cdecl AimModeFilterGuiIndex(u32 nativeIndex){
 if(UnifiedSideHud()){u32 hip=SideHipHudIndex(nativeIndex);++SideConsumerDebug.filtered;SideConsumerDebug.lastNativeIndex=nativeIndex;SideConsumerDebug.lastChosenIndex=hip;return hip;}
 if((nativeIndex!=53 && nativeIndex!=3620)||!RuntimeConfig.aimModeSwitch)return nativeIndex;
 void *p,*a,*w,*c,*z;if(!AimFovBinding(p,a,w,c,z))return nativeIndex;
 if(nativeIndex==3620) {
  // MCX contract marker: scoped to this weapon's live animation owner.
  void* owner=field<void*>(c,0x48);
  void* bundles=owner?field<void*>(owner,8):0;
  if(!bundles || !aim_mode_named_object(bundles,"ac_variant_hip_base"))return nativeIndex;
  return McxM3HudSide(c,(field<u32>(c,8)&16)!=0)?4:3620;
 }
 return (field<u32>(c,8)&16)?nativeIndex:52;
}
// Actual weapon-HUD consumer chooses HIP before the GUI tree/2D overlay
// selection; the real weapon zoom and its accuracy consumers are untouched.
extern "C" u32 __fastcall SideWeaponHudIndex(void* hud,void*,u32 alt){
 void* a=local_actor();void* w=a?inspect_weapon(a):0;bool side=UnifiedSideHud()&&w&&field<void*>(w,0x5c)==hud;
 typedef u32 (__thiscall* Index)(void*,u32);u32 native=method<Index>(hud,0x38)(hud,side?0:alt);
 if(side){++SideConsumerDebug.hudHip;SideConsumerDebug.lastNativeIndex=native;SideConsumerDebug.lastChosenIndex=native;return native;}
 ++SideConsumerDebug.hudNative;return native;
}

static u8 hipBundle[96],hipHead[24],hipRecord[24],hipAsset[128];
static u8 af[96],hf[96],am[96],hm[96],heads[4][24],records[4][24],assets[4][128];
static unsigned short maps[70];
static void* zoomKids[3],*hipKids[3],*bs[6][1];
static void node(void* p,u32 vt,void** b,void** children,u32 n){slot<u32>(p,0)=vt;slot<void*>(p,8)=b;slot<void*>(p,12)=b?b+1:0;slot<void*>(p,0x18)=children;slot<void*>(p,0x1c)=children?children+n:0;}
static void frame(float fire,float walk){
 for(u32 i=0;i<70;i++){PoseMatrix m=PoseIdentity();if(i==54)m.a[13]=fire;if(i==1)m.a[12]=walk;std::memcpy(pose+i*72,&m,64);}
}
int main(){
 slot<void*>(actor,0x288)=skel;slot<void*>(weapon,0x1a4)=ac;slot<void*>(weapon,0x18c)=z;slot<u8>(weapon,0x1cc)=1;
 slot<u32>(ac,0)=0x8f6ca0;slot<void*>(ac,4)=ctx;slot<void*>(ctx,0x48)=factory;slot<void*>(factory,4)=foreign;
 slot<void*>(skel,4)=pose;slot<void*>(skel,8)=defs;slot<u32>(skel,0x14)=70;frame(0,0);
 slot<u32>(z,0)=0x8f58f8;slot<u32>(z,12)=1;slot<void*>(z,0x20)=templ;slot<void*>(templ,0x18)=factors;
 bundle(transition,rootHead,rootNode,animation);bundle(idle,idleHead,idleNode,idleAnimation);bundle(hipBundle,hipHead,hipRecord,hipAsset);
 registeredHip=hipBundle;slot<void*>(factory,8)=registeredTable;slot<void*>(hipAsset,0x30)=maps;slot<u32>(hipAsset,0x34)=69;slot<u32>(hipAsset,0x28)=70;
 slot<u32>(animation,0x28)=70;slot<void*>(animation,0x30)=maps;slot<u32>(animation,0x34)=69;for(u32 i=0;i<70;i++)maps[i]=(unsigned short)i;
 u8* bundles[]={af,hf,am,hm};for(u32 i=0;i<4;i++)bundle(bundles[i],heads[i],records[i],assets[i]);
 rootChildren[0]=zoomNode;rootChildren[1]=normalNode;rootBundles[0]=transition;idleBundles[0]=idle;
 zoomKids[0]=still;zoomKids[1]=adsFire;zoomKids[2]=adsMove;hipKids[0]=hipStill;hipKids[1]=hipFire;hipKids[2]=hipMove;
 bs[0][0]=hipBundle;bs[1][0]=af;bs[2][0]=hf;bs[3][0]=am;bs[4][0]=hm;
 node(root,0x941610,rootBundles,rootChildren,2);slot<u32>(root,0x30)=4;
 node(zoomNode,0x941c60,0,zoomKids,3);node(normalNode,0x941c60,0,hipKids,3);
 node(still,0x941cb0,idleBundles,0,0);node(hipStill,0x941cb0,bs[0],0,0);
 node(adsFire,0x941408,bs[1],0,0);node(hipFire,0x941408,bs[2],0,0);slot<u32>(adsFire,0x30)=slot<u32>(hipFire,0x30)=1;
 node(adsMove,0x941468,bs[3],0,0);node(hipMove,0x941468,bs[4],0,0);
 DefaultSideContract cap;ck(DefaultSideCapability(weapon,cap),"known graph capability");ck(cap.pairCount==4,"transition/base/fire/move pairs");

 for(u32 i=0;i<3;i++){slot<int>(instances[i],0x44)=-1;slot<int>(instances[i],0x48)=-1;slot<float>(instances[i],0x28)=.5f;slot<float>(instances[i],0x24)=.8f;slot<float>(instances[i],0x20)=.75f;}
 list(3);slot<void*>(instances[0],0)=idleNode;slot<void*>(instances[1],0)=records[0];slot<void*>(instances[2],0)=records[2];slot<void*>(instances[0],8)=idle;slot<void*>(instances[0],12)=still;
 slot<void*>(instances[1],8)=af;slot<void*>(instances[1],12)=adsFire;slot<float>(instances[1],0x10)=.12f;
 slot<void*>(instances[2],8)=am;slot<void*>(instances[2],12)=adsMove;slot<float>(instances[2],0x10)=.27f;
 ck(DefaultSideInput(ring,packet,actor,weapon,false,false),"bind");

 // Explicit deterministic timestamps cross an endpoint BETWEEN samplers,
 // then again between post-blend retarget and lowering. No game is executed.
 for(u32 ads=0;ads<=1;ads++)for(u32 gap=1;gap<=9;gap++){
  default_side.motion.initialized=true;default_side.motion.side=false;default_side.owns=1;
  default_side.motion.phase=ads?.999f:.001f;default_side.motion.lowering=.002f;default_side.motion.offset=DefaultSidePolicy::OffsetEase(default_side.motion.lowering);default_side.motion.offsetPerEase=1;
  default_side.motion.target=ads?1:0;default_side.motion.lowerPerPhase=2;
  default_side.motion.stamp=now;slot<u32>(z,12)=ads;
  u8 originalInstances[sizeof(instances)];std::memcpy(originalInstances,instances,sizeof(instances));
  DefaultSidePassBegin(ctx);float phase=default_side.motion.phase,lower=default_side.motion.lowering;
  u32 count=DefaultSideDebug.sampled;
  DefaultSideInstanceApply(instances[0],0,skel);now+=gap;
  DefaultSideInstanceApply(instances[1],0,skel);now+=gap;
  DefaultSideInstanceApply(instances[2],0,skel);DefaultSidePassEnd();
  ck(DefaultSideDebug.sampled==count+3,"all three contributions use one exit state across clock tick");
  ck(near(default_side.motion.phase,phase),"sampling does not independently retire exit");
  ck(!std::memcmp(originalInstances,instances,sizeof(instances)),"native event clocks/weights untouched");
  frame(.02f,.03f);u8 raw[sizeof(pose)];std::memcpy(raw,pose,sizeof(pose));
  DisplayPoseBegin(skel);u32 retargets=DefaultSideDebug.retargeted;
  DefaultSideRetarget(skel,actor,0x1234);
  ck(DefaultSideDebug.retargeted==retargets+1,"mapped batch always receives same-state basis change");
  ck(near(slot<float>(pose,72+12*4),.03f+(phase<=.5f?.07f*phase*DefaultSideMappedWeight():.07f*phase-.07f*(1-DefaultSideMappedWeight()))),"root authored phase matches sample snapshot");
  now+=gap;ck(near(DefaultSidePresentationLowering(),lower),"lowering same state after later clock tick");
  DefaultSideDisplay(skel,actor,0x1234);DisplayPoseEnd(skel);
  ck(!std::memcmp(raw,pose,sizeof(pose)),"all borrowed locals restored");
  DefaultSidePassBegin(ctx);ck(default_side.motion.phase==(ads?1:0)&&!default_side.owns,"next batch retires at endpoint");
  count=originalCalls;DefaultSideInstanceApply(instances[0],0,skel);DefaultSidePassEnd();
  ck(originalCalls==count+1,"endpoint batch wholly native, no stale mapping");
 }
 // Reversal affects the next transaction, never half of an existing one.
 for(u32 ads=0;ads<=1;ads++){
  slot<u32>(z,12)=ads;default_side.owns=1;default_side.motion.side=false;
  default_side.motion.phase=.4f;default_side.motion.target=ads?1:0;
  default_side.motion.lowering=.8f;default_side.motion.offset=DefaultSidePolicy::OffsetEase(default_side.motion.lowering);default_side.motion.offsetPerEase=1;default_side.motion.stamp=now;
  DefaultSidePassBegin(ctx);DefaultSideInstanceApply(instances[0],0,skel);
  default_side.motion.side=true;slot<u32>(z,12)=1;now+=20;
  DefaultSideInstanceApply(instances[1],0,skel);DefaultSidePassEnd();
  frame(0,0);DisplayPoseBegin(skel);DefaultSideRetarget(skel,actor,0x1234);
  ck(near(DefaultSidePresentationPhase(),.4f),"mid-batch reversal cannot split pose transaction");DisplayPoseEnd(skel);
  DefaultSidePassBegin(ctx);ck(default_side.motion.phase>.4f&&default_side.motion.phase<=.5f,"next transaction advances reversed target");DefaultSidePassEnd();
 }

 // Mechanical reload consumes the batch receipt before asking for a SIDE
 // reference. That ordering must not discard the captured visual phase.
 default_side.motion.side=true;default_side.motion.phase=.6f;default_side.motion.lowering=.8f;default_side.motion.offset=DefaultSidePolicy::OffsetEase(default_side.motion.lowering);default_side.motion.offsetPerEase=1;
 default_side.motion.target=.5f;default_side.motion.stamp=now;default_side.owns=1;
 DefaultSidePassBegin(ctx);DefaultSideInstanceApply(instances[0],0,skel);DefaultSidePassEnd();
 frame(0,0);DisplayPoseBegin(skel);ck(DefaultSideMechanicalBatchReady(skel,pose),"mechanical batch receipt");
 now+=40;PoseMatrix reference;ck(DefaultSideReference(ctx,&reference),"mechanical reference after receipt consumption");
 ck(near(DefaultSidePresentationPhase(),.6f),"mechanical reference preserves batch phase");
 fixtureThread=2;ck(!DefaultSideVisualLatched(),"other thread cannot borrow visual latch");fixtureThread=1;DisplayPoseEnd(skel);
 frame(0,0);DisplayPoseBegin(skel);ck(!DefaultSideVisualLatched(),"later hierarchy without fresh batch cannot reuse consumed latch");DisplayPoseEnd(skel);
 // Even an unconsumed ready receipt cannot move a captured state into a
 // second hierarchy after its first hierarchy already used the latch.
 DefaultSidePassBegin(ctx);DefaultSidePassEnd();DisplayPoseBegin(skel);
 ck(DefaultSideVisualLatched(),"first hierarchy binds unconsumed snapshot");DisplayPoseEnd(skel);
 DisplayPoseBegin(skel);ck(!DefaultSideVisualLatched()&&!DefaultSideMechanicalBatchReady(skel,pose),"unconsumed snapshot cannot bind a later hierarchy");DisplayPoseEnd(skel);
 // Nested context sampling remains fail-closed for whole-pose retarget.
 DefaultSidePassBegin(ctx);DefaultSidePassBegin(ctx);DefaultSidePassEnd();DefaultSidePassEnd();
 frame(0,0);DisplayPoseBegin(skel);u32 previous=DefaultSideDebug.retargeted;DefaultSideRetarget(skel,actor,0x1234);
 ck(DefaultSideDebug.retargeted==previous,"nested pass rejects retarget");DisplayPoseEnd(skel);
 // The dedicated MCX slide overlay shares the snapshot, but remains entirely
 // display-only. Its native contribution never becomes a HIP replacement.
 default_side.presentationOnly=1;dedicated=true;default_side.owns=0;slot<u32>(z,12)=1;
 slide_side.owner=default_side.owner;slide_side.actor=actor;slide_side.weapon=weapon;slide_side.context=ctx;slide_side.kind=1;slide_side.generation=default_side.generation;
 slide_side.releasing=1;slide_side.exitPhase=.5f;slide_side.exitLower=1;slide_side.exitOffset=1;slide_side.exitAt=now;
 default_side.motion.phase=1;default_side.motion.lowering=0;default_side.motion.offset=DefaultSidePolicy::OffsetEase(default_side.motion.lowering);default_side.motion.offsetPerEase=1;
 DefaultSidePassBegin(ctx);u32 count=originalCalls;DefaultSideInstanceApply(instances[0],0,skel);now+=50;DefaultSidePassEnd();
 frame(0,0);DisplayPoseBegin(skel);DefaultSideRetarget(skel,actor,0x1234);
 ck(originalCalls==count+1,"dedicated slide never replaces native instance sample");
 ck(near(DefaultSidePresentationPhase(),.5f)&&near(DefaultSidePresentationLowering(),1),"dedicated slide uses one captured phase/lowering pair");DisplayPoseEnd(skel);
 DefaultSidePassBegin(ctx);ck(default_side_pass.phase>.5f&&default_side_pass.lowering<1,"dedicated next batch continues exit");DefaultSidePassEnd();
 ++default_side.generation;DisplayPoseBegin(skel);ck(!DefaultSideVisualLatched(),"generation invalidates old snapshot");DisplayPoseEnd(skel);
 std::printf("SIDE_EXIT_U14_CHECKS=%u\n",checks);return 0;
}
