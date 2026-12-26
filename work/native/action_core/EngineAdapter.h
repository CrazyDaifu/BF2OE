#pragma once
#include "ActionCore.h"
#include "ActionFrameIdentity.h"
// Publish the raw input snapshot before action handlers write the packet.
static bool ActionCoreInspectTracked(void*,void*,void*);
namespace ActionCore {
struct Frame {
    Word abi,size;volatile Word revision;Word captures;
    InputSnapshot input;
    ActionFacts facts;
};
namespace EngineAdapter {
enum Offset { Control=0x154,CurrentWeaponMethod=0x74,Active=0x1cc,
    FireComp=0x184,ZoomComp=0x18c,AmmoComp=0x194,AnimationComp=0x1a4 };
static void clearFacts(ActionFacts& f) {
    f.actor=f.weapon=f.context=f.actorEpoch=f.weaponEpoch=f.known=0;
    f.localInfantry=f.inputBlocked=f.weaponActive=f.alive=0;
    f.ammoState=f.fireState=f.zoomed=f.reloadPlaying=f.deploying=f.weaponBusy=0;
    f.moving=f.sprinting=f.quickMask=f.inspectTracked=0;
    f.reload.variant=ReloadUnknown;f.reload.phase=ReloadUnobserved;
    f.reload.acceptedKnown=f.reload.animationPlaying=f.reload.completionKnown=0;
    f.reload.timingKnown=f.reload.startedAt=f.reload.durationMs=0;
}
static void build(ActionFacts& f,const InputSnapshot& s) {
    clearFacts(f);f.known=LocalKnown;f.inputBlocked=!s.packet||!s.ring||s.blocked;
    if(f.inputBlocked)return;
    void* actor=local_actor();if(!actor)return;
    f.actor=(Word)actor;f.localInfantry=1;
    f.moving=(valid(s,0)&&(value(s,0)>.1f||value(s,0)<-.1f))||
             (valid(s,3)&&(value(s,3)>.1f||value(s,3)<-.1f));
    // A mask describes existing transactions, never inferred FireComp phases.
    if((grenade_actor==actor&&grenade_phase)||grenade_strike.actor==actor)f.quickMask|=1;
    if((melee_actor==actor&&melee_pending)||melee_strike.actor==actor)f.quickMask|=2;
    if(return_action.actor==actor||return_guard.actor==actor||melee_return_actor==actor)f.quickMask|=4;
    void* control=(u8*)actor+Control;
    void* vt=field<void*>(control,0);
    if(!vt||!field<void*>(vt,CurrentWeaponMethod))return;
    typedef void* (__thiscall* Current)(void*,u32);
    void* weapon=method<Current>(control,CurrentWeaponMethod)(control,0);
    if(!weapon)return;f.weapon=(Word)weapon;
    void* weaponTable=field<void*>(weapon,0);
    if(!weaponTable||!field<void*>(weaponTable,0xc))return;
    typedef void* (__thiscall* Query)(void*,u32);
    if(method<Query>(weapon,0xc)(weapon,*engine<u32*>(0x91c3dc))!=(u8*)weapon+0x170)return;
    f.weaponActive=field<u8>(weapon,Active)!=0;f.known|=ActiveKnown;
    void* ammo=field<void*>(weapon,AmmoComp);
    if(ammo&&field<void*>(ammo,0)==engine<void*>(0x8f5420)) {
        f.ammoState=field<u32>(ammo,0x3c);f.known|=AmmoKnown;
        if(f.ammoState==2){f.reload.acceptedKnown=1;f.reload.phase=ReloadAccepted;}
    }
    void* zoom=field<void*>(weapon,ZoomComp);
    if(!zoom){f.known|=ZoomKnown;}
    else if(field<void*>(zoom,0)==engine<void*>(0x8f58f8)) {
        f.zoomed=field<u32>(zoom,0xc)!=0;f.known|=ZoomKnown;
    }
    void* animation=field<void*>(weapon,AnimationComp);
    // Restrict the extra traversal to the same observed 1P component layouts.
    if(animation&&field<void*>(animation,0)==engine<void*>(0x8f6ca0)) {
        void* ctx=field<void*>(animation,4);
        if(ctx) {
            f.context=(Word)ctx;f.known|=AnimationKnown;
            f.deploying=field<u8>(ctx,0x59)||field<u8>(ctx,0x5a)||field<u8>(ctx,0x5b);
            f.reloadPlaying=playing_reload(ctx);
            f.reload.animationPlaying=f.reloadPlaying;
            f.inspectTracked=ActionCoreInspectTracked(actor,weapon,ctx);
        }
    }
    // Life, FireComp state and general busy state have no snapshot proof here.
    // Their Known bits remain clear; the action handlers own their live checks.
}
}
}
extern "C" ActionCore::Frame ActionCoreFrame={1,sizeof(ActionCore::Frame),0,0};
extern "C" ActionCore::Trace ActionCoreTrace={0,0};
static ActionCore::Context action_core_context;
static void CaptureActionCore(void* ring,void* packet,bool force=false) {
    using namespace ActionCore;
    Frame& f=ActionCoreFrame;
    Word serial=ring?field<u32>(ring,0x28):0,blocked=ring?field<u32>(ring,0x38):1;
    bool actorIdentityChange=false,weaponIdentityChange=false;bool identityChanged=ActionFrameIdentityScan(ring,packet,actorIdentityChange,weaponIdentityChange);
    const bool samePacket=f.captures&&f.input.ring==(Word)ring&&f.input.packet==(Word)packet&&
        f.input.serial==serial&&f.input.blocked==blocked;
    if(!force&&samePacket&&!identityChanged)return;
    ++f.revision; // odd while publishing; external readers retry mismatched revisions
    // An owner change refreshes facts even on a duplicate packet. Its words may
    // already contain action-handler output, so retain the first raw input copy.
    // A pending native dive binding edge can request a deliberate recapture.
    if(!samePacket||force){
        f.input.ring=(Word)ring;f.input.packet=(Word)packet;f.input.serial=serial;f.input.blocked=blocked;
        f.input.now=clock_ms();
        // Volatile reads prevent the compiler from emitting an imported memcpy.
        const volatile Word* data=(const volatile Word*)packet;
        for(Word i=0;i<70;i++)f.input.words[i]=packet?data[i]:0;
        f.input.reloadHeld=packet&&(shortcut_down(&inspect_source)||shortcut_down(&inspect_default_source));
        f.input.knifeHeld=packet&&shortcut_down(&melee_source);
        f.input.grenadeHeld=packet&&shortcut_down(&grenade_source);
    }
    EngineAdapter::build(f.facts,f.input);
    action_core_context.update(f.facts.actor,f.facts.weapon,(Word)ring,f.facts.inputBlocked,actorIdentityChange,weaponIdentityChange);
    f.facts.actorEpoch=action_core_context.actorEpoch;f.facts.weaponEpoch=action_core_context.weaponEpoch;
    ++f.captures;++f.revision;
    Intent observed={ObserveFrame,Physical,f.captures};Decision d=decision(Pass);
    ActionCoreTrace.append(serial,f.facts.actorEpoch,f.facts.weaponEpoch,observed,d);
}
