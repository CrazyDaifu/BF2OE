#pragma once
#include "../../../lens-mvp/source/display_settings_protocol.hpp"
#include "../../../lens-mvp/source/lens_thermal_style.hpp"
#include "LensMovementQualification.h"
#include "../../../lens-mvp/source/hud_gui_reference.hpp"
#include "../../../lens-mvp/source/mcx_optic_protocol.hpp"
// One callback dispatches all four packets. An alias silently turns the later
// operation into an unreachable branch, even when the payload tags differ.
static_assert(bf2oe_mcx_optic::Request!=bf2oe_lens_effect::WeaponSettingsRequest&&
              bf2oe_mcx_optic::Request!=bf2oe_lens_thermal::Request&&
              bf2oe_mcx_optic::Request!=bf2oe_lens_effect::AdsHudReferenceRequest&&
              bf2oe_mcx_optic::Request!=bf2oe_lens_effect::AdsReticleSightRequest,
              "MCX optic state requires a distinct EffectControl request");
static u32 McxLensOpticSelection(u32 player,u32 actor,u32 weapon);
static u32 ScarLensSight(u32 player,u32 actor,u32 weapon);
static bool Mk47UsesDirectSideReticle(void* weapon,void* zoom);
static u32 LensReticleSight(void* weapon,void* zoom);
static u32 LensHudSight(void* weapon,void* zoom);
static bool ProfileSideHudIndex(void* weapon,void* hud,u32& index);
// Included after the ordinary native FOV reader. This changes only the outgoing
// local camera input; native Player C0/C4 and their timing remain untouched.
namespace LensFovCoupling {
static u32 bits(float value) {union {float f;u32 u;} v;v.f=value;return v.u;}
static float value(u32 raw) {union {float f;u32 u;} v;v.u=raw;return v.f;}
static bool read(bf2oe_fov_probe::Sample& sample) {
    return BF2OELensFovProbeRead(&sample)!=0;
}
static bool receiverScale(void* receiver,u32 vptr,u32 slot,u32 base,float& scale) {
    // Receiver is borrowed from the native call which already read its vtable.
    // Only a verified R6 receiver is dereferenced, immediately before its own
    // slot18 reads this same +30 value; no retained receiver is dereferenced.
    if(!receiver||!base||vptr!=base+0x21c968u||slot!=base+0x1c2b80u||
           field<u32>(receiver,0)!=vptr||field<u32>((void*)vptr,0x18)!=slot||
           field<u32>((void*)vptr,0x1c)!=base+0x1c2bd0u||field<u8>((void*)base,0x23b400)!=0||
           !LensFovPolicy::angle(field<float>((void*)base,0x267d08)))return false;
        scale=field<float>(receiver,0x30);
    float a;return LensFovPolicy::factor(scale,a);
}
static bool sameOwner(const bf2oe_fov_probe::Sample& s) {
    return s.player&&s.actor&&s.weapon&&s.zoom&&s.player==state.player&&s.actor==state.actor&&
           s.weapon==state.weapon&&s.zoom==state.zoom;
}
static bool sameTicket(const bf2oe_fov_probe::Sample& s) {return sameOwner(s)&&s.level==state.level;}
// Only a proven generic SIDE presentation may continue a disappearing lens
// compensation. It never grants a new lens effect or writes Player C0/C4/C8. Dedicated
// MCX/MK47 do not satisfy DefaultSideFovBinding and keep their original path.
struct GenericHandover {
    bool active,originTrial,originUnmoved;LensFovEpisode::Identity id;LensFovEpisode::Policy policy;
    u32 target,attempt,configuration,thread,originTarget,originCurrent;float fromNative,fromOutput,progress;
};
static GenericHandover genericHandover={};
static void stopGenericHandover(){genericHandover=GenericHandover();}
static bool genericBinding(const bf2oe_fov_probe::Sample& s){
    void *p,*a,*w,*c,*z;
    if(SlideP1::state.mode==SlideP1::Active||DiveP0::state.active)return false;
    return DefaultSideFovBinding(p,a,w,c,z)&&(u32)p==s.player&&(u32)a==s.actor&&
        (u32)w==s.weapon&&(u32)z==s.zoom;
}
static u32 thread() {typedef u32 (__stdcall* ThreadId)();return (*engine<ThreadId*>(0x87f104))();}
static void rejectContext(u32 attempt) {invalid(attempt);if(enter()){stopGenericHandover();episode.invalidate();learningReceipt=0;clear();diagnostic.reason=bf2oe_fov_diagnostic::CameraFallback;leave();}}
static u32 fallback(u32 raw) {
    // This invocation has displayed native gain. A later camera must not resume
    // an older, smaller outer gain: a fresh request1 rebases at that camera.
    // Retire even an arm created by a nested read during this same attempt.
    const u32 barrier=nextAttempt();invalid(barrier?barrier:0xffffffffu);
    if(enter()){stopGenericHandover();episode.invalidate();learningReceipt=0;cameraDiagnostic.valid=cameraDiagnostic.ready=0;diagnostic.phase=bf2oe_fov_diagnostic::Idle;diagnostic.reason=bf2oe_fov_diagnostic::CameraFallback;diagnostic.mappedPermille=0;leave();}
    return raw;
}
struct Parameters {
    float ratio,threshold,coefficient;
    u32 enabled,strength;
    bool coupled;
    u32 key() const {return enabled|(strength<<1);}
};
static void weaponThreshold(Parameters& p,u32 effects){
    if(effects&bf2oe_lens_effect::BypassMagnificationThreshold)p.threshold=0.0f;
}
static bool sessionCoupled(const Parameters& p){
    return p.coupled&&episode.mode==1&&episode.active&&episode.coupled&&!episode.blocked&&
        episode.policy.ratio==bits(p.ratio)&&episode.policy.threshold==bits(p.threshold)&&episode.policy.strength==p.strength&&episode.policy.coefficient==bits(p.coefficient);
}
// Called under the existing coupling lock, after the actual-camera read and
// current generic ownership proof. Only a fresh completed output may anchor it.
static void prepareGenericHandover(const bf2oe_fov_probe::Sample& s,
        const LensFovEpisode::Identity& id,const LensFovEpisode::Policy& policy,
        const LensFovEpisode::Completed& previous,bool generic,bool configured,
        u32 attempt,u32 present,u32 configuration){
    const bool history=previous.valid&&previous.attempt&&previous.attempt+1u==attempt&&
        LensFovEpisode::sameWeapon(previous.id,id)&&
        LensFovEpisode::samePolicy(previous.policy,policy)&&u32(present-previous.present)<=1u&&
        LensFovPolicy::angle(value(previous.nativeCurrent))&&LensFovPolicy::angle(value(previous.output));
    if(!generic||!configured||episode.mode!=1||!history||id.level>1||
       (genericHandover.active&&(!LensFovEpisode::sameWeapon(genericHandover.id,id)||
        !LensFovEpisode::samePolicy(genericHandover.policy,policy)||genericHandover.configuration!=configuration||
        genericHandover.thread!=thread()))){stopGenericHandover();return;}
    const bool changed=previous.nativeTarget!=bits(s.nativeTarget);
    if(!genericHandover.active&&!(s.ads&&s.level&&previous.coupled&&state.armedThread==thread()&&
        episode.active&&episode.coupled&&!episode.blocked&&!episode.released&&
        LensFovEpisode::same(episode.id,id)&&LensFovEpisode::samePolicy(episode.policy,policy)&&
        LensFovEpisode::same(previous.id,id)&&changed))return;
    if(genericHandover.active)genericHandover.originUnmoved=genericHandover.originUnmoved&&
        !episode.released&&previous.nativeCurrent==genericHandover.originCurrent&&
        bits(s.nativeCurrent)==genericHandover.originCurrent;
    // Exact cancellation before ANY native movement returns to the same
    // already-coupled MAIN episode. With zero native span there is no new
    // trajectory to time; dropping its unchanged compensation would snap.
    // Never restore after release, movement, invalidation, or a different target.
    if(genericHandover.active&&genericHandover.originUnmoved&&genericHandover.progress==0&&s.ads&&s.level&&
       episode.active&&!episode.released&&LensFovEpisode::same(episode.id,id)&&LensFovEpisode::samePolicy(episode.policy,policy)&&
       genericHandover.originTarget==episode.target&&bits(s.nativeTarget)==episode.target&&
       genericHandover.originCurrent==genericHandover.originTarget&&
       previous.nativeCurrent==genericHandover.originCurrent&&bits(s.nativeCurrent)==genericHandover.originCurrent){
        episode.coupled=true;episode.blocked=false;episode.trial=genericHandover.originTrial;
        stopGenericHandover();return;
    }
    if(!genericHandover.active||genericHandover.target!=bits(s.nativeTarget)){
        if(!genericHandover.active){genericHandover.originTrial=episode.trial;
            genericHandover.originTarget=episode.target;genericHandover.originCurrent=previous.nativeCurrent;
            genericHandover.originUnmoved=bits(s.nativeCurrent)==previous.nativeCurrent;}
        genericHandover.active=true;genericHandover.id=id;genericHandover.policy=policy;
        genericHandover.configuration=configuration;genericHandover.thread=thread();
        genericHandover.target=bits(s.nativeTarget);genericHandover.fromNative=value(previous.nativeCurrent);
        genericHandover.fromOutput=value(previous.output);genericHandover.progress=0;
    }
    genericHandover.attempt=attempt;
}
static u32 genericHandoverOutput(u32 raw,u32 attempt){
    if(!genericHandover.active)return raw;
    if(genericHandover.attempt!=attempt||!cameraDiagnostic.ready||cameraDiagnostic.attempt!=attempt||
       cameraDiagnostic.current!=raw||cameraDiagnostic.target!=genericHandover.target||
       cameraDiagnostic.present!=(u32)presentEpoch){stopGenericHandover();return raw;}
    float output;
    if(!LensFovPolicy::nativeHandover(genericHandover.fromNative,value(genericHandover.target),
            value(raw),genericHandover.fromOutput,genericHandover.progress,output)){
        stopGenericHandover();return raw;
    }
    if(genericHandover.progress>=1)stopGenericHandover();
    return bits(output);
}
static bool parameters(Parameters& p) {
    const u32 r=BF2OELensMagnificationPermille(),t=BF2OELensMinimumMagnificationPermille();
    p.enabled=BF2OELensFovCouplingEnabled();p.strength=BF2OELensFovCompensationPercent();
    const u32 k=BF2OELensFinalMagnificationCoefficientPermille();
    if(r<1100u||r>4000u||r%100u||t<1000u||t>8000u||t%100u||
       p.enabled>1u||p.strength>100u||k<1000u||k>2000u||k%100u)return false;
    p.ratio=float(r)/1000.0f;p.threshold=float(t)/1000.0f;p.coefficient=float(k)/1000.0f;
    // A weapon may bypass zoom admission, independently of the global coupling settings.
    p.coupled=p.enabled&&p.strength&&t>=r;return true;
}
static LensMovementQualification::Snapshot movementOverlay() {
    // Match the setter dispatch exactly: an Active Slide owns the path even
    // when its feature is disabled; never borrow a stale Dive underneath it.
    const bool slide=SlideP1::state.mode==SlideP1::Active;
    const bool dive=!slide&&DiveP0::state.active;
    if(!slide&&!dive)return {};
    const auto& fov=slide?SlideP1::fov:DiveP0::fov;
    const u32 percent=slide?RuntimeConfig.slideFovPercent:RuntimeConfig.diveFovPercent;
    const float expected=slide?SlideP1::boostedFov(fov.rawTarget):DiveP0::boostedFov(fov.rawTarget);
    return {slide?LensMovementQualification::Slide:LensMovementQualification::Dive,
        (slide?SlideP1::enabled():DiveP0::enabled())?1u:0u,fov.engaged,(u32)fov.player,
        (u32)fov.actor.object,fov.actor.id,fov.rawWasZero,bits(fov.rawTarget),percent,bits(expected)};
}
static u32 currentMk47AuthoredTarget(const bf2oe_fov_probe::Sample& sample,const LensFovEpisode::Identity& confirmedIdentity,const LensMovementQualification::Snapshot& identityOverlay){
    // Verify the exact unmodified setter and authored zoom entry outside the
    // coupling lock. An overlay, or an arbitrary setter alone, is insufficient.
    u32 authored=0;
    if(identityOverlay.active&&identityOverlay.engaged&&
       sample.setterMatched&&sample.setterSerial&&sample.setterSerial!=0xffffffffu&&
       bits(sample.setterTarget)==identityOverlay.rawTarget&&Mk47LensSight(sample.player,sample.actor,sample.weapon)==1&&
       field<u32>((void*)sample.zoom,0x20)==confirmedIdentity.templ){
        const u32 count=zoom_level_count((void*)sample.zoom);
        if(sample.level&&sample.level==confirmedIdentity.level&&sample.level<count){
            const u32 entries=field<u32>((void*)confirmedIdentity.templ,0x18);
            if(entries)authored=field<u32>((void*)entries,sample.level*sizeof(float));
        }
    }
    return authored;
}
static bool confirmedQualification(const bf2oe_fov_probe::Sample& sample,const Parameters& p,float scale,
                                   bool identityValid,const LensFovEpisode::Identity& identity,bool settling=false) {
    if(!identityValid||identity.level!=sample.level)return false;
    const LensFovEpisode::Policy policy{bits(p.ratio),bits(p.threshold),p.strength,bits(p.coefficient),bits(sample.nativeDefault),bits(scale)};
    if(settling)return LensMovementQualification::permitsSettling(episode,identity,policy,sample.nativeTarget,sample.nativeCurrent);
    const auto before=movementOverlay();
    return LensMovementQualification::permits(episode,identity,policy,before,sample.nativeTarget)&&
        LensMovementQualification::same(before,movementOverlay());
}
static void recordCameraDiagnostic(const bf2oe_fov_probe::Sample& sample,float scale,u32 raw,u32 attempt,u32 present){
    // Caller holds the existing coupling lock after owner/getter/raw validation.
    if(!LensFovPolicy::angle(sample.nativeDefault)||!LensFovPolicy::angle(sample.nativeTarget)||
       !LensFovPolicy::angle(sample.nativeCurrent)){cameraDiagnostic.valid=cameraDiagnostic.ready=0;return;}
    cameraDiagnostic.valid=0;cameraDiagnostic.ready=1;cameraDiagnostic.attempt=attempt;cameraDiagnostic.present=present;
    cameraDiagnostic.current=raw;cameraDiagnostic.target=bits(sample.nativeTarget);
    cameraDiagnostic.nativeDefault=bits(sample.nativeDefault);cameraDiagnostic.scale=bits(scale);cameraDiagnostic.output=raw;
}
static void commitCameraDiagnostic(u32 attempt,u32 output,u32 expectedReady=1){
    // Existing coupling lock held; publish only the result about to be returned.
    if(cameraDiagnostic.ready==expectedReady&&cameraDiagnostic.attempt==attempt&&attempt==latestActualCameraAttempt&&
       cameraDiagnostic.present==(u32)presentEpoch){cameraDiagnostic.output=output;cameraDiagnostic.valid=1;cameraDiagnostic.ready=0;episode.completed(cameraDiagnostic.nativeDefault,cameraDiagnostic.scale,output,cameraDiagnostic.present,cameraDiagnostic.current,cameraDiagnostic.target,attempt);}
}
// One bounded CPU observation per actual camera, even before a region can arm.
// This never changes consumedGetter, compensation state or invalidAttempt.
static void observeAdmission(void* receiver,u32 vptr,u32 slot,u32 raw,u32 attempt,u32 present,Parameters& configured) {
    const u32 base=state.renderer;float scale;
    if(!receiverScale(receiver,vptr,slot,base,scale))return;
    bf2oe_fov_probe::Sample sample;
    if(!read(sample)||!LensFovProbe::enter())return;
    const u32 getter=LensFovProbe::trace.cameraSerial,player=LensFovProbe::trace.cameraPlayer,
              getterThread=LensFovProbe::trace.cameraThread;
    const float getterRaw=LensFovProbe::trace.current;
    LensFovProbe::leave();
    if(!getter||getter==0xffffffffu||player!=sample.player||getter!=sample.cameraCallSerial||
       bits(sample.nativeCurrent)!=raw||bits(sample.cameraCurrent)!=raw||
       bits(getterRaw)!=raw||getterThread!=thread())return;
    const u32 effects=LensWeaponEffectFlags((void*)sample.weapon);
    if(!(effects&bf2oe_lens_effect::Magnification))return;
    LensWeaponPreparation::observe(sample,scale);
    LensFovEpisode::Identity identity{};
    if(!LensEpisodeIdentity(sample.player,sample.actor,sample.weapon,sample.zoom,identity)||identity.level!=sample.level)return;
    weaponThreshold(configured,effects);
    const LensFovEpisode::Policy policy{bits(configured.ratio),bits(configured.threshold),configured.strength,bits(configured.coefficient),bits(sample.nativeDefault),bits(scale)};
    float factor=0,targetGain=0,currentGain=0;const bool targetOkay=LensFovPolicy::factor(scale,factor)&&
        LensFovPolicy::magnification(sample.nativeDefault,sample.nativeTarget,factor,targetGain)&&
        LensFovPolicy::thresholdQualified(targetGain,configured.threshold)&&LensFovPolicy::supportsCoupling(targetGain,configured.ratio);
    const bool currentOkay=LensFovPolicy::magnification(sample.nativeDefault,sample.nativeCurrent,factor,currentGain);
    bool atStart=currentOkay&&currentGain<=1.0001f;
    // Prefer monotone actual-output continuity over an exact HIP sampling gate.
    // Copy only completed values under the existing lock; no retained game read.
    LensFovEpisode::Completed previous{};
    if(enter()){previous=episode.last;leave();}
    if(currentOkay&&targetOkay&&previous.valid&&LensFovEpisode::sameWeapon(previous.id,identity)&&
       previous.nativeDefault==bits(sample.nativeDefault)&&previous.scale==bits(scale)&&u32(present-previous.present)<=1u){
        const auto candidate=LensFovPolicy::nativeProgress(sample.nativeDefault,sample.nativeCurrent,sample.nativeTarget,scale,
            configured.ratio,configured.strength,configured.coefficient);
        float candidateOutput,candidateGain,previousGain;
        if(candidate.valid&&LensFovPolicy::map(sample.nativeCurrent,factor,candidate.compensation,candidateOutput)&&
           LensFovPolicy::magnification(sample.nativeDefault,candidateOutput,factor,candidateGain)&&
           LensFovPolicy::magnification(sample.nativeDefault,value(previous.output),factor,previousGain))
            atStart=(previous.coupled&&LensFovEpisode::same(previous.id,identity)&&previous.target==bits(sample.nativeTarget)&&
                LensFovEpisode::samePolicy(previous.policy,policy))||candidateGain+0.0001f>=previousGain;
        else atStart=false;
    }
    const bool waitTarget=configured.coupled&&currentOkay&&targetGain<=1.0001f;
    const bool generic=genericBinding(sample);
    if(!enter())return;
    if(state.renderer==base&&attempt==latestActualCameraAttempt&&present==(u32)presentEpoch) {
        prepareGenericHandover(sample,identity,policy,previous,generic,configured.coupled,attempt,present,configured.key());
        recordCameraDiagnostic(sample,scale,raw,attempt,present);
        episodeCameraAttempt=attempt;episodeCameraAds=sample.ads&&sample.level?1u:0u;
        const bool learned=episode.observe(identity,sample.ads&&sample.level,bits(sample.nativeTarget),policy,
            configured.coupled&&(!(sample.ads&&sample.level)||targetOkay),atStart,waitTarget);
        // Retiring compensation is not a fresh authorization for a lens effect.
        if(genericHandover.active)episode.invalidate();
        if(learned&&!genericHandover.active){
            state.armed=1;state.player=sample.player;state.actor=sample.actor;state.weapon=sample.weapon;state.zoom=sample.zoom;state.level=sample.level;
            state.armAttempt=attempt;state.armedThread=getterThread;
        }
        if(!sample.ads||!sample.level){leave();return;}
        admission.valid=1;admission.renderer=base;admission.getter=getter;
        admission.player=sample.player;admission.actor=sample.actor;admission.weapon=sample.weapon;
        admission.zoom=sample.zoom;admission.level=sample.level;admission.raw=raw;
        admission.thread=getterThread;admission.attempt=attempt;admission.present=present;admission.scale=scale;
    }
    leave();
}
static void observeUncoupled(void* receiver,u32 vptr,u32 slot,u32 raw,u32 attempt,u32 present) {
    // OFF is a causal cancellation even when an observation cannot be made.
    invalid(attempt);if(enter()){clear();leave();}
    const u32 base=state.renderer;float scale;
    if(!receiverScale(receiver,vptr,slot,base,scale))return;
    bf2oe_fov_probe::Sample sample;
    if(!read(sample)||!sample.ads||!sample.level||!LensFovProbe::enter())return;
    const u32 getter=LensFovProbe::trace.cameraSerial,player=LensFovProbe::trace.cameraPlayer,
              getterThread=LensFovProbe::trace.cameraThread;
    const float getterRaw=LensFovProbe::trace.current;
    LensFovProbe::leave();
    if(!getter||getter==0xffffffffu||player!=sample.player||getter!=sample.cameraCallSerial||
       bits(sample.nativeCurrent)!=raw||bits(sample.cameraCurrent)!=raw||
       bits(getterRaw)!=raw||getterThread!=thread())return;
    if(!enter())return;
    if(state.renderer==base&&getter!=state.consumedGetter&&
       attempt==(u32)cameraAttempt&&present==(u32)presentEpoch&&attempt>=(u32)invalidAttempt) {
        clear();state.consumedGetter=getter;
        recordCameraDiagnostic(sample,scale,raw,attempt,present);
        if(cameraDiagnostic.ready)cameraDiagnostic.ready=2; // This uncoupled validation, not prior admission.
        observation.valid=1;observation.renderer=base;observation.getter=getter;
        observation.player=player;observation.actor=sample.actor;observation.weapon=sample.weapon;
        observation.zoom=sample.zoom;observation.level=sample.level;
        observation.raw=raw;observation.thread=getterThread;
        observation.attempt=attempt;observation.present=present;observation.scale=scale;
    }
    leave();
}
}
extern "C" void __cdecl BF2OELensFovRendererAttach(void* renderer,u32 accepted) {
    if(!LensFovCoupling::enter())return;
    // Every ordinary renderer observation retires previous projection tickets,
    // including a module which has been remapped at the same address.
    LensFovCoupling::stopGenericHandover();LensFovCoupling::episode.reset();LensFovCoupling::learningReceipt=0;LensFovCoupling::clear();LensFovCoupling::admission.valid=0;LensFovCoupling::state.consumedGetter=0;
    LensFovCoupling::state.interval=1;
    LensFovCoupling::state.renderer=accepted?(u32)renderer:0;
    LensFovCoupling::leave();
}
#include "../../../lens-mvp/source/motion_schedule_protocol.hpp"
static int MotionScheduleControl(u32 command,u32 address,u32 bytes);
// Packet palette index (0 white hot, 1 black hot, 2 iron bow) selects its own
// modifier-owned tuning triple; any other value stays invalid for encode().
static bf2oe_lens_thermal::Style LensThermalStyle(unsigned palette) {
    if(palette==0u)return {0u,RuntimeConfig.LensThermalWhiteHotContrastPercent,
        RuntimeConfig.LensThermalWhiteHotStrengthPercent,RuntimeConfig.LensThermalWhiteHotDetailPercent};
    if(palette==1u)return {1u,RuntimeConfig.LensThermalBlackHotContrastPercent,
        RuntimeConfig.LensThermalBlackHotStrengthPercent,RuntimeConfig.LensThermalBlackHotDetailPercent};
    return {palette,RuntimeConfig.LensThermalContrastPercent,RuntimeConfig.LensThermalStrengthPercent,
        RuntimeConfig.LensThermalDetailPercent};
}
extern "C" int __cdecl BF2OELensEffectControl(int request,u32 player,u32 actor,u32 weapon) {
    using namespace LensFovCoupling;
    if(request==bf2oe_motion_schedule::Request)return MotionScheduleControl(player,actor,weapon);
    if(request==bf2oe_lens_thermal::Request){
        if(RuntimeConfig.magic!=0x32434642u||RuntimeConfig.version!=RuntimeConfigVersion)return 0;
        unsigned palette=RuntimeConfig.LensThermalPalette;
        // Only a complete, live player/actor/weapon owner can select a per-weapon
        // Lens.ThermalPalette override. Missing owners, missing/conflicting
        // declarations or any owner mismatch keep the modifier default palette.
        if(player&&actor&&weapon){
            void* localPlayer=LocalInfantryAccess::currentLocalPlayer();
            void* local=LensLocalActor();
            void* held=nullptr;void* zoom=nullptr;
            if(localPlayer==(void*)player&&local==(void*)actor&&
               LensSelectedContext(local,localPlayer,held,zoom,false)&&(u32)held==weapon){
                u32 length=0;const char* name=WeaponProfileTemplateName(held,length);
                const unsigned authored=LensProfile::LookupThermalPalette(name,length);
                if(authored>=WeaponProfile::LensThermalPaletteWhiteHot&&
                   authored<=WeaponProfile::LensThermalPaletteIronBow)
                    palette=authored-WeaponProfile::LensThermalPaletteWhiteHot;
            }
        }
        return int(bf2oe_lens_thermal::encode(LensThermalStyle(palette)));
    }
    if(request==bf2oe_lens_effect::ThermalEnemyOnlyRequest){
        if(RuntimeConfig.magic!=0x32434642u||RuntimeConfig.version!=RuntimeConfigVersion)return 0;
        return RuntimeConfig.LensThermalEnemyOnly!=0;
    }
    if(request==bf2oe_lens_effect::EnemyColorRequest){
        if(RuntimeConfig.magic!=0x32434642u||RuntimeConfig.version!=RuntimeConfigVersion)return 0;
        const u32 color=RuntimeConfig.LensEnemyHighlightColor;
        return int(bf2oe_lens_effect::EnemyColorTag|
            (color<=0xffffffu?color:bf2oe_lens_effect::DefaultEnemyColor));
    }
    if(request==bf2oe_lens_effect::EnemyTeamRequest){
        void* localPlayer=LocalInfantryAccess::currentLocalPlayer();
        void* local=LensLocalActor();
        void* held=nullptr;void* zoom=nullptr;
        const bool explicitOwner=player||actor||weapon;
        if(explicitOwner&&((u32)localPlayer!=player||(u32)local!=actor||!weapon))return 0;
        if(!localPlayer||field<void*>(localPlayer,0)!=engine<void*>(0x8ac530)||
           field<void*>(engine<void*>(0x8ac530),0xe4)!=engine<void*>(0x504ac0)||
           !LensSelectedContext(local,localPlayer,held,zoom,true)||(explicitOwner&&(u32)held!=weapon))return 0;
        const u32 team=field<u32>(localPlayer,0xd8);
        return team>=1&&team<=2?int(team):0;
    }
    if(request==bf2oe_lens_effect::AdsHudReferenceRequest||request==bf2oe_lens_effect::AdsReticleSightRequest){
        // Both reads identify the current optical draw. The renderer decides
        // separately whether to crop that HUD draw.
        const bool sightRequest=request==bf2oe_lens_effect::AdsReticleSightRequest;
        if(!BF2OELensComponentFlags())return 0;
        void* localPlayer=LocalInfantryAccess::currentLocalPlayer();void* who=LensLocalActor();
        if(sightRequest&&((u32)localPlayer!=player||(u32)who!=actor||!weapon))return 0;
        void* gun=nullptr;void* zoom=nullptr;
        if(!LensSelectedContext(who,localPlayer,gun,zoom,true)||(sightRequest&&(u32)gun!=weapon))return 0;
        // The generic side view uses a screen reticle. Its fallback GUI may
        // share an index with native ADS while the main lens is still visible.
        if(DefaultSideReticleHud())return 0;
        void* hud=field<void*>(gun,0x5c);
        if(!hud||field<void*>(hud,0)!=engine<void*>(0x90ba20))return 0;
        void* tpl=field<void*>(hud,8);void* vt=tpl?field<void*>(tpl,0):nullptr;
        if(!vt||field<void*>(vt,0x30)!=engine<void*>(0x615960)||
           field<void*>(vt,0x38)!=engine<void*>(0x504ac0))return 0;
        // The verified +30/+38 getters return these two authored indices.
        const unsigned hip=field<u32>(tpl,0xd4);
        u32 active=field<u32>(tpl,0xd8);
        ProfileSideHudIndex(gun,hud,active);
        if(sightRequest)return int(bf2oe_hud_gui::lens_branch(LensHudSight(gun,zoom),hip,active));
        auto* visible=bf2oe_hud_gui::current_slot(reinterpret_cast<u8*>(image_base()));
        const unsigned reference=visible?bf2oe_hud_gui::distinct_ads(*visible,hip,active):0;
        return reference&&!Mk47UsesDirectSideReticle(gun,zoom)?int(reference):0;
    }
    if(request==bf2oe_lens_effect::ScarMainSightRequest)
        return BF2OELensComponentFlags()?int(ScarLensSight(player,actor,weapon)):0;
    if(request==bf2oe_lens_effect::Mk47MainSightRequest)
        return BF2OELensComponentFlags()?int(Mk47LensSight(player,actor,weapon)):0;
    if(request==bf2oe_lens_effect::Xm4SortScopeRequest){
        void* localPlayer=LocalInfantryAccess::currentLocalPlayer();void* localActor=LensLocalActor();
        void* held=nullptr;void* zoom=nullptr;
        if(!player||!actor||!weapon||localPlayer!=(void*)player||localActor!=(void*)actor||
           !LensSelectedContext(localActor,localPlayer,held,zoom,true)||held!=(void*)weapon)return 0;
        u32 length=0;const char* name=WeaponProfileTemplateName(held,length);
        static const char optic[]="bocw_xm4_holoscout_agsup";
        if(!name||(length!=sizeof("bocw_xm4_holoscout")-1&&length!=sizeof(optic)-1))return 0;
        for(u32 i=0;i<length;++i)if(WeaponProfile::Fold(name[i])!=optic[i])return 0;
        return LensReticleSight(held,zoom)==bf2oe_hud_gui::NativeAim&&
            localActor==LensLocalActor()&&localPlayer==LocalInfantryAccess::currentLocalPlayer()&&
            inspect_weapon(localActor)==held&&field<void*>(held,0x18c)==zoom&&field<u32>(zoom,0xc)?1:0;
    }
    if(request==bf2oe_lens_effect::WeaponSettingsRequest)
        return BF2OELensComponentFlags()?int(LensWeaponSettings(player,actor,weapon)):0;
    if(request==bf2oe_lens_effect::FullScreenThermalRequest){
        if(RuntimeConfig.magic!=0x32434642u||RuntimeConfig.version!=RuntimeConfigVersion)return 0;
        // Only a complete, live player/actor/weapon owner can enable the
        // per-weapon full-screen thermal fallback. ADS and Lens.PostProcess
        // admission stay with the component that issues this request; SIDE
        // views suppress the fallback here so the native scene renders.
        if(!player||!actor||!weapon)return 0;
        void* localPlayer=LocalInfantryAccess::currentLocalPlayer();
        void* local=LensLocalActor();
        void* held=nullptr;void* zoom=nullptr;
        if(localPlayer!=(void*)player||local!=(void*)actor||
           !LensSelectedContext(local,localPlayer,held,zoom,false)||(u32)held!=weapon)return 0;
        u32 length=0;const char* name=WeaponProfileTemplateName(held,length);
        if(LensProfile::LookupFullScreenThermal(name,length)==0)return 0;
        // FB-04: a SIDE view is never main ADS. Suppress the fallback so the
        // native scene renders; returning to main ADS resumes the existing T
        // state through the unchanged request 50 / slot-memory path.
        if(LensSideAimActive(local,held,zoom))return 0;
        return 1;
    }
    if(request==bf2oe_lens_effect::AdsTransitionWaitRequest){
        if(RuntimeConfig.magic!=0x32434642u||RuntimeConfig.version!=RuntimeConfigVersion)return 0;
        return AdsTransitionWaitFor(request,player,actor,weapon);
    }
    if(request==bf2oe_mcx_optic::Request){
        if(!BF2OELensComponentFlags())return 0;
        return int(bf2oe_mcx_optic::encode(McxLensOpticSelection(player,actor,weapon)));
    }
    if(request==bf2oe_fov_diagnostic::Request){
        if(!enter())return 0;
        const u32 snapshot=bf2oe_fov_diagnostic::encode(diagnostic);leave();return int(snapshot);
    }
    if(request==28){ // Explicit renderer mode/domain notification, never inferred from native feature enable.
        if(!enter())return 0;
        episode.setMode(BF2OELensMagnificationPrototypeEnabled()&&player<=2u?player:0u);learningReceipt=0;
        if(episode.mode!=1)stopGenericHandover();
        if(episode.mode!=1){clear();admission.valid=0;}
        leave();return 1;
    }
    if(request==31){if(!enter())return 0;const u32 result=episode.status();leave();return int(result);}
    if(request==29||request==30){
        if(!BF2OELensMagnificationPrototypeEnabled())return 0;
        if(request==30){if(!enter())return 0;const bool needed=episode.mode==1&&episode.active&&!episode.released&&!episode.successful;leave();if(!needed)return 0;}
        bf2oe_fov_probe::Sample observed;LensFovEpisode::Identity identity{};
        if(!read(observed)||!observed.ads||!observed.level||!LensEpisodeIdentity(observed.player,observed.actor,observed.weapon,observed.zoom,identity)||identity.level!=observed.level)return 0;
        const u32 effects=LensWeaponEffectFlags((void*)observed.weapon);
        if(!(effects&bf2oe_lens_effect::Magnification))return 0;
        Parameters config;if(!parameters(config))return 0;
        weaponThreshold(config,effects);
        if(!enter())return 0;
        const bool current=episode.mode==1&&episode.active&&!episode.released&&LensFovEpisode::same(episode.id,identity)&&
            cameraDiagnostic.valid&&cameraDiagnostic.attempt==latestActualCameraAttempt&&cameraDiagnostic.attempt==(u32)cameraAttempt&&
            cameraDiagnostic.present==(u32)presentEpoch&&cameraDiagnostic.current==bits(observed.nativeCurrent)&&
            cameraDiagnostic.current==bits(observed.cameraCurrent)&&cameraDiagnostic.target==bits(observed.nativeTarget)&&
            (episode.coupled?state.armedThread:observation.thread)==thread()&&
            observed.cameraCallSerial==(episode.coupled?state.appliedGetter:observation.getter)&&
            (episode.coupled?(state.applied&&state.appliedPresent==(u32)presentEpoch):(observation.valid&&observation.present==(u32)presentEpoch));
        int result=0;
        if(request==30){learningReceipt=current?cameraDiagnostic.attempt:0;result=int(learningReceipt);}
        else if(current&&player&&player==learningReceipt&&player==cameraDiagnostic.attempt){
            const LensFovEpisode::Policy policy{bits(config.ratio),bits(config.threshold),config.strength,bits(config.coefficient),bits(observed.nativeDefault),cameraDiagnostic.scale};
            result=episode.learn(identity,bits(observed.nativeTarget),policy)?1:0;learningReceipt=0;
        }
        leave();return result;
    }
    if(request>=22&&request<=27){
        if(!enter())return 0;
        u32 result=0;
        if(BF2OELensMagnificationPrototypeEnabled()&&cameraDiagnostic.valid&&cameraDiagnostic.attempt==latestActualCameraAttempt&&
           cameraDiagnostic.attempt==(u32)cameraAttempt&&cameraDiagnostic.present==(u32)presentEpoch){
            switch(request){case 22:result=cameraDiagnostic.current;break;case 23:result=cameraDiagnostic.target;break;
            case 24:result=cameraDiagnostic.nativeDefault;break;case 25:result=cameraDiagnostic.scale;break;
            case 26:result=cameraDiagnostic.output;break;case 27:result=cameraDiagnostic.attempt;break;}
        }
        leave();return int(result);
    }
    if((request>=11&&request<=13)||request==20)return LensWeaponPreparation::query(request,player);
    if((request>=14&&request<=19)||request==21)return LensReferenceQuery(request);
    if(request==0||request==3) {
        // Force-only F8 clears causally even if another control call owns the
        // lock. The old arm cannot resume FOV mapping until a fresh request1.
        if(request==0)invalid(nextAttempt());else retirePresent();
        if(!enter())return 0;
        admission.valid=0;
        if(request==0){stopGenericHandover();clear();}else {
            state.applied=0;
            observation.valid=0;
            if(state.interval==0xffffffffu){clear();state.interval=1;}else ++state.interval;
        }
        leave();return 0;
    }
    // Both effects share geometry, mask refresh and inward edge presentation.
    if(request==7||request==8||request==32) {
        if(!BF2OELensComponentFlags())return 0;
        if(request==32)return int(BF2OELensMaximumComponentExtentPercent());
        if(request==8)return int(bf2oe_lens_display::encode(BF2OELensMaskResolutionMode(),BF2OELensSpatialEdgeTransitionPercent()));
        const u32 interval=BF2OELensMaskRefreshFrames();
        return interval>=1u&&interval<=30u?int(interval):0;
    }
    const bool firstGlass=request==bf2oe_lens_effect::FirstGlassRequest;
    const bool waitingGlass=firstGlass||request==bf2oe_lens_effect::WaitingGlassRequest;
    if((request!=1&&request!=2&&request!=4&&request!=5&&request!=6&&request!=9&&request!=33&&request!=34&&!waitingGlass)||
       !BF2OELensMagnificationPrototypeEnabled())return 0;
    const bool recognition=waitingGlass||request==9||request==33||request==34; // 33 is read-only current movement qualification.
    Parameters p;if(!parameters(p)){if(!recognition)rejectContext(nextAttempt());return 0;}
    // request5 is capability/mode, not ADS admission: 1=paired compensation,
    // 2=original FOV with fixed configured lens ratio. Unsupported/invalid=0.
    if(request==5) {
        // This query has no weapon arguments. Use the mode already latched by
        // the camera. Draw requests below still check the live weapon policy.
        if(episode.policy.threshold==bits(0.0f))p.threshold=0.0f;
        const bool coupled=sessionCoupled(p);
        if(!coupled&&state.armed)rejectContext(nextAttempt());
        return coupled?1:2;
    }
    bf2oe_fov_probe::Sample sample;
    if(!read(sample)||!sample.player||!sample.actor||!sample.weapon||!sample.zoom||
       sample.player!=player||sample.actor!=actor||sample.weapon!=weapon)return 0;
    const u32 effects=LensWeaponEffectFlags((void*)sample.weapon);
    if(!(effects&bf2oe_lens_effect::Magnification))return 0;
    weaponThreshold(p,effects);
    const bool coupled=sessionCoupled(p);
    if(!recognition&&!coupled&&state.armed)rejectContext(nextAttempt());
    if(!recognition&&(request==6?coupled:!coupled))return 0;
    // Reuse the existing fresh selection/serial bridge outside the coupling
    // lock, exactly as learning does. Failed qualification leaves the old path.
    LensFovEpisode::Identity confirmedIdentity{};
    const auto identityOverlay=(request==9||request==33||request==6)?movementOverlay():LensMovementQualification::Snapshot{};
    const bool identityValid=(recognition||request==6)&&(waitingGlass||request==34||(identityOverlay.active&&identityOverlay.engaged))&&
        LensEpisodeIdentity(sample.player,sample.actor,sample.weapon,sample.zoom,confirmedIdentity);
    if(waitingGlass&&(!identityValid||confirmedIdentity.level!=sample.level||!p.coupled||
       LensReticleSight((void*)sample.weapon,(void*)sample.zoom)!=bf2oe_hud_gui::NativeAim))return 0;
    u32 authoredGlass=0;
    if(firstGlass){
        // Read the selected zoom template outside the camera lock. The
        // caller asks again after visibility testing, before submitting.
        void* zoom=(void*)sample.zoom;
        const u32 count=zoom_level_count(zoom);
        if(!sample.level||sample.level>=count||field<u32>(zoom,0x20)!=confirmedIdentity.templ||
           movementOverlay().active)return 0;
        const u32 entries=field<u32>((void*)confirmedIdentity.templ,0x18);
        if(!entries)return 0;
        authoredGlass=field<u32>((void*)entries,sample.level*sizeof(float));
        if(!LensFovPolicy::angle(value(authoredGlass))||field<u32>(zoom,0xc)!=sample.level||
           field<u32>(zoom,0x20)!=confirmedIdentity.templ||zoom_level_count(zoom)!=count||
           field<u32>((void*)confirmedIdentity.templ,0x18)!=entries)return 0;
    }
    if(recognition||request==6){
        const auto& ticket=(request==6||waitingGlass)?observation:admission;
        auto currentTicket=[&](){
            return state.renderer&&sample.ads&&sample.level&&ticket.valid&&
                ticket.renderer==state.renderer&&ticket.player==sample.player&&ticket.actor==sample.actor&&
                ticket.weapon==sample.weapon&&ticket.zoom==sample.zoom&&ticket.level==sample.level&&
                ticket.getter==sample.cameraCallSerial&&ticket.raw==bits(sample.nativeCurrent)&&
                ticket.raw==bits(sample.cameraCurrent)&&ticket.present==(u32)presentEpoch&&
                (u32)presentEpoch!=0xffffffffu&&ticket.thread==thread()&&
                (recognition&&!waitingGlass?ticket.attempt==latestActualCameraAttempt:
                    ticket.getter==state.consumedGetter&&ticket.attempt==(u32)cameraAttempt&&
                    (u32)cameraAttempt!=0xffffffffu&&ticket.attempt>=(u32)invalidAttempt);
        };
        if(!enter())return 0;
        float a,gain;
        if(!currentTicket()||!LensFovPolicy::factor(ticket.scale,a)||
           !LensFovPolicy::magnification(sample.nativeDefault,sample.nativeTarget,a,gain)){leave();return 0;}
        if(waitingGlass){
            const LensFovEpisode::Policy policy{bits(p.ratio),bits(p.threshold),p.strength,bits(p.coefficient),
                bits(sample.nativeDefault),bits(ticket.scale)};
            const u32 glassTarget=episode.waitingGlassTarget(confirmedIdentity,policy,authoredGlass);
            float expected=0;
            const bool okay=glassTarget&&ticket.raw==policy.nativeDefault&&bits(sample.nativeTarget)==ticket.raw&&
                episodeCameraAttempt==ticket.attempt&&cameraDiagnostic.valid&&cameraDiagnostic.attempt==ticket.attempt&&
                cameraDiagnostic.output==ticket.raw&&!genericHandover.active&&
                LensFovPolicy::magnification(sample.nativeDefault,value(glassTarget),a,expected)&&
                LensFovPolicy::thresholdQualified(expected,p.threshold);
            leave();return okay;
        }
        const bool effectiveRequest=request==6||request==9;
        const bool okay=(effectiveRequest&&LensFovPolicy::thresholdQualified(gain,p.threshold))||
            confirmedQualification(sample,p,ticket.scale,identityValid,confirmedIdentity,request==34);
        const bool tryAuthored=!okay&&effectiveRequest&&identityValid&&episode.mode==1;
        const u32 attempt=ticket.attempt;
        leave();
        if(!tryAuthored)return okay;
        const u32 authored=currentMk47AuthoredTarget(sample,confirmedIdentity,identityOverlay);
        if(!authored||!enter())return 0;
        const auto overlay=movementOverlay();
        const LensFovEpisode::Policy policy{bits(p.ratio),bits(p.threshold),p.strength,bits(p.coefficient),bits(sample.nativeDefault),bits(ticket.scale)};
        const bool admitted=episode.mode==1&&ticket.attempt==attempt&&currentTicket()&&
            LensMovementQualification::permitsAuthored(confirmedIdentity,policy,overlay,sample.nativeTarget,authored)&&
            LensMovementQualification::same(overlay,movementOverlay());
        leave();return admitted;
    }
    if(!enter())return 0;
    if(!state.renderer){leave();return 0;}
    int okay=0;
    if(request==1) {
        if(!sample.ads||!sample.level){leave();return 0;}
        if(!sameOwner(sample)||!state.armed||state.armAttempt<(u32)invalidAttempt) {
            const unsigned previousReason=diagnostic.reason;const bool previousArm=state.armed!=0;clear();
            diagnostic.reason=previousReason==bf2oe_fov_diagnostic::CameraFallback?previousReason:
                unsigned(previousArm?bf2oe_fov_diagnostic::OwnerOrRearm:bf2oe_fov_diagnostic::NewAuthorizedBlend);
            state.applied=0;state.player=sample.player;state.actor=sample.actor;
            state.weapon=sample.weapon;state.zoom=sample.zoom;state.level=sample.level;
        }
        state.armed=1;state.armAttempt=(u32)cameraAttempt;state.armedThread=thread();okay=1;
    } else if(state.armed&&state.applied&&state.appliedInterval==state.interval&&sameTicket(sample)&&
              state.appliedGetter==sample.cameraCallSerial&&bits(sample.nativeCurrent)==bits(state.nativeRaw)&&
              state.appliedAttempt==(u32)cameraAttempt&&(u32)cameraAttempt!=0xffffffffu&&
              state.appliedPresent==(u32)presentEpoch&&(u32)presentEpoch!=0xffffffffu&&
              state.armAttempt>=(u32)invalidAttempt&&
              state.armedThread==thread()) {
        const bool valid=state.appliedPolicy==p.key()&&state.appliedRatio==bits(p.ratio)&&
                         state.appliedThreshold==bits(p.threshold)&&state.appliedCoefficient==bits(p.coefficient)&&LensFovPolicy::finite(state.effectiveRatio)&&
                         state.effectiveRatio>=1.0f&&state.effectiveRatio<=p.ratio;
        // request4 is the same causal camera ticket as request2, encoded as
        // positive float bits. Unsupported/retired tickets return zero.
        if(valid)okay=request==4?int(bits(state.effectiveRatio)):1;
        else state.applied=0; // A changed setting cannot resurrect this camera ticket.
    }
    leave();return okay;
}
extern "C" u32 __cdecl BF2OELensCameraMap(void* receiver,u32 vptr,u32 slot,u32 rawBits) {
    using namespace LensFovCoupling;
    if(!BF2OELensMagnificationPrototypeEnabled()){if(enter()){stopGenericHandover();episode.reset();learningReceipt=episodeCameraAttempt=0;admission.valid=0;clear();leave();}return rawBits;}
    // A lock-free causal token invalidates old tickets even when a simultaneous
    // control call briefly owns the state lock. Saturation cannot reuse a token.
    const u32 attempt=nextAttempt();if(!attempt||attempt==0xffffffffu)return rawBits;
    const u32 present=(u32)presentEpoch;if(present==0xffffffffu)return rawBits;
    latestActualCameraAttempt=attempt;
    if(enter()){admission.valid=0;episodeCameraAttempt=0;cameraDiagnostic.valid=cameraDiagnostic.ready=0;leave();}else return rawBits;
    Parameters p;if(!parameters(p)){rejectContext(attempt);return rawBits;}
    observeAdmission(receiver,vptr,slot,rawBits,attempt,present,p);
    if(episodeCameraAttempt!=attempt){rejectContext(attempt);return rawBits;}
    const bool coupled=sessionCoupled(p);
    if(!coupled&&!episodeCameraAds){
        // Admission has already verified this HIP camera. Publish its raw
        // output history without inventing an ADS observation/ticket.
        u32 output=rawBits;
        invalid(attempt);if(enter()){state.armed=state.applied=0;observation.valid=0;diagnostic.phase=bf2oe_fov_diagnostic::Idle;
            output=genericHandoverOutput(rawBits,attempt);diagnostic.mappedPermille=1000;commitCameraDiagnostic(attempt,output);leave();}return output;
    }
    if(!coupled){observeUncoupled(receiver,vptr,slot,rawBits,attempt,present);u32 output=rawBits;
        if(enter()){output=genericHandoverOutput(rawBits,attempt);commitCameraDiagnostic(attempt,output,2);leave();}return output;}
    if(!state.armed){if(enter()){commitCameraDiagnostic(attempt,rawBits);leave();}return rawBits;} // No additional engine query.
    const u32 base=state.renderer;
    float scale,a;
    if(!receiverScale(receiver,vptr,slot,base,scale)||!LensFovPolicy::factor(scale,a))return fallback(rawBits);
    bf2oe_fov_probe::Sample sample;
    if(!read(sample)){rejectContext(attempt);return rawBits;}
    if(bits(sample.nativeCurrent)!=rawBits)return fallback(rawBits);
    if(!LensFovProbe::enter())return fallback(rawBits);
    const u32 getter=LensFovProbe::trace.cameraSerial,owner=LensFovProbe::trace.cameraPlayer,
              getterThread=LensFovProbe::trace.cameraThread;
    const float getterRaw=LensFovProbe::trace.current;
    LensFovProbe::leave();
    if(!getter||getter==0xffffffffu||getter!=sample.cameraCallSerial||owner!=sample.player||bits(getterRaw)!=rawBits||
       getterThread!=thread())return fallback(rawBits);
    if(!enter())return fallback(rawBits);
    state.scale=scale;
    if(getter==state.consumedGetter){leave();return fallback(rawBits);}
    state.consumedGetter=getter;
    if(!state.armed||!sameOwner(sample)||state.renderer!=base) {clear();diagnostic.reason=bf2oe_fov_diagnostic::OwnerOrRearm;leave();invalid(attempt);return rawBits;}
    if(state.armAttempt<(u32)invalidAttempt||state.armedThread!=getterThread) {state.applied=0;leave();return fallback(rawBits);}
    float m,output;
    const float raw=value(rawBits);
    const auto progress=LensFovPolicy::nativeProgress(sample.nativeDefault,raw,value(episode.target),scale,p.ratio,p.strength,p.coefficient);
    const float effectiveRatio=progress.inner,mappedCompensation=progress.compensation;
    const bool okay=progress.valid&&LensFovPolicy::magnification(sample.nativeDefault,raw,a,m)&&
                    LensFovPolicy::map(raw,a,mappedCompensation,output);
    if(!okay){state.applied=0;leave();return fallback(rawBits);}
    // A released ADS session may finish its existing compensation at level0,
    // but identity has no tail to reuse. No new ADS-false session can arm.
    if(!sample.ads&&effectiveRatio==1.0f){clear();diagnostic.reason=bf2oe_fov_diagnostic::AdsRelease;diagnostic.mappedPermille=1000;recordCameraDiagnostic(sample,scale,rawBits,attempt,present);commitCameraDiagnostic(attempt,rawBits);leave();return rawBits;}
    diagnostic.transitionMs=0;diagnostic.mappedPermille=bf2oe_fov_diagnostic::mapped_permille(mappedCompensation);
    diagnostic.phase=episode.released?bf2oe_fov_diagnostic::Release:
        effectiveRatio>=p.ratio?bf2oe_fov_diagnostic::Settled:bf2oe_fov_diagnostic::Ramp;
    diagnostic.reason=episode.released?bf2oe_fov_diagnostic::AdsRelease:bf2oe_fov_diagnostic::NewAuthorizedBlend;
    episode.submitted(progress.progress);
    commitCameraDiagnostic(attempt,bits(output));
    state.nativeRaw=raw;state.outputRaw=output;state.magnification=m;
    state.effectiveRatio=effectiveRatio;state.level=sample.level;
    state.appliedPolicy=p.key();state.appliedRatio=bits(p.ratio);state.appliedThreshold=bits(p.threshold);state.appliedCoefficient=bits(p.coefficient);
    state.appliedGetter=getter;state.appliedInterval=state.interval;state.applied=1;
    state.appliedAttempt=attempt;
    state.appliedPresent=present;
    leave();return bits(output);
}
