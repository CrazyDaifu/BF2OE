// Production logic is extracted into this synthetic engine fixture.
#include <array>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <map>
#include <stdexcept>

#ifdef _MSC_VER
#include <intrin.h>
#else
#define __cdecl
#define __stdcall
#define __thiscall
#define __fastcall
static long _InterlockedExchange(volatile long* cell,long value){
    long previous=*cell;
    *cell=value;
    return previous;
}
static long _InterlockedCompareExchange(volatile long* cell,long value,long compare){
    long previous=*cell;
    if(previous==compare)*cell=value;
    return previous;
}
#endif

using u8=unsigned char;
using u32=uint32_t;
using PtrMethod=void* (*)(void*);
using IntMethod=int (*)(void*);

namespace PresentationTime {
struct State {u32 started;};
static void Begin(State& state,u32 now,u32,bool){state.started=now;}
}
struct Config {
    u32 magic,version,radialGestureEnabled,adsMode,adsPercent;
} RuntimeConfig;
static const u32 RuntimeConfigVersion=131;
@@MODE@@
@@ENABLED@@
@@DEADLINES@@

struct Key {
    uintptr_t object;
    int offset;
    bool operator<(const Key& other) const{
        return object<other.object||(object==other.object&&offset<other.offset);
    }
};
static std::map<Key,std::array<uint64_t,8>> memory;
template<class T> T& field(void* p,int offset){
    return *reinterpret_cast<T*>(memory[{reinterpret_cast<uintptr_t>(p),offset}].data());
}
static int objects[40];
static void* actor=&objects[0];
static void* weapon=&objects[1];
static void* animation=&objects[2];
static void* context=&objects[3];
static void* zoom=&objects[4];
static void* skeleton=&objects[5];
static void* player=&objects[6];
static void* manager=&objects[7];
static int equipmentTemplateObjects[3];
static void* heldTemplate=&equipmentTemplateObjects[0];
static void* heldTemplateTable=&equipmentTemplateObjects[1];
static void* heldName=&equipmentTemplateObjects[2];
static void* ammo=&objects[8];
static void* definition=&objects[9];
static void* response=&objects[10];
static void* other=&objects[11];
static void* head=&objects[12];
static void* currentActor=actor;
static void* currentWeapon=weapon;
static bool controlled=true,alive=true,airborne=false,swimming=false,profileOkay=true;
static bool selectionBusy=false,fireBusy=false,holster=false,inspectQueued=false,inspectStill=false;
static bool throwEquipment=false,throwIdle=true,vaulting=false;
static u32 now=100,nativeAge=1;
static u32 animationMovementCalls=0;
static float seenSpeed=0,seenDt=0,seenDirection[3]={};
static void* seenAngular=nullptr;
static const float normalSpeed[]={0,1,2,3.9f,6.3f};
static int checks=0;

static void check(bool value,const char* why){
    ++checks;
    if(!value)throw std::runtime_error(why);
}
static void* local_actor(){return currentActor;}
static void* inspect_weapon(void*){return currentWeapon;}
static void* getPlayer(void*){return player;}
static void* getTemplateName(void*){return heldName;}
static void poseTemplate(const char* name){
    field<void*>(weapon,0x14)=heldTemplate;
    field<void*>(heldTemplate,0)=heldTemplateTable;
    field<void*>(heldTemplateTable,0x28)=reinterpret_cast<void*>(&getTemplateName);
    field<const char*>(heldName,4)=name;
    field<u32>(heldName,0x14)=static_cast<u32>(std::strlen(name));
    field<u32>(heldName,0x18)=31;
}
static u32 clock_ms(){return now;}
static u32 physicalThread=7;
static u32 GestureThread(){return physicalThread;}

