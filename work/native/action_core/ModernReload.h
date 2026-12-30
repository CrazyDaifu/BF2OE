#pragma once
#include "ActionButtonEdges.h"
#include "BoltAimRetention.h"
// Native optional reload paths. No file reader, global template edits or ammo writes.
struct ReloadPathNative { void *trigger,*child,*context,*body,*pose;float seconds; };
static bool reload_name(void* node,const char* expected) {
    u32 n=0;while(expected[n])++n;
    if(field<u32>(node,0x20)!=n)return false;
    u32 cap=field<u32>(node,0x24);if(cap<n||cap>4096)return false;
    const char* s=cap>=16?field<const char*>(node,0x10):(char*)node+0x10;
    if(!s)return false;
    for(u32 i=0;i<n;i++)if(s[i]!=expected[i])return false;
    return true;
}
static bool reload_path_named(void* weapon,bool empty,bool fast,bool ads,ReloadPathNative& out) {
    // Empty magazines always use the weapon's stock reload graph. The Root
    // ADS path may still present that graph without replacing its resources.
    if(empty||(ads&&!AdsReloadEnabledFor(weapon)))return false;
    void* comp=weapon?field<void*>(weapon,0x1a4):0;
    if(!comp||field<void*>(comp,0)!=engine<void*>(0x8f6ca0))return false;
    void* ctx=field<void*>(comp,4);if(!ctx)return false;
    void* owner=field<void*>(ctx,0x48);void* system=owner?field<void*>(owner,4):0;
    void* sentinel=system?field<void*>(system,4):0;if(!sentinel)return false;
    const char* name=fast?"ac_reload_fast":"ac_reload_normal";
    if(ads)name=fast?"ac_reload_fast_ads":"ac_reload_normal_ads";
    void* todo[64];u32 count=1,visited=0;todo[0]=field<void*>(sentinel,4);
    while(count&&visited++<512) {
        void* node=todo[--count];if(!node||node==sentinel)continue;
        if(reload_name(node,name)) {
            void* marker=field<void*>(node,0x28);if(!marker)return false;
            void* tr=marker;u32 b=0,e=0;
            if(field<void*>(marker,0)==engine<void*>(0x941c60)) {
                b=field<u32>(marker,0x18);e=field<u32>(marker,0x1c);
                if(!b||e-b!=4||field<u32>(marker,8)!=field<u32>(marker,0xc))return false;
                tr=*(void**)b;
            }
            if(!tr||field<void*>(tr,0)!=engine<void*>(0x941408)||field<u32>(tr,0x30)!=2)return false;
            void* child=inspect_idle_child(tr);if(!child)return false;
            b=field<u32>(child,8);e=field<u32>(child,0xc);if(!b||e-b!=(ads?8u:4u))return false;
            void* bundle=*(void**)b;
            if(!bundle||field<u8>(bundle,0x29)||field<u8>(bundle,0x2b))return false;
            float seconds=field<float>(bundle,0x1c);
            if(!(seconds>=0.2f&&seconds<=30.0f))return false;
            void* pose=0;
            if(ads){
                pose=*(void**)(b+4);if(!pose||pose==bundle||field<u8>(pose,0x29)||field<u8>(pose,0x2b))return false;
                float ps=field<float>(pose,0x1c);
                if(!(ps>=seconds-.01f&&ps<=seconds+.01f))return false;
            }
            out={tr,child,ctx,bundle,pose,seconds};return true;
        }
        if(count>61)return false;
        todo[count++]=field<void*>(node,0);todo[count++]=field<void*>(node,8);
    }
    return false;
}
static bool reload_path(void* weapon,bool empty,bool fast,ReloadPathNative& out) {
    return reload_path_named(weapon,empty,fast,false,out);
}
static void* reload_ammo(void* w) {
    void* a=w?field<void*>(w,0x194):0;
    return a&&field<void*>(a,0)==engine<void*>(0x8f5420)&&field<void*>(a,-4)==w?a:0;
}
static bool reload_empty(void* a,bool& empty) {
    u32 b=field<u32>(a,8),e=field<u32>(a,0xc);
    if(!b||e<=b||e-b>1024||((e-b)&3))return false;
    int rounds=*(int*)b;if(rounds<0||rounds>10000)return false;
    empty=rounds==0;return true;
}
enum ReloadKeyPhase { ReloadKeyIdle, ReloadKeyHeld, ReloadKeyWaiting, ReloadKeyConsumed };
struct ReloadGestureNative {
    u32 down,when;
    ReloadKeyPhase phase;
    bool fast,second,inspectEligible;
};
static ReloadGestureNative reload_gesture;
static ActionOwnerSession reload_gesture_owner={0},reload_fast_owner={0},modern_reload_owner={0};
static void *reload_fast_actor,*reload_fast_weapon;static u32 reload_fast_at;
struct ReloadTicketNative {
    void *actor,*weapon,*ammo,*context,*trigger;
    u32 start,commit,end,ticks,empty,fast,applied,ads;
    void *body,*instance;float lastElapsed;u32 zoomKeep,reentryAds;void* bodyTrigger;
    void *pose,*poseInstance;float seconds,poseWeight;bool dispatching;
};
extern "C" ReloadTicketNative ModernReloadState={0};
static u32 modern_reload_generation;
static void ModernReloadClear() {
    ++modern_reload_generation;
    ReloadTicketNative& t=ModernReloadState;
    t.actor=t.pose=t.poseInstance=0;t.applied=t.ads=0;t.dispatching=false;
    ActionOwnerClear(modern_reload_owner);
}
static bool ModernReloadOwnerValid(){
 if(!ModernReloadState.actor)return false;
 if(ActionOwnerLive(modern_reload_owner,ModernReloadState.actor,ModernReloadState.weapon))return true;
 ModernReloadClear();return false;
}
static bool McxReloadSelection(void*,void*&,float&);
static bool ReloadPlaybackResult(void*,void*,void*,void*&);
static void McxReloadTimingRead(void*,void*,u32,u32&,u32&,u32&,float&);
#include "NativeRootReloadPolicy.h"
#include "McxReloadOrdinary.h"
#include "McxChamber.h"
#include "RoundAmmoRuntime.h"
#include "RoundAmmoDiagnostics.h"
#include "RoundAmmoHud.h"
static bool McxRBindingOwned(void* map){
 if(!RuntimeConfig.modernReload||!reload_map(map))return false;
 void* actor=local_actor();void* weapon=actor?inspect_weapon(actor):0;bool empty=false;ReloadPathNative path={0};
 void* ammo=reload_ammo(weapon);return ammo&&reload_empty(ammo,empty)&&McxDoubleReloadCapability(weapon,empty,path);
}