#ifdef _MSC_VER
static void __fastcall nativeMovement(void* ctx,void*,float dt,void* direction,float speed,void* angular){
#else
static void nativeMovement(void* ctx,float dt,void* direction,float speed,void* angular){
#endif
    ++animationMovementCalls;
    seenSpeed=speed;
    seenDt=dt;
    seenAngular=angular;
    std::memcpy(seenDirection,direction,sizeof(seenDirection));
    field<float>(ctx,0x20)=speed;
}
#ifdef _MSC_VER
static bool __fastcall nativeLimits(void* trigger,void*,float speed){
#else
static bool nativeLimits(void* trigger,float speed){
#endif
    void* descriptor=field<void*>(trigger,0x30);
    return descriptor&&speed>=field<float>(descriptor,0)&&speed<=field<float>(descriptor,4);
}
template<class T> T engine(uintptr_t address){
    if(address==0xa08f60)address=reinterpret_cast<uintptr_t>(&manager);
    if(address==0x9ec428)address=reinterpret_cast<uintptr_t>(normalSpeed);
    if(address==0x7fe720)address=reinterpret_cast<uintptr_t>(&nativeLimits);
    if(address==0x7f6370)address=reinterpret_cast<uintptr_t>(&nativeMovement);
    return reinterpret_cast<T>(address);
}
template<class T> T method(void*,int slot){
    if(slot==0x6c)return engine<T>(0x7fe720);
    if(slot==0x28)return reinterpret_cast<T>(&getTemplateName);
    return reinterpret_cast<T>(&getPlayer);
}

namespace LocalInfantryAccess {
static void* currentLocalPlayer(){return player;}
static bool aliveAndControlled(void* a){return a&&a==currentActor&&alive&&controlled;}
}
namespace PhysicsAccess {
static bool swim(void*,void*){return swimming;}
}
namespace SlideP1 {
enum {Idle,Active};
struct {u32 mode;} state={};
static bool visualIdleForContext(void*){return false;}
}
namespace DiveP0 {
struct {bool active;} state={};
}
namespace VaultPresentation {
static bool owns(u32){return vaulting;}
static bool usesThrowEquipment(void*){return throwEquipment;}
static bool throwEquipmentIdle(void*,void*){return throwIdle;}
static void cancel(){vaulting=false;}
}
struct ActionBareOwner {void* actor;void* weapon;u32 age;};
static bool ActionBareCapture(ActionBareOwner& owner,void* a,void* w){
    owner={a,w,nativeAge};
    return a&&w;
}
static bool ActionBareLive(const ActionBareOwner& owner,void* a,void* w){
    return a&&w&&a==owner.actor&&w==owner.weapon&&owner.age==nativeAge;
}
static void ActionBareClear(ActionBareOwner& owner){owner={};}
namespace PlaybackInstanceList {
struct Header{void* head;u32 count;};
static Header Read(void* ctx){return {field<void*>(ctx,0x60),field<u32>(ctx,0x64)};}
}
static void* GenericHolsterEquipmentContext(void* held){
    void* component=held?field<void*>(held,0x1a4):nullptr;
    return component?field<void*>(component,4):nullptr;
}
static void* gestureSource;
static bool GestureOwnerProfile(void*,void*,void*,bool=true,bool=false,void** source=nullptr){
    if(!profileOkay)return false;
    if(source)*source=gestureSource;
    return true;
}
static bool quick_movement_active(void*){return airborne;}
static bool EquipmentReloadBlockedFor(void*,void*){return selectionBusy;}
static bool GenericHolsterDisplayOwns(void*,void*){return holster;}
static bool GenericHolsterFireIdle(void*){return !fireBusy;}
static bool InspectRequestLive(){return inspectQueued;}
static bool InspectKeepStill(void*){return inspectStill;}
static void InspectFallback(void*){}
static float DefaultSideVisualMovementScale(void*){return 1.0f;}
static bool DefaultSideHipConsumers(void*){return false;}
static float AdsSpeed(void*,u32){return 1.0f;}
static struct {void* actor;void* weapon;void* context;} inspect_ticket;

static struct {
    void* actor;
    void* weapon;
    struct {void* context;} contract;
    u32 owns,generation;
    struct {u32 side;float phase,lowering,offset;} motion;
} default_side;
static struct {
    void* actor;
    void* weapon;
    void* context;
    u32 active;
    struct {float phase;} motion;
} slide_side;
struct DefaultSidePassState {
    void* context;
    void* skeleton;
    void* pose;
    u32 thread,depth,failed,generation,serial,bound,latched,owns,side,slide;
    float phase,lowering,offset;
};
static DefaultSidePassState default_side_pass={};
@@DISPLAY_TYPES@@
static DisplayPoseScope display_scope;
static MirrorTemporaryPose mirror_temporary;
static MirrorDisplayDebugData McxMirrorDebug;
static bool displayActive=true,slideOwns=false,sideLive=false;
static int sideChecks=0;
static bool DisplayPoseCanEvaluate(){return displayActive;}
static bool SlideSideDefaultOwns(){return slideOwns;}
static bool DefaultSideLive(){++sideChecks;return sideLive;}
static struct {bool active;} root_temporary,side_temporary,lower_temporary;

@@STATS@@
static GestureStats RadialGestureDebug={};
struct GestureClip {u32 id;};
struct GestureParameters {u32 enter,exit;};
static struct {bool ready;} gesture_motion;
static GestureParameters GestureReadParameters(u32,void*){return {20,30};}
@@SESSION@@
static GestureSession gesture_session={};
struct PoseMatrix {float a[16];};
@@BORROW@@
static GestureBorrow gesture_borrow={};
static volatile long gesture_scope_lock=0;
static u32 gesture_scope_thread=7,gesture_scope_depth=1,gesture_scope_serial=0;
static void* gesture_scope_skeleton=skeleton;
static void* RootHierarchyReturnAddress=reinterpret_cast<void*>(uintptr_t(77));
static PoseMatrix leftOutput[26];
struct RadialFollowRow {u32 player;};
static u32 testCommand=1;
static u32 GestureMessageAsset(const RadialFollowRow*){return testCommand;}
static int refreshes=0,loads=0;
static u32 gesture_random=0;
static GestureClip clips[11];
static GestureClip* GestureAcquire(u32 cmd,GestureClip*,GestureClip*,bool){
 ++refreshes;++loads;
 if(cmd==11)return nullptr;
 clips[cmd-1].id=(cmd-1)*9+1;
 return clips+cmd-1;
}
static void GestureRemember(u32,u32){}
@@ADVANCE@@

@@CANCEL@@
@@STARTED@@
@@OWNS_PRESENTATION@@
@@HASH@@
@@PROTECTED@@
@@SKELETON@@
@@EQUIPMENT@@
@@TRANSITION@@
@@GUARD@@
@@CONTEXT@@
@@OWNER@@
@@EXPIRED@@
@@MOVE@@
@@VECTOR@@
@@IDLE@@
@@HELD_POSE@@
@@STABLE@@
@@TEMPLATE_NAME@@
@@NAME_COMPARE@@
@@MATH@@
static float RootSmooth(float x){return x<0?0:x>1?1:x*x*(3-2*x);}
namespace AdsReloadGrip {
@@GRIP_DELTA@@
}
static bool parkedRight;
namespace VaultPresentation {
enum class HandPose {InView,Parked,Unavailable};
static HandPose handPose(u8*,const PoseMatrix&,u32,u32){return parkedRight?HandPose::Parked:HandPose::InView;}
}
static void* deployment;
static PoseMatrix deployFrames[3][56];
static unsigned short deployIds[56],deployMap[56];
static u32 partCount,probeReads;
static u32 WeaponFirstPersonPartLimit(void*){return partCount;}
static void* RootNamedTrigger(void*,const char* n){return !strcmp(n,"startup")?deployment:nullptr;}
static void* RootSingleBundle(void* p){return p;}
static void* RootSingleAnimation(void* p){return p;}
static bool RootReadAssetFrame(void*,u32 b,u32 f,PoseMatrix* out){
 ++probeReads;*out=deployFrames[f][b];return PoseRigid(*out);
}
@@HELD_PART@@
@@LEFT_HAND@@
@@READY@@
@@VISUAL@@
@@DISPATCH@@
@@RESTORE@@
@@BEGIN@@
@@END@@
@@PREPARE@@
@@WRITE_BORROW@@
@@ANIMATION_INPUT@@

alignas(float) static u8 pose[70*72];

struct Clip {void* node;void* instance;void* trigger;void* bundle;void* descriptor;};
static Clip clip(u32 i){
    int* first=&objects[15+i*5];
    return {first,first+1,first+2,first+3,first+4};
}
static Clip addClip(u32 slot,uintptr_t triggerTable,bool looping,float weight=1.f,u32 message=0){
    Clip item=clip(slot);
    if(slot){
        field<void*>(clip(slot-1).node,0)=item.node;
    }else{
        field<void*>(head,0)=item.node;
    }
    field<void*>(item.node,0)=head;
    field<void*>(item.node,8)=item.instance;
    field<void*>(item.instance,8)=item.bundle;
    field<void*>(item.instance,0xc)=item.trigger;
    field<float>(item.instance,0x10)=.2f;
    field<float>(item.instance,0x20)=1;
    field<float>(item.instance,0x24)=1;
    field<float>(item.instance,0x28)=weight;
    field<u8>(item.instance,0x34)=1;
    field<void*>(item.trigger,0)=engine<void*>(triggerTable);
    field<u32>(item.trigger,0x30)=message;
    field<float>(item.bundle,0x1c)=1;
    field<u8>(item.bundle,0x2b)=looping;
    field<u32>(context,0x64)=slot+1;
    return item;
}
static Clip addMovement(u32 slot,float minimum,float maximum){
    Clip item=addClip(slot,0x941468,true);
    field<void*>(item.trigger,0x30)=item.descriptor;
    field<float>(item.descriptor,0)=minimum;
    field<float>(item.descriptor,4)=maximum;
    return item;
}
static void reset(){
    memory.clear();deployment=nullptr;partCount=probeReads=0;parkedRight=false;
    ++nativeAge;
    RuntimeConfig={0x32434642u,RuntimeConfigVersion,1,0,100};
    currentActor=actor;currentWeapon=weapon;gestureSource=definition;now=100;
    controlled=alive=profileOkay=displayActive=true;
    airborne=swimming=selectionBusy=fireBusy=holster=inspectQueued=inspectStill=false;
    throwEquipment=vaulting=slideOwns=sideLive=false;throwIdle=true;
    root_temporary=side_temporary=lower_temporary={};mirror_temporary={};McxMirrorDebug={};physicalThread=7;
    inspect_ticket={actor,weapon,context};
    default_side={};slide_side={};default_side_pass={};
    display_scope={1,7,1,1,skeleton};sideChecks=0;
    DiveP0::state={};SlideP1::state={};
    refreshes=loads=0;animationMovementCalls=0;seenAngular=nullptr;seenSpeed=seenDt=0;
    testCommand=1;gesture_session={};gesture_borrow={};RadialGestureDebug={};
    gesture_scope_lock=1;gesture_scope_depth=1;gesture_scope_thread=7;
    gesture_scope_serial=1;gesture_scope_skeleton=skeleton;
    field<void*>(weapon,0x1a4)=animation;
    field<void*>(animation,0)=engine<void*>(0x8f6ca0);
    field<void*>(animation,4)=context;
    field<void*>(weapon,0x194)=ammo;
    field<void*>(weapon,0x18c)=zoom;
    field<void*>(zoom,0)=engine<void*>(0x8f58f8);
    field<void*>(zoom,-4)=weapon;
    field<void*>(ammo,0)=engine<void*>(0x8f5420);
    field<void*>(ammo,-4)=weapon;
    field<void*>(actor,0x288)=skeleton;
    field<void*>(actor,0x48)=response;
    field<void*>(response,0x18)=actor;
    field<u8>(response,0xfa)=1;
    field<void*>(skeleton,8)=definition;
    field<void*>(skeleton,4)=pose;
    field<u32>(skeleton,0x14)=70;
    field<void*>(context,0x60)=head;
    addClip(0,0x941c60,true);
}
static void dispatch(void* sender=player){
    RadialFollowRow row={(u32)reinterpret_cast<uintptr_t>(sender)};
    GestureOnDispatch(&row);
}
static bool frame(u32 wait=16){
    now+=wait;
    display_scope.serial=++gesture_scope_serial;
    return GesturePrepareFrame(skeleton,actor,77,now);
}
static void pending(const char* why){
    check(gesture_session.active&&refreshes==1&&loads==1&&!GestureHasStarted(),why);
    check(!frame()&&!frame()&&gesture_session.active&&!gesture_session.playing&&!RadialGestureDebug.starts,
          "blocking action retains the request without starting a hand pose");
}
static void ready(const char* why){
    check(!frame()&&GestureHasStarted()&&RadialGestureDebug.starts==1,why);
    check(frame()&&GestureHasStarted()&&RadialGestureDebug.starts==1,
          "second admitted frame can publish the gesture");
}

static void testPendingActions(){
    reset();field<u32>(zoom,0xc)=1;dispatch();
    check(!gesture_session.active&&!refreshes&&!loads,"main ADS sends no presentation request");
    field<u32>(zoom,0xc)=0;
    check(!frame()&&!RadialGestureDebug.starts,"exiting main ADS cannot play an old gesture");
    dispatch();ready("a fresh request after exiting ADS can start");
    RadialGestureDebug.sourceSkeleton=1;
    check(frame()&&gesture_session.source==definition,"diagnostic source does not control the active gesture");
    gestureSource=other;
    check(!frame()&&!gesture_session.active&&RadialGestureDebug.reason==7,"actual source change cancels the gesture");

    reset();
    default_side.actor=actor;default_side.weapon=weapon;default_side.contract.context=context;
    default_side.owns=1;default_side.motion.phase=.3f;sideLive=true;
    dispatch();check(!gesture_session.active&&!loads,"visible side aim rejects the request immediately");
    default_side.motion.phase=0;field<u32>(context,8)=16;
    check(!frame()&&!RadialGestureDebug.starts,"exiting side aim cannot play an old gesture");
    dispatch();ready("remembered side selection after returning to hip is eligible");

    for(u32 mask:{4u,16u}){
        reset();Clip transition=addClip(1,0x941610,false,.5f,mask);
        field<float>(transition.instance,0x10)=1;
        dispatch();check(!gesture_session.active&&!loads,"positive ADS fade rejects the request even after the clip clock ends");
        field<float>(transition.instance,0x28)=0;field<u8>(transition.instance,0x34)=0;
        check(!frame()&&!RadialGestureDebug.starts,"no gesture emerges after the ADS fade");
        dispatch();ready("new request after aim transition has fully left the pose");
    }

    reset();dispatch();field<u32>(zoom,0xc)=1;
    check(!frame()&&!gesture_session.active,"ADS entered before the first usable frame cancels the pending gesture");
    field<u32>(zoom,0xc)=0;
    check(!frame()&&!RadialGestureDebug.starts,"cancel stays effective after leaving ADS");

    reset();inspectQueued=true;dispatch();
    check(!gesture_session.active&&!loads,"a live inspect request drops the gesture");
    inspectQueued=false;
    check(!frame()&&!RadialGestureDebug.starts,"no queued gesture after an inspection");

    reset();Clip inspect=addClip(1,0x941cb0,false,.8f);
    field<float>(inspect.instance,0x10)=1;
    dispatch();pending("short inspect fade may settle");
    field<float>(inspect.instance,0x28)=0;field<u8>(inspect.instance,0x34)=0;
    ready("hand joins a recently ended inspection after its fade");

    reset();Clip reload=addClip(1,0x941408,false,.8f,2);
    field<u32>(ammo,0x3c)=3;dispatch();
    check(!gesture_session.active&&!loads,"mechanical reload drops the gesture immediately");
    field<u32>(ammo,0x3c)=0;field<float>(reload.instance,0x10)=1;
    dispatch();pending("a mechanically completed reload may briefly fade");
    check(!frame(GesturePendingMs)&&!gesture_session.active&&!GestureHasStarted(),
          "long remaining animation fades cannot retain a gesture");
    field<float>(reload.instance,0x28)=0;
    check(!frame()&&!RadialGestureDebug.starts,"expired fade request stays discarded");
    check(field<u32>(ammo,0x3c)==0&&field<float>(reload.instance,0x10)==1,
          "gesture made no change to ammo state or animation cursor");

    reset();dispatch();root_temporary.active=true;pending("existing display writer blocks the hand");
    root_temporary.active=false;ready("gesture waits briefly for the adjacent display writer");
}

static void mockHands(bool split,bool moving){
 reset();poseTemplate("unregistered_item");
 deployment=deployFrames;partCount=split?2:1;parkedRight=!split;
 field<u8>(deployment,0)=1;field<unsigned short>(deployment,0x3c)=3;
 field<u32>(deployment,0x28)=56;field<u32>(deployment,0x34)=55;
 field<unsigned short*>(deployment,0x2c)=deployIds;field<unsigned short*>(deployment,0x30)=deployMap;
 field<unsigned short>(definition,7*36+6)=6;field<unsigned short>(definition,33*36+6)=32;
 for(int i=0;i<56;i++){
  deployIds[i]=deployMap[i]=i;
  for(int k=0;k<3;k++){
   PoseMatrix m=PoseIdentity();
   if(i==7||i==(split?55:54))m.a[12]=-.25f;
   if(i==33||(split&&i==54)){
    m.a[12]=.25f+(moving?.1f*(2-k):0.f);
    if(!split){m.a[13]=-.5f;m.a[14]=.2f;}
   }
   deployFrames[k][i]=m;
   if(k==2)for(int j=0;j<16;j++)field<float>(pose,72*i+4*j)=m.a[j];
  }
 }
}
static void testLeftHandOccupancy(){
 for(bool split:{false,true}){
  mockHands(split,true);dispatch();
  check(!frame()&&!gesture_session.active&&probeReads&&RadialGestureDebug.reason==15,
        "a parked opposite arm or independent pair protects an unnamed occupied wrist");
  mockHands(split,false);dispatch();ready("stationary two-hand evidence is inconclusive");
  const u32 firstReads=probeReads;frame(10);
  check(firstReads&&probeReads==firstReads,"the settled gesture never rescans its deploy clip");
  mockHands(split,true);deployMap[7]=65535;dispatch();ready("absent wrist leaves the original gesture policy");
  mockHands(split,true);deployIds[54]=53;dispatch();ready("a mismatched inverse map cannot prove attachment");
  mockHands(split,true);deployFrames[1][7].a[12]+=.15f;dispatch();ready("a moving wrist is not an independent hold");
 }
 mockHands(false,true);parkedRight=false;dispatch();ready("a supported rifle may track the left wrist");
 mockHands(true,true);partCount=1;dispatch();ready("an unused second track cannot establish dual wielding");
    for(const char* name:{"defibrillator","DEFIBRILLATOR","explosives_c4","EXPLOSIVES_C4"}){
        reset();poseTemplate(name);dispatch();
        check(!gesture_session.active&&!refreshes&&!loads&&RadialGestureDebug.reason==15,
              "a left-held item rejects animation before choosing or loading an asset");
    }
    for(const char* name:{"usrif_m4","knife_mki","knife_shank","kni_knife","c4_explosives",
                          "detonator_c4","c4_detonator","ushgr_m67","mr_m67","explosives_c4_custom"}){
        reset();poseTemplate(name);
        throwEquipment=std::strcmp(name,"ushgr_m67")==0||std::strcmp(name,"mr_m67")==0;
        dispatch();ready("an idle right-handed item can still start a gesture");
        if(throwEquipment){
            throwIdle=false;
            check(!frame()&&!gesture_session.active,"a busy throw ends an earlier gesture");
        }
    }
    reset();poseTemplate("usrif_m4");dispatch();
    poseTemplate("defibrillator");
    check(!frame()&&!gesture_session.active&&RadialGestureDebug.reason==15,
          "the render gate rejects newly occupied hands even before the first pose");
    reset();poseTemplate("usrif_m4");dispatch();ready("original rifle gesture starts");
    currentWeapon=other;
    check(!frame()&&!gesture_session.active&&RadialGestureDebug.reason==6,
          "the render gate cancels the old owner after an equipment switch");
}

static void testProneAndPoseTrigger(){
    reset();field<u32>(actor,0x230)=field<u32>(actor,0x234)=2;dispatch();
    ready("grounded prone stationary pose is immediately eligible");

    reset();field<u32>(actor,0x230)=field<u32>(actor,0x234)=2;addMovement(1,0.25f,1.4f);dispatch();
    ready("a native crawl loop is accepted at prone");

    reset();field<u32>(actor,0x234)=2;dispatch();
    check(!gesture_session.active&&!loads,"stance transition cannot leave a pending gesture");
    field<u32>(actor,0x230)=2;
    check(!frame()&&!RadialGestureDebug.starts,"settling into prone cannot resurrect it");

    reset();Clip scar=addClip(0,0x941570,true);
    u32 begin=(u32)reinterpret_cast<uintptr_t>(other);
    field<u32>(scar.trigger,8)=begin;
    field<u32>(scar.trigger,12)=begin+4;
    field<void*>((void*)begin,0)=scar.bundle;
    dispatch();ready("SCAR-style PoseTrigger plays its own positive looping still bundle");

    reset();scar=addClip(0,0x941570,true);
    field<u32>(scar.trigger,8)=begin;field<u32>(scar.trigger,12)=begin+4;
    field<void*>((void*)begin,0)=clip(1).bundle;
    dispatch();
    check(!frame()&&!GestureHasStarted(),"a loop outside the PoseTrigger bundle vector is rejected");

    reset();scar=addClip(0,0x941570,false);
    field<u32>(scar.trigger,8)=begin;field<u32>(scar.trigger,12)=begin+4;
    field<void*>((void*)begin,0)=scar.bundle;
    dispatch();
    check(!frame()&&!GestureHasStarted(),"own PoseTrigger non-loop action still cannot start a hand gesture");
}

static void testVisualSprint(){
    reset();
    float direction[]={.2f,0.f,.9f};
    void* angular=other;
    Clip sprint=addMovement(1,5.5f,100);
    field<u32>(actor,0x2d8)=4;
    AdsVisualMovement(context,nullptr,.025f,direction,6.3f,angular);
    check(seenSpeed==6.3f&&seenDirection[2]==.9f,"sprint animation receives native movement without request");
    dispatch();pending("sprint request admitted");
    AdsVisualMovement(other,nullptr,.03f,direction,6.3f,angular);
    check(seenSpeed==6.3f&&seenDirection[2]==.9f,
          "another context receives original movement while gesture waits");
    AdsVisualMovement(context,nullptr,.02f,direction,6.3f,angular);
    check(seenSpeed==3.9f&&seenDirection[0]==.2f&&seenDirection[2]==.9f&&seenDt==.02f&&seenAngular==angular,
          "matched first-person animation uses normal walking input and preserves direction and timing");
    check(field<u32>(actor,0x2d8)==4&&direction[0]==.2f&&direction[2]==.9f,
          "sprint's physical gear and caller input are unchanged");
    check(!frame(260)&&gesture_session.active&&!GestureHasStarted(),"validated sprint gets a longer short window to finish fading");
    field<u8>(sprint.instance,0x34)=0;
    field<float>(sprint.instance,0x28)=0;
    check(!frame()&&!GestureHasStarted(),"idle alone cannot start a gesture while still moving at sprint gear");
    addMovement(2,.25f,10);
    ready("hand starts when normal walk is actually displayed");
    check(GestureVisualWalkForContext(context),"normal walk input continues while the left hand is occupied");
    field<u32>(actor,0x2d8)=0;
    AdsVisualMovement(context,nullptr,.02f,direction,0.f,angular);
    check(seenSpeed==0&&!GestureVisualWalkForContext(context),"stopping movement can immediately return to the native held idle");
    field<u32>(actor,0x2d8)=4;
    check(!frame(GestureDurationMs)&&!gesture_session.active,"gesture expires normally");
    AdsVisualMovement(context,nullptr,.04f,direction,6.3f,angular);
    check(seenSpeed==6.3f&&seenDirection[2]==.9f&&field<u32>(actor,0x2d8)==4,
          "sprint animation resumes on the original gait");

    reset();addMovement(1,.25f,10);
    AdsVisualMovement(context,nullptr,.02f,direction,3.f,angular);
    dispatch();ready("ordinary walking is already a valid held-weapon pose");
    check(seenSpeed==3.f&&!GestureVisualWalkForContext(context),
          "ordinary walking is not frozen by the gesture");

    reset();RuntimeConfig.radialGestureEnabled=0;
    field<u32>(actor,0x2d8)=4;addMovement(1,5.5f,100);dispatch();
    check(!gesture_session.active&&!refreshes&&!loads&&!RadialGestureDebug.events,
          "disabled gestures never queue playback or load an asset");
    check(!frame()&&!GestureHasStarted()&&!GestureOwnsPresentation(),
          "disabled gestures leave the native pose available");
    AdsVisualMovement(context,nullptr,.025f,direction,6.3f,angular);
    check(animationMovementCalls==1&&seenSpeed==6.3f&&seenDirection[2]==.9f&&
          seenDt==.025f&&seenAngular==angular&&field<u32>(actor,0x2d8)==4,
          "disabled gestures pass the native sprint pose inputs through unchanged");
    vaulting=true;
    check(GestureOwnsPresentation(),"vault retains its shared presentation when gestures are off");
}

static void testIdentityAndScope(){
    reset();RuntimeConfig.magic=0;dispatch();
    check(!gesture_session.active&&!refreshes,"invalid config cannot start a gesture");
    reset();++RuntimeConfig.version;dispatch();
    check(!gesture_session.active&&!refreshes,"unsupported config version cannot start a gesture");
    reset();dispatch(other);
    check(!gesture_session.active&&!refreshes,"remote player cannot acquire the left arm");
    reset();dispatch();dispatch();
    check(gesture_session.active&&refreshes==1&&loads==1,"duplicate request neither restarts nor reloads asset");
    ++nativeAge;
    check(!frame()&&!gesture_session.active,"rebound native identity cancels earlier request");
    reset();dispatch();displayActive=false;
    check(!frame()&&!GestureHasStarted()&&gesture_session.active,"unmatched hierarchy scope cannot start a gesture");
    displayActive=true;ready("request starts in its next valid hierarchy scope");
    reset();field<u8>(response,0xfa)=0;dispatch();
    check(!gesture_session.active&&!loads,"unsupported airborne pose is not queued");
    field<u8>(response,0xfa)=1;dispatch();ready("new grounded command resumes eligibility");
    reset();dispatch();field<u32>(context,0x64)=2;
    check(!frame()&&!GestureHasStarted(),"inconsistent native playback count fails closed");
    reset();field<void*>(zoom,-4)=other;dispatch();
    check(!gesture_session.active&&!loads,"mismatched zoom owner cannot be used");
    field<void*>(zoom,-4)=weapon;dispatch();ready("correct zoom owner accepts a fresh command");
    reset();field<void*>(weapon,0x18c)=nullptr;dispatch();
    ready("weapon without separate zoom remains supported");
    reset();default_side.actor=other;default_side.owns=1;default_side.motion.phase=1;sideLive=true;
    dispatch();ready("another actor's side pose is ignored");
    check(!sideChecks,"different actor short-circuits before reading side presentation");
    reset();field<u32>(actor,0x2d8)=4;addMovement(1,5.5f,100);dispatch();
    check(!frame(GestureSprintPendingMs)&&!gesture_session.active&&!RadialGestureDebug.starts,
          "even the longer sprint handoff is bounded");
}

static Clip startSprintGesture(){
    reset();
    field<u32>(actor,0x2d8)=4;
    field<float>(context,0x20)=3.9f;
    Clip walk=addMovement(1,.25f,10);
    dispatch();ready("sprint presentation begins from a proved ordinary walk");
    return walk;
}

static void testPlayingGaitProtection(){
    Clip walk=startSprintGesture();
    const u32 started=gesture_session.started;
    // The native movement layer can run below its .25 m/s lower threshold
    // while gear is still 4. Its replacement idle is a valid held pose.
    field<float>(context,0x20)=.1f;
    field<float>(walk.instance,0x28)=0;
    field<u8>(walk.instance,0x34)=0;
    check(frame(217)&&frame(220)&&GestureHasStarted(),
          "positive held idle sustains an already playing sprint gesture");
    field<float>(context,0x20)=3.9f;
    field<float>(walk.instance,0x28)=.4f;
    field<u8>(walk.instance,0x34)=1;
    check(frame()&&gesture_session.started==started&&RadialGestureDebug.starts==1&&loads==1,
          "walk returns on the same clock and asset");
    check(!frame(GestureDurationMs)&&!gesture_session.active,"gait protection cannot extend the authored duration");

    walk=startSprintGesture();
    field<u32>(walk.descriptor,0x10)=64;
    field<u8>(walk.instance,0x34)=0;
    check(frame(50)&&frame(60),"an outgoing directional movement tail can cross a short flags change");
    field<u32>(context,8)=64;
    check(frame()&&GestureHasStarted(),"a qualified held loop resets the short protection window");
    field<u32>(context,8)=0;
    check(frame(GestureGaitGraceMs-1)&&!frame(1)&&!gesture_session.active,
          "a continuously unqualified gait tail cannot outlive the protection window");

    startSprintGesture();
    Clip tail=addMovement(2,5.5f,100);
    field<u8>(tail.instance,0x34)=0;
    check(frame(50),"a proven outgoing sprint loop does not interrupt the gesture");
    field<u8>(tail.instance,0x34)=1;
    check(!frame()&&!gesture_session.active,"a newly active sprint loop is not mistaken for a fade");

    startSprintGesture();
    field<u32>(context,0x64)=0;
    field<void*>(head,0)=head;
    check(frame(50),"a complete empty chain can briefly bridge a gait gap");
    field<void*>(head,0)=nullptr;
    check(!frame()&&!gesture_session.active,"a broken chain is rejected immediately");

    startSprintGesture();
    addClip(2,0x941408,false,.5f,2);
    check(!frame()&&!gesture_session.active,"a nonlooping weapon action still cancels immediately");
    startSprintGesture();
    fireBusy=true;
    check(!frame()&&!gesture_session.active,"native fire ownership still cancels immediately");
    startSprintGesture();
    currentWeapon=other;
    check(!frame()&&!gesture_session.active,"a weapon switch cannot keep the prior gesture");
}

static void testSkeletonProfile(){
    reset();
    const unsigned short parents[70]={65535,65535,1,2,3,4,5,6,7,8,9,10,7,12,13,14,7,16,17,18,7,20,21,22,7,24,25,26,1,28,29,30,31,32,33,34,35,36,33,38,39,40,33,42,43,44,33,46,47,48,33,50,51,52,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1};
    for(u32 i=0;i<70;++i){
        field<u32>(definition,i*36)=i;
        field<unsigned short>(definition,i*36+4)=static_cast<unsigned short>(65535-i*127);
        field<unsigned short>(definition,i*36+6)=parents[i];
        field<void*>(pose,i*72+64)=nullptr;
        field<u8>(pose,i*72+68)=255;
        field<u8>(pose,i*72+69)=1;
    }
    check(GestureSkeletonProfile(skeleton),"canonical topology accepts unique name IDs including 65535");
    field<unsigned short>(definition,7*36+6)=4;
    field<unsigned short>(definition,33*36+6)=30;
    check(RootSkeletonProfile(skeleton,true)&&!GestureSkeletonProfile(skeleton),"direct hands stay available only to callers allowing that profile");
    for(unsigned short left=3;left<=7;++left)for(unsigned short right=29;right<=33;++right){
        field<unsigned short>(definition,7*36+6)=left;
        field<unsigned short>(definition,33*36+6)=right;
        const bool valid=left>=4&&left<=6&&right>=30&&right<=32;
        check(RootSkeletonProfile(skeleton,true)==valid,"each wrist must attach to its own forearm chain");
        check(GestureSkeletonProfile(skeleton)==(left==6&&right==32),"strict profile requires both full arms");
    }
    field<unsigned short>(definition,7*36+6)=parents[7];
    field<unsigned short>(definition,33*36+6)=parents[33];
    field<unsigned short>(definition,64*36+4)=field<unsigned short>(definition,2*36+4);
    check(!GestureSkeletonProfile(skeleton),"duplicate names reject a canonical topology");
    field<unsigned short>(definition,64*36+4)=0;
    field<void*>(pose,64*72+64)=other;
    check(!GestureSkeletonProfile(skeleton),"native local linked state still rejects a canonical topology");
}

static void testBorrowRestore(){
    reset();dispatch();ready("ready for first left-arm borrow");
    for(u32 bone=0;bone<70;++bone){
        for(u32 column=0;column<16;++column){
            float base=float(bone*16+column);
            *reinterpret_cast<float*>(pose+bone*72+column*4)=base;
            if(bone>=2&&bone<28)leftOutput[bone-2].a[column]=base+1000;
        }
    }
    const u32 protectedBefore=GestureProtectedHash(pose);
    const u32 originalLeft=GestureHash(pose+144,26*72);
    check(GestureWriteBorrow(skeleton,pose,leftOutput,nullptr,26),"gesture publishes its own left-arm borrow");
    check(protectedBefore==GestureProtectedHash(pose)&&originalLeft!=GestureHash(pose+144,26*72),
          "only left-arm locals changed during the borrow");
    field<u32>(zoom,0xc)=1;
    check(!frame()&&!gesture_session.active&&gesture_borrow.active,
          "new conflicting aim cancels action but retains outstanding restoration");
    RuntimeConfig.radialGestureEnabled=0;
    GestureEnd(skeleton);
    check(!gesture_borrow.active&&!gesture_scope_lock,"hierarchy end releases borrow and lock even when gestures are off");
    check(originalLeft==GestureHash(pose+144,26*72)&&protectedBefore==GestureProtectedHash(pose),
          "all left-arm locals restore and protected locals are untouched");
    check(RadialGestureDebug.restored==1&&!RadialGestureDebug.restoreFailed,"restore counters report success");
}

// Keep the hierarchy boundaries real while isolating unrelated pose writers.
static u32 DisplayPoseThread(){return GestureThread();}
namespace DisplayHistory {
static struct {bool active,interrupted;PoseMatrix shownRoot;} pending;
static bool matches(void*,const PoseMatrix&){return false;}
static void interrupt(){pending.interrupted=true;}
static void begin(){pending={};}
static void finish(void*,bool){}
}
namespace WeaponFirePose {static void Retire(void*){}}
static void SideZoomLodPresent(void*,float,bool){}
static void DisplayLowerRestore(void*){}
static void DisplaySideRestore(void*){}
static void RootLocalRestoreOwned(void*){}
@@DISPLAY_BORROW@@

static void beginPose(void* owner){
    DisplayPoseBegin(owner);
    GestureBegin(owner);
}
static void endPose(void* owner){
    DisplayPoseEnd(owner);
    GestureEnd(owner);
}
static void resetOpticCase(){
    reset();
    display_scope={};
    gesture_scope_lock=0;
    for(u32 bone=0;bone<70;++bone){
        const auto local=PoseIdentity();
        std::memcpy(pose+bone*72,local.a,sizeof(local.a));
        field<PoseMatrix>(pose,bone*72)=local;
        if(bone>=2&&bone<28){leftOutput[bone-2]=local;leftOutput[bone-2].a[12]=.01f;}
    }
}
static void publishOptic(){
    auto raw=PoseIdentity(),shown=raw;
    shown.a[12]=.075f;
    check(DisplayMirrorPublish(skeleton,pose,definition,raw,shown),"production attachment borrow on bone 57");
}
static void testOpticBorrowHandoff(){
    for(bool nested:{false,true}){
        resetOpticCase();
        std::array<u8,70*72> native{};
        std::memcpy(native.data(),pose,native.size());
        dispatch();
        beginPose(skeleton);
        publishOptic();
        check(!GesturePrepareFrame(skeleton,actor,77,now+=16)&&GestureHasStarted(),"attachment allows a pending gesture to start");
        endPose(skeleton);
        beginPose(skeleton);
        publishOptic();
        check(GesturePrepareFrame(skeleton,actor,77,now+=16),"attachment allows a playing gesture to continue");
        check(GestureWriteBorrow(skeleton,pose,leftOutput,nullptr,26),"separate left-arm borrow");
        physicalThread=9;
        beginPose(other);
        endPose(other);
        check(gesture_borrow.active&&mirror_temporary.active,"foreign thread cannot restore either borrow");
        physicalThread=7;
        if(nested){
            beginPose(other);
            check(!gesture_borrow.active&&!mirror_temporary.active&&!std::memcmp(pose,native.data(),native.size()),
                  "both outer borrows restored before nested hierarchy");
            endPose(other);
        }
        endPose(skeleton);
        check(!gesture_borrow.active&&!mirror_temporary.active&&!std::memcmp(pose,native.data(),native.size()),
              "attachment and hand return every byte");
        check(!RadialGestureDebug.restoreFailed&&GestureHasStarted(),"return order preserves the active gesture");
    }
    for(int mismatch=0;mismatch<9;++mismatch){
        resetOpticCase();
        dispatch();
        beginPose(skeleton);
        publishOptic();
        const auto saved=mirror_temporary;
        switch(mismatch){
            case 0:mirror_temporary.thread=9;break;
            case 1:mirror_temporary.serial+=1;break;
            case 2:mirror_temporary.skeleton=other;break;
            case 3:mirror_temporary.pose=other;break;
            case 4:mirror_temporary.definition=other;break;
            case 5:mirror_temporary.bone=7;break;
            case 6:root_temporary.active=true;break;
            case 7:side_temporary.active=true;break;
            case 8:lower_temporary.active=true;break;
        }
        check(!GesturePrepareFrame(skeleton,actor,77,now+=16)&&!GestureHasStarted()&&RadialGestureDebug.reason==15,
              "foreign or overlapping borrow still excludes the gesture");
        mirror_temporary=saved;
        endPose(skeleton);
    }
    for(bool nested:{false,true}){
        resetOpticCase();
        std::array<u8,70*72> native{};
        std::memcpy(native.data(),pose,native.size());
        beginPose(skeleton);
        publishOptic();
        auto root=PoseIdentity();
        root.a[13]=.02f;
        vaulting=true;
        check(GestureWriteBorrow(skeleton,pose,leftOutput,&root,26),"vault owns root and left arm over an optic");
        if(nested){beginPose(other);endPose(other);}
        endPose(skeleton);
        check(vaulting&&!gesture_borrow.active&&!mirror_temporary.active&&
              !std::memcmp(pose,native.data(),native.size()),"vault restores its root before returning the attachment");
    }
    resetOpticCase();
    dispatch();
    beginPose(skeleton);
    publishOptic();
    check(GestureWriteBorrow(skeleton,pose,leftOutput,nullptr,26),"attachment shares with separately guarded left arm");
    pose[33*72]^=1;
    endPose(skeleton);
    check(!gesture_borrow.active&&!mirror_temporary.active&&RadialGestureDebug.restoreFailed==1&&
          !gesture_session.active,"a real protected-limb change still cancels the gesture");
}

static void testChaining(){
 reset();dispatch();ready("first gesture");
 auto& s=gesture_session;s.hasOutput=true;
 testCommand=2;dispatch();dispatch();
 check(s.queuedCommand==2&&loads==2&&s.command==1,"coalesce repeats without replacing the playing clip");
 testCommand=3;dispatch();testCommand=11;dispatch();
 check(s.queuedCommand==3&&s.clip==clips,"newest valid command wins; bad file keeps both clips");
 check(!GestureAdvance(s.started+1099),"finish the body");
 now=s.started+1100;s.lastOutputAt=now-16;
 check(GestureAdvance(now)&&s.command==3&&s.bridging&&!s.queued&&s.started==now,"bridge at exit");
 testCommand=4;dispatch();fireBusy=true;
 check(!frame()&&!s.active&&!s.queued,"fire clears both clips");
 reset();dispatch();testCommand=2;dispatch();
 check(!s.playing&&s.command==2&&!s.queued,"latest request during pending");
 ready("pending replacement starts");
 testCommand=1;dispatch();field<u32>(zoom,0xc)=1;
 check(!frame()&&!s.active&&!s.queued,"aim clears pending bridge");
 reset();dispatch();ready("dispatch conflict");testCommand=2;dispatch();
 fireBusy=true;testCommand=3;dispatch();
 check(!s.active&&!s.queued,"a conflict observed between displays discards the queue immediately");
 reset();dispatch();ready("A");testCommand=2;dispatch();testCommand=1;dispatch();
 check(!s.queued&&s.command==1&&loads==2&&!GestureAdvance(s.started+1100),"A B A keeps the last intent");
 field<u32>(zoom,0xc)=1;frame();field<u32>(zoom,0xc)=0;dispatch();
 check(s.active&&!s.playing&&loads==3,"fresh command after interruption");
 reset();dispatch();ready("natural completion");
 now=s.started+1400;dispatch();check(!s.active&&loads==1,"natural tail still deduplicates");
 now+=100;dispatch();check(s.active&&loads==2,"natural tail expires");
 reset();dispatch();ready("zero exit");s.params.exit=0;testCommand=2;dispatch();
 s.hasOutput=true;s.lastOutputAt=s.started+1390;now=s.started+1400;
 check(GestureExpired(now)&&!GestureHasStarted()&&!GestureAdvance(now),"one deadline, no expired bridge");
 check(!frame(0)&&s.command==2&&s.playing&&!s.bridging&&!s.hasOutput,"cut starts a fresh clip");
 reset();dispatch();ready("stall");testCommand=2;dispatch();s.hasOutput=true;
 s.lastOutputAt=s.started+1050;now=s.started+1420;
 check(!frame(0)&&!s.active&&!s.queued,"drop stale exit after a stall");
 reset();dispatch();ready("ordinary start");testCommand=2;dispatch();
 check(!frame(1600)&&!s.active&&!s.queued,"stale queued gesture cannot resume");
}
static void run(std::ostream& output){
    testChaining();
    testPendingActions();
        testLeftHandOccupancy();
    testProneAndPoseTrigger();
    testVisualSprint();
    testIdentityAndScope();
    testPlayingGaitProtection();
    testSkeletonProfile();
    testBorrowRestore();
    testOpticBorrowHandoff();
    output<<"RADIAL_GESTURE_AIM_GUARD_PASS checks="<<checks<<"\n";
}
#ifdef _MSC_VER
extern "C" void __stdcall Run(void*,void*,char*,int){
    std::ofstream output("gesture-guard-result.txt");
    try{run(output);}
    catch(const std::exception& error){output<<"FAIL "<<error.what()<<"\n";}
}
#else
int main(){
    try{run(std::cout);return 0;}
    catch(const std::exception& error){std::cerr<<error.what()<<"\n";return 1;}
}
#endif