static void ReloadKeyReset() {
    reload_gesture.phase=ReloadKeyIdle;
    ActionOwnerClear(reload_gesture_owner);
}
static void ReloadFastClear() {
    reload_fast_actor=0;
    ActionOwnerClear(reload_fast_owner);
}
static bool ReloadKeyCanStartFast(void* weapon,void* ammo) {
    bool empty=false;
    if(!RuntimeConfig.modernReload||!ammo||field<u32>(ammo,0x3c)>=2||!reload_empty(ammo,empty)||empty)return false;
    ReloadPathNative path={0};
    return McxDoubleReloadCapability(weapon,empty,path)||(WeaponProfileIndex(weapon)<0&&reload_path(weapon,empty,true,path));
}
static bool ReloadKeyPreparingInspect(void* actor,void* weapon,void* context) {
    return reload_gesture.phase==ReloadKeyHeld&&!reload_gesture.fast&&reload_gesture.inspectEligible&&
           reload_gesture_owner.context==context&&ActionOwnerLive(reload_gesture_owner,actor,weapon);
}
static float ReloadKeyDecision(void* packet,void* actor,void* weapon,bool down,const actioninput::ButtonEdges& edges,float nativeR) {
    auto& gesture=reload_gesture;
    if(gesture.phase!=ReloadKeyIdle&&!ActionOwnerLive(reload_gesture_owner,actor,weapon))ReloadKeyReset();
    if(gesture.phase==ReloadKeyIdle&&!edges.pressed)return nativeR;
    if(edges.pressed)InspectClearRequest();
    if(gesture.phase==ReloadKeyConsumed) {
        if(!down)ReloadKeyReset();
        return 0;
    }

    void* ammo=reload_ammo(weapon);
    void* zoom=weapon?field<void*>(weapon,0x18c):0;
    const bool ads=zoom&&field<u32>(zoom,0xc);
    if(gesture.phase==ReloadKeyIdle) {
        if(!ammo||!field<u8>(weapon,0x1cc))return nativeR;
        const bool fast=ReloadKeyCanStartFast(weapon,ammo);
        if(!fast&&(!RuntimeConfig.inspectMode||ads))return nativeR;
        // Preserve the physical native action unless this press has a live owner.
        if(!ActionOwnerCapture(reload_gesture_owner,actor,weapon))return nativeR;
        if(!reload_gesture_owner.context){ReloadKeyReset();return nativeR;}
        gesture.fast=fast;
        gesture.second=false;
        gesture.inspectEligible=true;
        gesture.when=clock_ms();
        gesture.phase=ReloadKeyHeld;
        ReloadFastClear();
    }
    const bool blocked=other_selection(packet,0)||field<float>(packet,8*4)>.5f||quick_movement_active(actor);
    const bool reloadable=ammo&&field<u8>(weapon,0x1cc)&&field<u32>(ammo,0x3c)<2;
    if(gesture.fast&&(!RuntimeConfig.modernReload||blocked||!reloadable)) {
        ReloadFastClear();
        ReloadKeyReset();
        return 0;
    }
    if(!gesture.fast&&(!RuntimeConfig.inspectMode||ads)) {
        const bool replay=ads&&reloadable&&!blocked;
        ReloadKeyReset();
        return replay?1.0f:nativeR;
    }

    const u32 now=clock_ms();
    if(gesture.phase==ReloadKeyWaiting) {
        if(now-gesture.when>=180) {
            if(down)gesture.phase=ReloadKeyConsumed;
            else ReloadKeyReset();
            return 1;
        }
        if(!edges.pressed)return 0;
        gesture.when=now;
        gesture.second=true;
        gesture.phase=ReloadKeyHeld;
    }
    if(!gesture.fast&&down&&!inspect_safe(actor,weapon,packet))gesture.inspectEligible=false;
    if(RuntimeConfig.inspectMode&&now-gesture.when>=RuntimeConfig.inspectMs) {
        float replay=0;
        const InspectRoute route=InspectRouteFor(weapon,reload_gesture_owner.context);
        if(gesture.inspectEligible) {
            const bool safe=inspect_safe(actor,weapon,packet);
            if(safe&&route!=InspectNoRoute)InspectQueue(actor,weapon,reload_gesture_owner.context,now,route);
            if(route==InspectNoRoute&&(gesture.fast||safe)&&local_actor()==actor&&inspect_weapon(actor)==weapon&&
               ActionOwnerLive(reload_gesture_owner,actor,weapon))replay=1;
        }
        if(down)gesture.phase=ReloadKeyConsumed;
        else ReloadKeyReset();
        return replay;
    }
    if(down)return 0;
    if(gesture.fast&&!gesture.second) {
        gesture.when=now;
        gesture.phase=ReloadKeyWaiting;
        return 0;
    }
    if(gesture.fast&&ReloadKeyCanStartFast(weapon,ammo)&&
       ActionOwnerCapture(reload_fast_owner,actor,weapon)) {
        reload_fast_actor=actor;
        reload_fast_weapon=weapon;
        reload_fast_at=now;
    }
    ReloadKeyReset();
    return 1;
}
static void ReloadKeyInput(void* ring,void* packet,void* actor) {
    const bool down=packet&&(shortcut_down(&inspect_source)||shortcut_down(&inspect_default_source));
    const auto edges=actioninput::sampleButton(down,reload_gesture.down);
    if(!actor||!ring||!packet||field<u32>(ring,0x38)||!(field<u32>(packet,0x104)&1)) {
        ReloadKeyReset();
        ReloadFastClear();
        InspectClearRequest();
        return;
    }
    if(reload_gesture.phase==ReloadKeyIdle&&!edges.pressed&&!inspect_ticket.ready&&!reload_fast_actor)return;
    void* weapon=inspect_weapon(actor);
    if(reload_fast_actor&&(clock_ms()-reload_fast_at>=350||
                           !ActionOwnerLive(reload_fast_owner,actor,weapon)))ReloadFastClear();
    if(EquipmentReloadBlockedFor(actor,weapon)) {
        ReloadKeyReset();
        ReloadFastClear();
        InspectClearRequest();
        ((float*)packet)[32]=0;
        return;
    }
    if(InspectRequestLive()&&(inspect_ticket.actor!=actor||inspect_ticket.weapon!=weapon||
                             !inspect_safe(actor,weapon,packet)))InspectClearRequest();
    float& action=((float*)packet)[32];
    action=ReloadKeyDecision(packet,actor,weapon,down,edges,action);
}
extern "C" void __fastcall ModernReloadStart(void* complete,void*,u32 start) {
    typedef void (__thiscall* Original)(void*,u32);
    void* a=(u8*)complete+0x10;void* actor=local_actor();void* w=actor?inspect_weapon(actor):0;
    bool empty=false;ReloadPathNative path={0};
    bool match=(RuntimeConfig.modernReload||RuntimeConfig.adsReloadEnabled||RuntimeConfig.mcxChamberEnabled)&&actor&&reload_ammo(w)==a;
    bool nonempty=match&&reload_empty(a,empty)&&!empty;
    bool fast=nonempty&&reload_fast_actor==actor&&reload_fast_weapon==w&&clock_ms()-reload_fast_at<350&&ActionOwnerLive(reload_fast_owner,actor,w);
    void* temp=match?field<void*>(a,0x4c):0;
    void* zoom=match?field<void*>(w,0x18c):0;
    bool ads=zoom&&field<u32>(zoom,0xc)!=0&&nonempty&&reload_path_named(w,empty,fast,true,path);
    bool selected=RuntimeConfig.modernReload&&WeaponProfileIndex(w)<0&&nonempty&&temp&&field<u32>(temp,0x3c)==0&&(ads||reload_path(w,empty,fast,path));
    if(match){ReloadFastClear();ModernReloadClear();}
    const u32 generation=modern_reload_generation;
    McxChamberCapture(actor,w,a,start);McxReloadCapture(actor,w,a,start,fast);
    engine<Original>(0x622080)(complete,start);
    McxReloadAccepted();
    if(match&&!selected)RootNativeAccepted(actor,w,a,start);
    // Mechanical selection works independently of the ADS presentation switch.
    if(mcx_reload.actor&&mcx_reload.accepted&&!mcx_reload.applied){
        void *body=0,*trigger=0,*instance=0;RootDispatch(mcx_reload.context,body,trigger,instance);
    }
    McxReloadFinalizeAdmission();McxChamberAccepted();
    if(!selected||generation!=modern_reload_generation||field<u32>(a,0x3c)!=3)return;
    u32 nativeTicks=field<u32>(temp,0x10);float nativeSeconds=field<float>(temp,0xc);
    if(!nativeTicks||nativeTicks>100000||!(nativeSeconds>=.2f&&nativeSeconds<=60)){RootNativeAccepted(actor,w,a,start);return;}
    u32 commit=field<u32>(a,0x1c),end=field<u32>(a,0x20);
    if(end-start!=nativeTicks||commit-start>nativeTicks){RootNativeAccepted(actor,w,a,start);return;}
    float scaled=path.seconds*(float)nativeTicks/nativeSeconds;
    if(!(scaled>=1&&scaled<=100000)){RootNativeAccepted(actor,w,a,start);return;}
    if(!ActionOwnerCapture(modern_reload_owner,actor,w)){RootNativeAccepted(actor,w,a,start);return;}
    ReloadTicketNative& t=ModernReloadState;t.actor=actor;t.weapon=w;t.ammo=a;t.context=path.context;t.trigger=path.trigger;
    t.start=start;t.commit=commit;t.end=end;t.ticks=(u32)(int)(scaled+.5f);t.empty=empty;t.fast=fast;t.applied=0;t.ads=ads;
    t.body=path.body;t.pose=path.pose;t.seconds=path.seconds;
    t.instance=t.bodyTrigger=t.poseInstance=0;t.lastElapsed=0;t.reentryAds=0;
    t.zoomKeep=ads;
    // No timing changes until the matching visual reload notification is dispatched.
}
static bool ModernReloadContextLive(u32 generation,void* component,void* context) {
    const auto& t=ModernReloadState;
    return generation==modern_reload_generation&&t.actor&&t.context==context&&
        component&&modern_reload_owner.component==component&&modern_reload_owner.context==context&&
        ActionOwnerLive(modern_reload_owner,t.actor,t.weapon);
}
static bool ModernReloadPendingLive(u32 generation,void* component,void* context) {
    void* actor=local_actor();void* weapon=actor?inspect_weapon(actor):0;
    const auto& t=ModernReloadState;
    if(!RuntimeConfig.modernReload||t.applied||actor!=t.actor||weapon!=t.weapon||
       !ModernReloadContextLive(generation,component,context)||!field<u8>(weapon,0x1cc)||reload_ammo(weapon)!=t.ammo)return false;
    return field<u32>(t.ammo,0x3c)==3&&field<u32>(t.ammo,0x1c)==t.commit&&field<u32>(t.ammo,0x20)==t.end;
}
static bool ModernReloadMember(void* context,void* bundle,void* instance,void* trigger) {
    void* actual=0;
    return RootPlayedMember(context,bundle,instance,actual)&&actual==trigger;
}
// B420 Play can reuse and change any matching instance. An ADS pair must
// start from fresh bundles so a partial failure can retire only our own work.
static bool ModernReloadBundlesAbsent(void* context,void* body,void* pose) {
    const auto list=PlaybackInstanceList::Read(context);
    if(!list.head||list.count>128)return false;
    void* node=field<void*>(list.head,0);
    for(u32 i=0;i<list.count;i++,node=field<void*>(node,0)){
        if(!node||node==list.head)return false;
        void* instance=field<void*>(node,8);if(!instance)return false;
        void* bundle=field<void*>(instance,8);if(!bundle||bundle==body||bundle==pose)return false;
    }
    return node==list.head;
}
static void ModernReloadRetire(void* context,void* bundle,void* instance,void* trigger,bool rollback) {
    if(!ModernReloadMember(context,bundle,instance,trigger))return;
    typedef void (__thiscall* Active)(void*,bool);
    if(field<u8>(instance,0x34))engine<Active>(0x7fdfb0)(instance,false);
    // A rejected pair should not cover the native fallback during its fade.
    if(rollback){*(float*)((u8*)instance+0x1c)=0;*(float*)((u8*)instance+0x28)=0;}
}
static bool ModernReloadVisual(void* component,void* context,void* nativeTrigger) {
    auto& t=ModernReloadState;
    if(!ModernReloadOwnerValid()||t.dispatching||!nativeTrigger)return false;
    const u32 generation=modern_reload_generation;
    if(!ModernReloadPendingLive(generation,component,context))return false;
    typedef u32 (__cdecl* Tick)();const u32 elapsed=engine<Tick>(0x4c4420)()-t.start;
    if(elapsed>8||elapsed>=t.ticks){ModernReloadClear();return false;}
    ReloadPathNative path={0};
    if(!reload_path_named(t.weapon,t.empty!=0,t.fast!=0,t.ads!=0,path)||path.context!=context||path.trigger!=t.trigger||
       path.body!=t.body||path.pose!=t.pose||path.seconds!=t.seconds||
       (path.pose&&!ModernReloadBundlesAbsent(context,path.body,path.pose))){ModernReloadClear();return false;}
    // Detached optional definitions have low native priorities. Use the live
    // reload trigger for HIP and the named trigger for the verified ADS pair.
    void* trigger=path.pose?t.trigger:nativeTrigger;
    typedef void* (__thiscall* Play)(void*,void*,void*,u32,float,float);
    const auto play=engine<Play>(0x7f7a20);
    const u32 priority=path.pose?8000:field<u32>(nativeTrigger,0x24);
    t.dispatching=true;
    void* bodyInstance=play(context,trigger,path.body,priority,-1.0f,1.0f);
    void* poseInstance=0;
    if(path.pose&&ModernReloadPendingLive(generation,component,context)&&
       ModernReloadMember(context,path.body,bodyInstance,trigger)&&ModernReloadBundlesAbsent(context,path.pose,0))
        poseInstance=play(context,trigger,path.pose,priority+1,-1.0f,1.0f);
    if(!ModernReloadPendingLive(generation,component,context)||!ModernReloadMember(context,path.body,bodyInstance,trigger)||
       (path.pose&&!ModernReloadMember(context,path.pose,poseInstance,trigger))){
        if(path.pose&&ModernReloadContextLive(generation,component,context)){
            ModernReloadRetire(context,path.pose,poseInstance,trigger,true);
            ModernReloadRetire(context,path.body,bodyInstance,trigger,true);
        }
        if(generation==modern_reload_generation)ModernReloadClear();
        return false;
    }
    // Keep the original per-instance ammo commit ratio. Original update does the refill.
    void* a=t.ammo;
    u32 nativeTicks=t.end-t.start;
    u32 commitDelta=(u32)(int)((double)(t.commit-t.start)*(double)t.ticks/(double)nativeTicks);
    McxChamberRetime(t.actor,t.weapon,a,t.start,t.commit,t.end,t.start+commitDelta,t.start+t.ticks);
    *(u32*)((u8*)a+0x1c)=t.start+commitDelta;
    *(u32*)((u8*)a+0x20)=t.start+t.ticks;
    t.instance=bodyInstance;t.bodyTrigger=trigger;t.lastElapsed=0;
    t.poseInstance=poseInstance;t.poseWeight=1.0f;
    t.dispatching=false;t.applied=1;return true;
}

// The native zoom transition uses priority 10000, which calls clear-all before
// inserting its animation. Suppress only that visual transition during an
// accepted local ADS reload. FOV, zoom messages and child dispatch remain native.
static bool ModernReloadLive(void* context) {
    void* actor=local_actor();void* w=actor?inspect_weapon(actor):0;
    const auto& t=ModernReloadState;
    if(!ModernReloadOwnerValid()||!RuntimeConfig.modernReload||!t.ads||!t.applied||t.context!=context||!AdsReloadEnabledFor(t.weapon))return false;
    if(actor!=t.actor||w!=t.weapon||reload_ammo(w)!=t.ammo||field<u32>(t.ammo,0x3c)!=3)return false;
    return field<u32>(t.ammo,0x20)==t.start+t.ticks;
}
// This protects only the recorded mechanical body, including its contributing
// tail after the ammo timer. The ADS overlay has its separate native lifetime.
static void* ModernReloadMechanicalPresentation(void* context) {
    if(!ModernReloadOwnerValid())return 0;
    ReloadTicketNative& t=ModernReloadState;
    if(!RuntimeConfig.modernReload||!t.applied||t.context!=context||!t.body||!t.instance)return 0;
    void *actor=t.actor,*weapon=t.weapon,*ammo=t.ammo,*body=t.body,*instance=t.instance,*trigger=t.bodyTrigger;
    u32 start=t.start,ticks=t.ticks;
    if(!LocalInfantryAccess::aliveAndControlled(actor)||local_actor()!=actor||inspect_weapon(actor)!=weapon||
       !field<u8>(weapon,0x1cc)||reload_ammo(weapon)!=ammo||!ActionOwnerLive(modern_reload_owner,actor,weapon))return 0;
    void* ac=field<void*>(weapon,0x1a4);
    if(!ac||field<void*>(ac,0)!=engine<void*>(0x8f6ca0)||field<void*>(ac,4)!=context||
       field<u32>(ammo,0x20)!=start+ticks)return 0;
    u32 state=field<u32>(ammo,0x3c);if(state!=3&&state>1)return 0;
    if(t.actor!=actor||t.weapon!=weapon||t.ammo!=ammo||t.context!=context||t.start!=start||t.ticks!=ticks||
       t.body!=body||t.instance!=instance||t.bodyTrigger!=trigger||!ActionOwnerLive(modern_reload_owner,actor,weapon))return 0;
    if(!PlaybackInstanceList::ContainsUnique(PlaybackInstanceList::Read(context),instance)||
       field<void*>(instance,8)!=body||field<void*>(instance,0xc)!=trigger)return 0;
    float seconds=field<float>(body,0x1c),elapsed=field<float>(instance,0x10),weight=field<float>(instance,0x28);
    if(!(seconds>=.2f&&seconds<=30&&elapsed>=0&&elapsed<=seconds+2&&elapsed+.05f>=t.lastElapsed&&
         weight>=0&&weight<=1.01f&&(weight>.00001f||(elapsed<seconds&&(state==3||field<u8>(instance,0x34))))))return 0;
    t.lastElapsed=elapsed;return instance;
}
struct ReloadReentryProof {
    u32 root,start,end,ticks,ammoState,ammoEnd;
    void *actor,*weapon,*zoom,*ammo,*context,*body,*instance,*trigger,*resourceTrigger;
    ActionOwnerSession owner;
};
static const ReloadReentryProof* reload_reentry_pending;
static bool ReloadReentryProofLive(const ReloadReentryProof& p){
    const ActionOwnerSession& owner=p.root?root_reload_owner:modern_reload_owner;
    // Compare cells before dereferencing any recorded proxy: only the current
    // owning receipt may keep its reference alive after a getter callback.
    const u8 *a=(const u8*)&owner,*b=(const u8*)&p.owner;
    for(u32 i=0;i<sizeof(owner);i++)if(a[i]!=b[i])return false;
    if(!ActionOwnerLive(owner,p.actor,p.weapon)||!field<u8>(p.weapon,0x1cc)||
       field<void*>(p.weapon,0x18c)!=p.zoom||field<void*>(p.weapon,0x194)!=p.ammo||
       field<u32>(p.ammo,0x3c)!=p.ammoState||field<u32>(p.ammo,0x20)!=p.ammoEnd)return false;
    void* ac=field<void*>(p.weapon,0x1a4);
    if(!ac||field<void*>(ac,0)!=engine<void*>(0x8f6ca0)||field<void*>(ac,4)!=p.context)return false;
    if(p.root){
        if(root_reload.actor!=p.actor||root_reload.weapon!=p.weapon||root_reload.ammo!=p.ammo||
           root_reload.context!=p.context||root_reload.start!=p.start||root_reload.end!=p.end||root_reload.ticks!=p.ticks||
           root_reload.bundle!=p.body||root_reload.instance!=p.instance||root_reload.trigger!=p.trigger)return false;
    }else{
        if(ModernReloadState.actor!=p.actor||ModernReloadState.weapon!=p.weapon||ModernReloadState.ammo!=p.ammo||
           ModernReloadState.context!=p.context||ModernReloadState.start!=p.start||ModernReloadState.end!=p.end||ModernReloadState.ticks!=p.ticks||
           ModernReloadState.body!=p.body||ModernReloadState.instance!=p.instance||ModernReloadState.bodyTrigger!=p.trigger||
           ModernReloadState.trigger!=p.resourceTrigger||!ModernReloadState.applied)return false;
    }
    const auto list=PlaybackInstanceList::Read(p.context);
    return p.body&&p.instance&&PlaybackInstanceList::ContainsUnique(list,p.instance)&&
           field<void*>(p.instance,8)==p.body&&field<void*>(p.instance,0xc)==p.trigger;
}
static bool ReloadReentryProvisional(void* context){
    return reload_reentry_pending&&!reload_reentry_pending->root&&reload_reentry_pending->context==context&&
        ReloadReentryProofLive(*reload_reentry_pending);
}
// A hip-started optional reload gains ADS continuity only after a new physical
// ADS press passed the accepted-session entry checks below. Its body and ammo
// transaction stay the ones already dispatched; no Play or timer write occurs.
static void* ModernReloadPresentation(void* context) {
    if(!ModernReloadState.ads&&!ModernReloadState.reentryAds&&!ReloadReentryProvisional(context))return 0;
    if(!AdsReloadEnabledFor(ModernReloadState.weapon))return 0;
    return ModernReloadMechanicalPresentation(context);
}
static bool reload_reentry_down,reload_reentry_edge;
static void *reload_reentry_actor,*reload_reentry_weapon,*reload_reentry_event_zoom;
static void ReloadReentryInputBegin(void* ring,void* packet,void* actor){
    bool down=packet&&field<float>(packet,31*4)>.5f;
    bool edge=down&&!reload_reentry_down;reload_reentry_down=down;
    reload_reentry_edge=false;reload_reentry_event_zoom=0;
    reload_reentry_actor=actor;reload_reentry_weapon=actor?inspect_weapon(actor):0;
    void* zoom=reload_reentry_weapon?field<void*>(reload_reentry_weapon,0x18c):0;
    // Capture hip before Root's existing click helper can service this press.
    // An actual user exit on this packet must never become a new entry.
    reload_reentry_edge=edge&&ring&&packet&&!field<u32>(ring,0x38)&&zoom&&!field<u32>(zoom,0xc);
}
static u32 ReloadReentryRoute(void* actor,void* weapon){
    if(!AdsReloadEnabledFor(weapon))return 0;
    if(root_reload.actor==actor&&root_reload.weapon==weapon&&RootPresentationLive())return 1;
    if(ModernReloadState.actor==actor&&ModernReloadState.weapon==weapon&&
       ModernReloadMechanicalPresentation(ModernReloadState.context))return 2;
    return 0;
}
static bool ReloadReentrySession(void* actor,void* weapon){return ReloadReentryRoute(actor,weapon)!=0;}
static void ReloadReentryInputApply(void* ring,void* packet,void* actor){
    bool edge=reload_reentry_edge;reload_reentry_edge=false;
    if(!edge||RuntimeConfig.aimMode>2||!ring||!packet||!actor||!have_input||!raw_aim||
       (RuntimeConfig.aimMode&&!aim_held)||field<u32>(ring,0x38)||actor!=reload_reentry_actor)return;
    void* weapon=inspect_weapon(actor);
    if(weapon!=reload_reentry_weapon||!weapon||!field<u8>(weapon,0x1cc)||
       field<float>(packet,8*4)>.5f||field<float>(packet,13*4)>.5f||other_selection(packet,0)||
       quick_movement_active(actor)||EquipmentReloadBlockedFor(actor,weapon))return;
    void* zoom=field<void*>(weapon,0x18c);void* temp=zoom?field<void*>(zoom,0x20):0;
    if(!zoom||field<void*>(zoom,-4)!=weapon||field<u32>(zoom,0xc)||!temp||field<u32>(temp,8)!=31||
       zoom_level_count(zoom)<2||!engine<BoolMethod>(0x606830)((u8*)zoom-0x10))return;
    void* ac=field<void*>(weapon,0x1a4);void* ctx=ac?field<void*>(ac,4):0;
    if(bolt_template(zoom)){
        if(field<u8>(zoom,0x1c)||field<u8>(zoom,0x15)||bolt_playing(ac)||
           (ctx&&((field<u32>(ctx,8)&4)||playing_message(ctx,4))))return;
        void* ammo=reload_ammo(weapon);if(ammo&&field<u32>(ammo,0x3c)==1)return;
    }
    // Skip only this proven reload's ammo/playing_reload obstruction. Keep
    // native prone, equip deadline, fire and animation-component busy checks.
    if(!method<BoolMethod>(zoom,0xac)(zoom))return;
    typedef u32 (__cdecl* Tick)();
    if(field<u32>(weapon,0x1d0)>engine<Tick>(0x4c4420)())return;
    void* fire=field<void*>(weapon,0x184);
    if(fire&&method<BoolMethod>(fire,0x6c)(fire))return;
    if(ac&&method<BoolMethod>(ac,0x6c)(ac))return;
    void* wiface=(u8*)weapon+0x170;
    if(method<BoolMethod>(wiface,0x2c)(wiface)||inspect_weapon(actor)!=weapon||local_actor()!=actor)return;
    // The successful proof route is captured only after all native hard-gate
    // getters. No engine/object getter may intervene before its snapshot.
    u32 route=ReloadReentryRoute(actor,weapon);if(!route)return;
    ReloadReentryProof proof={0};proof.root=route==1;
    proof.actor=actor;proof.weapon=weapon;proof.zoom=zoom;
    if(proof.root){
        proof.ammo=root_reload.ammo;proof.context=root_reload.context;proof.start=root_reload.start;proof.end=root_reload.end;proof.ticks=root_reload.ticks;
        proof.body=root_reload.bundle;proof.instance=root_reload.instance;proof.trigger=root_reload.trigger;proof.owner=root_reload_owner;
    }else{
        proof.ammo=ModernReloadState.ammo;proof.context=ModernReloadState.context;proof.start=ModernReloadState.start;proof.end=ModernReloadState.end;proof.ticks=ModernReloadState.ticks;
        proof.body=ModernReloadState.body;proof.instance=ModernReloadState.instance;proof.trigger=ModernReloadState.bodyTrigger;proof.resourceTrigger=ModernReloadState.trigger;proof.owner=modern_reload_owner;
    }
    proof.ammoState=field<u32>(proof.ammo,0x3c);proof.ammoEnd=field<u32>(proof.ammo,0x20);
    if(field<u32>(zoom,0xc)||!ReloadReentryProofLive(proof))return;
    // Only the native setter's synchronous callbacks may borrow this exact
    // authority. The durable HIP-entry marker is committed after success.
    const ReloadReentryProof* previous=reload_reentry_pending;reload_reentry_pending=&proof;
    engine<SetZoomMethod>(0x606c20)((u8*)zoom-0x10,1,false);
    reload_reentry_pending=previous;
    if(field<u32>(zoom,0xc)!=1||!ReloadReentryProofLive(proof))return;
    if(proof.root)root_reload.zoomKeep=1;
    else{ModernReloadState.reentryAds=1;ModernReloadState.zoomKeep=1;}
    if(!RuntimeConfig.aimMode)reload_reentry_event_zoom=zoom;
    void* animation=field<void*>(weapon,0x190);
    if(animation)method<VoidMethod>(animation,0x88)(animation);
}
static void ReloadHybridInputApply(void* ring,void* packet,void* actor){
    if(RuntimeConfig.aimMode&&RuntimeConfig.aimMode<=2){
        // Preserve final HybridAimStep intent and all real release cancels.
        RootZoomIntentInput(ring,packet,actor,false,true);
        void* weapon=actor?inspect_weapon(actor):0;void* zoom=weapon?field<void*>(weapon,0x18c):0;
        // Level zero needs a new physical press, never a still-held old latch.
        // The one-shot entry below owns its native hard gates for both routes.
        if(zoom&&!field<u32>(zoom,0xc)&&aim_held)return;
    }
    RootHybridReloadApply(ring,packet,actor);
}
static bool ReloadReentryEvent(void* zoom,u32 event){
    if(event!=7||zoom!=reload_reentry_event_zoom)return false;
    reload_reentry_event_zoom=0;
    // Only the native event paired with this packet's manually served click.
    // The next distinct input packet clears this receipt before any new edge.
    // FB-01: after a hip reload re-entry, N-03a PostUpdate may promote level 1 to
    // the remembered main level before the native event7 arrives; the receipt is
    // still this packet's paired click, so any committed ADS level must consume it.
    return !RuntimeConfig.aimMode&&have_input&&raw_aim&&field<u32>(zoom,0xc)!=0&&
        local_actor()==reload_reentry_actor&&inspect_weapon(reload_reentry_actor)==reload_reentry_weapon&&
        zoom==field<void*>(reload_reentry_weapon,0x18c)&&ReloadReentrySession(reload_reentry_actor,reload_reentry_weapon);
}
// -1: no accepted session for this current zoom; 0: keep the native zoom
// behavior; 1: keep an existing ADS level, never restore level zero.
// A rejected accepted session must not fall back to the pre-accept pose cache.
static int ReloadAcceptedZoomGuard(void* zoom){
    void* actor=local_actor();void* weapon=actor?inspect_weapon(actor):0;
    if(!actor||!weapon||!zoom||zoom!=field<void*>(weapon,0x18c))return -1;
    if(!AdsReloadEnabledFor(weapon))return 0;
    bool root=root_reload.actor==actor&&root_reload.weapon==weapon;
    bool modern=ModernReloadState.actor==actor&&ModernReloadState.weapon==weapon;
    // The optional route records its accepted ammo transaction before visual
    // dispatch. Keep its existing resource-based admission until applied.
    if(modern&&!ModernReloadState.applied){
        if(!ModernReloadState.zoomKeep||!ActionOwnerLive(modern_reload_owner,actor,weapon))return 0;
        return -1;
    }
    if(!root&&!modern)return -1;
    if(!field<u32>(zoom,0xc))return 0;
    if(root&&root_reload.zoomKeep&&RootPresentationLive()&&root_reload.zoomKeep&&
       root_reload.actor==actor&&root_reload.weapon==weapon&&zoom==field<void*>(weapon,0x18c)&&field<u32>(zoom,0xc))return 1;
    if(modern&&ModernReloadState.zoomKeep&&ModernReloadPresentation(ModernReloadState.context)&&ModernReloadState.zoomKeep&&
       ModernReloadState.actor==actor&&ModernReloadState.weapon==weapon&&zoom==field<void*>(weapon,0x18c)&&field<u32>(zoom,0xc))return 1;
    return 0;
}
// The native SwitchMessageTrigger has already committed its mask. Its
// priority-10000 Play clears the whole context, including the reload body.
// Match the bound graph before resource remapping, never just bit 16.
static bool ReloadDedicatedSwitch(void* context,void* trigger,void* bundle,u32 priority){
    const auto& aim=aim_mode_switch_state;
    if(!aim.checked||!context||!trigger||!bundle||priority!=10000||context!=aim.context||trigger!=aim.trigger||
       !(field<u32>(context,8)&4)||
       aim.profileFactory!=field<void*>(context,0x48)||!ActionOwnerLive(aim_switch_owner,aim.actor,aim.weapon))return false;
    void* original=aim.authored.authored.nativeTransition;
    return bundle==(original?original:aim.transition);
}
static float ReloadSwitchSeconds(void* context,void* bundle){
    const auto& route=aim_mode_switch_state.authored.authored;
    const float configured=route.nativeTransition?route.playback[WeaponProfile::AuthoredSideTransition].seconds:
        WeaponProfilePlayback(context,WeaponProfile::MainToSide).seconds;
    void* clip=route.nativeTransition?aim_mode_switch_state.transition:bundle;
    if(!clip)return 0;
    float speed=1;
    if(WeaponActionSetRateForLength(clip,configured,speed))return configured;
    return field<float>(clip,0x1c);
}
extern "C" void* __fastcall ModernReloadZoomTransition(void* context,void*,void* trigger,void* bundle,u32 priority,float start,float speed) {
    using Decision=SightSwitch::Decision;
    const u32 message=SightSwitch::message(trigger,priority);
    const bool side=message==16&&ReloadDedicatedSwitch(context,trigger,bundle,priority);
    const bool protect=message==4||side;
    if(protect&&RootPresentationLive(context)){
        if(side){
            auto& blend=root_reload.sightSwitch;
            blend.duration=0;
            if(root_cache.valid&&root_cache.context==context&&root_cache.weapon==root_reload.weapon&&
               root_cache.actor==root_reload.actor&&root_cache.hasLastShown&&root_cache.hasLastAdsShown&&root_cache.hasLastShownAim)
                blend.begin(root_cache.lastShownAim,root_cache.lastShownAt,clock_ms(),field<u32>(context,8)&16,ReloadSwitchSeconds(context,bundle));
        }
        SightSwitch::observe(context,message,priority,Decision::KeepReload,trigger,bundle,root_reload.instance);
        return 0;
    }
    // Manual zoom exit remains native during shift; only its generated
    // post-fire event is consumed by HoldEvent. Never freeze an aimed pose.
    if(message){
        void* instance=protect?ModernReloadPresentation(context):nullptr;
        SightSwitch::observe(context,message,priority,instance?Decision::KeepModern:Decision::Native,trigger,bundle,instance);
        if(instance)return instance;
    }
    typedef void* (__thiscall* Play)(void*,void*,void*,u32,float,float);
    return engine<Play>(0x7f7a20)(context,trigger,bundle,priority,start,speed);
}
// Per-instance blending leaves shared weapon assets, timing and sound untouched.
extern "C" void __fastcall ModernReloadBlend(void* instance,void* context,float dt) {
    auto& t=ModernReloadState;
    if(!instance||(instance!=t.instance&&instance!=t.poseInstance)||!ModernReloadLive(context))return;
    const bool pose=t.poseInstance==instance;
    if((!pose&&instance!=t.instance)||!ModernReloadMember(context,pose?t.pose:t.body,instance,t.bodyTrigger))return;
    float elapsed=field<float>(instance,0x10),left=t.seconds-elapsed;
    float weight=elapsed/.15f;if(weight>1)weight=1;
    float tail=left/.15f;if(tail<weight)weight=tail;
    if(pose) {
        void* z=field<void*>(t.weapon,0x18c);
        if(z&&!field<u32>(z,0xc)&&dt>0&&dt<1)t.poseWeight-=dt/.15f;
        if(t.poseWeight<0)t.poseWeight=0;
        if(t.poseWeight<weight)weight=t.poseWeight;
    }
    if(weight<0)weight=0;
    *(float*)((u8*)instance+0x1c)=weight;
    *(float*)((u8*)instance+0x28)=weight*weight;
}

extern "C" bool __fastcall ModernReloadMessage(void* trigger,void*,void* context) {
    ModernReloadOwnerValid();
    if(McxReloadVisual(trigger,context))return true;
    if(RootMechanicalMessage(trigger,context))return true;
    ReloadTicketNative& t=ModernReloadState;
    if(RuntimeConfig.modernReload && t.actor && t.context==context &&
       (field<u32>(trigger,0x30)==2 || (t.ads && field<u32>(trigger,0x30)==1)) && (field<u32>(context,8)&2)) {
        void* actor=local_actor();void* w=actor?inspect_weapon(actor):0;
        if(ModernReloadOwnerValid()&&t.context==context&&actor==t.actor && w==t.weapon && reload_ammo(w)==t.ammo && field<u32>(t.ammo,0x3c)==3) {
            if(t.applied){
                if(field<u32>(t.ammo,0x20)==t.start+t.ticks&&ModernReloadMember(context,t.body,t.instance,t.bodyTrigger))return true;
            }else if(ModernReloadVisual(field<void*>(w,0x1a4),context,trigger))return true;
        }
    }
    typedef bool (__thiscall* Original)(void*,void*);
    bool accepted=engine<Original>(0x7ff240)(WeaponNativeFireRoute(trigger,context),context);
    BoltFallbackMessage(trigger,context); // original fire first, then normal shift
    return accepted;
}


// Only an accepted local magazine reload with a complete ADS resource pair
// may suppress the native forced zoom reset. All other reset reasons stay native.
static bool ModernReloadKeepZoom(void* z) {
    int accepted=ReloadAcceptedZoomGuard(z);if(accepted>=0)return accepted!=0;
    if(RootKeepZoom(z))return true;
    void* actor=local_actor();void* w=actor?inspect_weapon(actor):0;
    void* a=reload_ammo(w);bool empty=false;ReloadPathNative path={0};
    bool fast=reload_fast_actor==actor&&reload_fast_weapon==w&&clock_ms()-reload_fast_at<350&&ActionOwnerLive(reload_fast_owner,actor,w);
    bool hold=RuntimeConfig.aimMode==0||aim_held;
    if(RuntimeConfig.modernReload&&hold&&a&&z==field<void*>(w,0x18c)&&
       field<u32>(z,0xc)&&field<u32>(a,0x3c)>=2&&field<u32>(a,0x3c)<=3&&
       field<void*>(a,0x4c)&&field<u32>(field<void*>(a,0x4c),0x3c)==0&&
       reload_empty(a,empty)&&reload_path_named(w,empty,fast,true,path))return true;
    return false;
}
extern "C" void __fastcall ModernReloadZoomReset(void* z,void*) {
    if(!ModernReloadKeepZoom(z)&&!RootKeepCompletedZoom(z))engine<VoidMethod>(0x606d10)(z);
}
extern "C" void __fastcall ModernReloadZoomState(void* weapon,void*,u32 level) {
    void* z=weapon?field<void*>(weapon,0x18c):0;
    if(level==0&&z&&ModernReloadKeepZoom(z))return;
    engine<EventMethod>(0x5dffa0)(weapon,level);
}
static void ModernReloadAdsUpdate(void* z) {
    const auto& t=ModernReloadState;
    if(!RuntimeConfig.modernReload||!t.actor||!t.ads||!t.applied||!z||!t.poseInstance)return;
    void* actor=local_actor();void* w=actor?inspect_weapon(actor):0;
    if(!ModernReloadOwnerValid()||actor!=t.actor||w!=t.weapon||field<void*>(w,0x18c)!=z)return;
    if(field<u32>(z,0xc)!=0)return;
    ModernReloadRetire(t.context,t.pose,t.poseInstance,t.bodyTrigger,false);
}

// DefaultZoomComp reload notification (not the ordinary zoom setter).
extern "C" void __fastcall ModernReloadZoomNotice(void* z,void*,u32 state) {
    int accepted=ReloadAcceptedZoomGuard(z);
    if(accepted>=0){if(!accepted)engine<EventMethod>(0x606e00)(z,state);return;}
    ModernReloadOwnerValid();
    if(RootKeepZoom(z)||(state==0&&RootKeepCompletedZoom(z)))return;
    if((state==2||state==3)&&ModernReloadKeepZoom(z))return;
    // Keep the completed ADS transaction steady at its normal end; an early
    // cancel, changed owner or late unrelated notice still follows native cleanup.
    ReloadTicketNative& t=ModernReloadState;
    if(state==0&&RuntimeConfig.modernReload&&t.ads&&t.applied&&field<u32>(z,0xc)&&
       (RuntimeConfig.aimMode==0||aim_held)){
        void* actor=local_actor();void* w=actor?inspect_weapon(actor):0;
        if(actor==t.actor&&w==t.weapon&&field<void*>(w,0x18c)==z&&reload_ammo(w)==t.ammo&&
           field<u32>(t.ammo,0x3c)==0){
            typedef u32 (__cdecl* Tick)();u32 elapsed=engine<Tick>(0x4c4420)()-t.start;
            if(elapsed>=t.ticks&&elapsed-t.ticks<=4)return;
        }
    }
    engine<EventMethod>(0x606e00)(z,state);
}
