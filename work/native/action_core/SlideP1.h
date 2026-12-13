#pragma once
// Local-player slide runtime. Duration, speed, FOV and camera height use
// RuntimeConfig. FOV uses BF2 Player::setFov and retains the
// 1.50 rad absolute safety cap; no persistent SoldierCamera resource is edited.

extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)

namespace DiveP0 { static bool ownsMovement(void* actor); }

namespace SlideP1 {
enum Mode { Idle=0, Requested=1, Active=2 };
enum ExitReason {
    ExitNone=0, ExitDisabled=1, ExitIdentity=2, ExitDead=3, ExitStance=4,
    ExitAirborne=5, ExitSwim=6, ExitInput=7, ExitWeapon=8, ExitTimeout=9,
    ExitSpeedCollapse=10, ExitRequestTimeout=11, ExitRequestRejected=12,
    ExitSteepSlope=13
};
struct Config {
    float wallExitSpeed;
    u32 requestTimeoutMs;
    float slopeStartGrade,slopeFullGrade,slopeExitGrade,slopeMinFactor;
};
struct Debug {
    u32 abi,size;volatile u32 revision;u32 mode;
    u32 requests,activations,overrides,exits,lastExitReason;
    u32 actor,physics,response,weapon,actorEpoch;
    u32 requestAt,activeAt,lastElapsed,lastCapture,lastInputSerial;
    u32 entryX,entryZ,entrySpeed,nativeSpeed,appliedSpeed,actualSpeed;
    u32 currentStance,requestedStance,fa,f9,fb,lowSpeedCount,forwardSpeed;
};
typedef char DebugMustBe128Bytes[sizeof(Debug)==128?1:-1];
struct State {
    u32 mode,lastCapture,lastRawCrouch,requestAt,activeAt,actorEpoch,lowSpeedCount,steepCount,lastGroundAt;
    void *actor,*physics,*response,*weapon,*weaponContext,*equipmentContext,*bodyContext;
    float entryX,entryZ,dirX,dirZ,entrySpeed,lastNative,lastApplied,lastActual,lastForward,lastSlopeGrade;
};
static State state={};
typedef GroundActionFov::State FovState;
static FovState fov={};
}

static const SlideP1::Config SlideP1Defaults={2.5f,250,0.20f,0.55f,0.80f,0.20f};
static const u32 SlideP1GroundGraceMs=120;
extern "C" volatile SlideP1::Debug SlideP1Debug={1,sizeof(SlideP1::Debug),0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};

namespace SlideP1 {





static bool enabled(){return RuntimeConfig.slideEnabled!=0;}

static u32 durationMs(){u32 v=RuntimeConfig.slideDurationMs;return (v>=1000&&v<=60000)?v:1200u;}
static float speedMultiplier(){u32 v=RuntimeConfig.slideSpeedPercent;return (float)((v>=100&&v<=600)?v:220u)/100.0f;}
static float fovMultiplier(){u32 v=RuntimeConfig.slideFovPercent;if(v>50)v=30;return 1.0f+(float)v/100.0f;}
static float cameraHeight(){u32 v=RuntimeConfig.slideCameraHeightPercent;if(v>100)v=30;return (float)v/100.0f;}

static void publish(u32 reason=ExitNone){
    volatile Debug& d=::SlideP1Debug;
    ++d.revision;_ReadWriteBarrier();
    d.mode=state.mode;if(reason)d.lastExitReason=reason;
    d.actor=(u32)state.actor;d.physics=(u32)state.physics;d.response=(u32)state.response;d.weapon=(u32)state.weapon;
    d.actorEpoch=state.actorEpoch;d.requestAt=state.requestAt;d.activeAt=state.activeAt;d.lastElapsed=state.mode==Active?clock_ms()-state.activeAt:0;
    d.lastCapture=state.lastCapture;d.lastInputSerial=ActionCoreFrame.input.serial;
    d.entryX=MovementMath::fbits(state.entryX);d.entryZ=MovementMath::fbits(state.entryZ);d.entrySpeed=MovementMath::fbits(state.entrySpeed);
    d.nativeSpeed=MovementMath::fbits(state.lastNative);d.appliedSpeed=MovementMath::fbits(state.lastApplied);d.actualSpeed=MovementMath::fbits(state.lastActual);
    if(state.actor){d.currentStance=field<u32>(state.actor,0x230);d.requestedStance=field<u32>(state.actor,0x234);}else d.currentStance=d.requestedStance=0xffffffffu;
    if(state.response){d.fa=field<u8>(state.response,0xfa);d.f9=field<u8>(state.response,0xf9);d.fb=field<u8>(state.response,0xfb);}else d.fa=d.f9=d.fb=0;
    float qgrade=state.lastSlopeGrade;if(!(qgrade==qgrade)||qgrade<0.0f)qgrade=0.0f;if(qgrade>4.095f)qgrade=4.095f;
    // Telemetry only: keep a coarse IEEE-754 prefix instead of converting float
    // to integer. The x86 /Zl payload intentionally links with /NODEFAULTLIB; an
    // ordinary float->u32 cast makes MSVC emit __ftol3 and breaks the native link.
    // Top 12 float bits are sufficient to diagnose slope classes and require no CRT.
    u32 gradeBits=(MovementMath::fbits(qgrade)>>20)&0xfffu;
    d.lowSpeedCount=(state.lowSpeedCount&0xffu)|((state.steepCount&0xffu)<<8)|
        (state.weaponContext?0x10000u:0u)|(state.bodyContext?0x20000u:0u)|(state.equipmentContext?0x40000u:0u)|
        ((gradeBits&0xfffu)<<20);
    d.forwardSpeed=MovementMath::fbits(state.lastForward);_ReadWriteBarrier();++d.revision;
}
static void restoreFov();
static void capturePresentationContexts();
static void clearState(){
    SlideSideRelease();
    state.mode=Idle;state.requestAt=state.activeAt=state.actorEpoch=state.lowSpeedCount=state.steepCount=state.lastGroundAt=0;
    state.actor=state.physics=state.response=state.weapon=state.weaponContext=state.equipmentContext=state.bodyContext=0;
    state.entryX=state.entryZ=state.dirX=state.dirZ=state.entrySpeed=state.lastNative=state.lastApplied=state.lastActual=state.lastForward=state.lastSlopeGrade=0.0f;
}
static void exit(u32 reason){if(state.mode!=Idle){if(state.mode==Active)restoreFov();++::SlideP1Debug.exits;clearState();publish(reason);}}





static bool contactContinuityAt(u32 lastGround,u32 now,bool grounded){return grounded || now-lastGround<SlideP1GroundGraceMs;}
static bool contactContinuity(void* response,u32 now,bool& grounded){
    grounded=response&&field<u8>(response,0xfa)!=0;
    if(grounded)state.lastGroundAt=now;
    return contactContinuityAt(state.lastGroundAt,now,grounded);
}
static bool wallSampleEligible(bool grounded,float grade,float ay){
    if(!grounded)return false;
    // A measurable uphill/step transition is terrain, not a wall-speed sample.
    // True walls remain covered by steep-grade exit or the ordinary flat-contact collapse test.
    if(grade>0.05f)return false;
    if(ay>0.05f||ay< -0.05f)return false;
    return true;
}
static bool startConflict(){
    using namespace ActionCore;Frame& f=ActionCoreFrame;const InputSnapshot& s=f.input;
    if(f.facts.inputBlocked)return true;
    if(down(s,8)||down(s,9)||down(s,31)||down(s,32)||down(s,37)||selecting(s)||s.reloadHeld)return true;
    if(f.facts.quickMask||f.facts.inspectTracked||f.facts.reloadPlaying||f.facts.zoomed||f.facts.deploying||f.facts.weaponBusy)return true;
    return false;
}
static u32 fastInvalidReason(){
    using namespace ActionCore;Frame& f=ActionCoreFrame;
    if(!enabled())return ExitDisabled;
    if(!state.actor||!state.physics||!state.response)return ExitIdentity;
    if(f.facts.actor!=(u32)state.actor||f.facts.actorEpoch!=state.actorEpoch)return ExitIdentity;
    if(field<void*>(state.actor,0x44)!=state.physics||field<void*>(state.actor,0x48)!=state.response)return ExitIdentity;
    // Equipment switching is presentation-only for Slide. BF2 may briefly expose
    // no active item while switching, so keep the previous contexts until the new
    // equipment object becomes available; then recapture its 1P animation context.
    if(f.facts.weapon&&f.facts.weapon!=(u32)state.weapon){
        state.weapon=(void*)f.facts.weapon;
        if(state.mode==Active)capturePresentationContexts();
    }
    if(PhysicsAccess::swim(state.actor,state.response))return ExitSwim;
    return ExitNone;
}
static bool requestEligible(){
    using namespace ActionCore;Frame& f=ActionCoreFrame;const InputSnapshot& s=f.input;
    if(!enabled()||f.facts.inputBlocked||!f.facts.actor||!f.facts.localInfantry)return false;
    void* actor=(void*)f.facts.actor;if(local_actor()!=actor||!LocalInfantryAccess::aliveAndControlled(actor))return false;
    if(DiveP0::ownsMovement(actor))return false;
    if(field<u32>(actor,0x230)!=0||field<u32>(actor,0x234)!=0||!field<u8>(actor,0x34a))return false;
    void* physics=field<void*>(actor,0x44);void* response=field<void*>(actor,0x48);if(!physics||!response)return false;
    if(PhysicsAccess::swim(actor,response)||!PhysicsAccess::stableContact(response)||startConflict())return false;
    if(!(f.facts.known&ActionCore::ActiveKnown)||!f.facts.weaponActive||!f.facts.weapon)return false;
    float x,y,z;if(!PhysicsAccess::readVelocity(physics,x,y,z))return false;float speed=MovementMath::hspeed(x,z);if(speed<MovementParameters::triggerSpeed())return false;
    state.mode=Requested;state.requestAt=s.now;state.activeAt=0;state.actorEpoch=f.facts.actorEpoch;
    state.actor=actor;state.physics=physics;state.response=response;state.weapon=(void*)f.facts.weapon;state.weaponContext=state.equipmentContext=state.bodyContext=0;
    state.entryX=x;state.entryZ=z;state.dirX=x/speed;state.dirZ=z/speed;state.entrySpeed=speed;state.lastNative=0.0f;state.lastApplied=speed;state.lastActual=speed;state.lastForward=speed;state.lastSlopeGrade=0.0f;state.lowSpeedCount=state.steepCount=0;state.lastGroundAt=s.now;
    ++::SlideP1Debug.requests;publish();return true;
}
static void input(){
    using namespace ActionCore;Frame& f=ActionCoreFrame;if(!f.captures||f.captures==state.lastCapture)return;
    state.lastCapture=f.captures;bool crouch=down(f.input,38);bool edge=crouch&&!state.lastRawCrouch;state.lastRawCrouch=crouch;
    if(state.mode!=Idle){
        u32 reason=fastInvalidReason();if(reason){exit(reason);return;}
        if(state.mode==Active&&down(f.input,9)){exit(ExitAirborne);return;}
        if(!LocalInfantryAccess::aliveAndControlled(state.actor)){exit(ExitDead);return;}
        if(state.mode==Requested&&f.input.now-state.requestAt>=SlideP1Defaults.requestTimeoutMs){exit(ExitRequestTimeout);return;}
    }
    if(state.mode==Idle&&edge)requestEligible();
}
// HoldInput calls SlideP1Input before Hybrid Crouch rewriting. When the raw crouch
// edge has already created a Slide transaction, Hybrid Sprint's still-held raw run
// action must not immediately clear that same short crouch gesture.
static bool ownsCrouchGesture(){return state.mode==Requested||state.mode==Active;}






static float boostedFov(float base){
    if(!(base==base)||base<=0.0f)return base;
    if(base>=1.50f)return base;
    float value=base*fovMultiplier();if(value>1.50f)value=1.50f;if(value<base)value=base;return value;
}

static void beginFov(){GroundActionFov::begin(fov,state.actor,boostedFov);}
static void restoreFov(){GroundActionFov::restore(fov);}
static void playerSetFov(void* player,float target,float duration){GroundActionFov::output(fov,state.mode==Active&&enabled(),player,target,duration,boostedFov);}

static void* animationContextFromComponent(void* comp){
    if(!comp)return 0;void* vt=field<void*>(comp,0);
    // BF2 1.50 has two native hand-equipment AnimationComp interfaces. Guns and
    // many tools use DefaultAnimationComp (0x8F6CA0); thrown/utility equipment
    // uses ThrownAnimationComp (0x8F6EF8). Both expose the same context pointer
    // at interface+4 for the common movement-presentation path.
    if(vt!=engine<void*>(0x8f6ca0)&&vt!=engine<void*>(0x8f6ef8))return 0;
    return field<void*>(comp,4);
}
static void addItemContext(void* ctx){
    if(!ctx)return;if(!state.weaponContext){state.weaponContext=ctx;return;}
    if(ctx!=state.weaponContext&&!state.equipmentContext)state.equipmentContext=ctx;
}
static void* queryAnimationContext(void* owner,u32 typeGlobalVA){
    if(!owner)return 0;void* vt=field<void*>(owner,0);if(!vt||!field<void*>(vt,0xc))return 0;
    typedef void* (__thiscall* Query)(void*,u32);
    void* comp=method<Query>(owner,0xc)(owner,*engine<u32*>(typeGlobalVA));
    return animationContextFromComponent(comp);
}
static void capturePresentationContexts(){
    state.weaponContext=state.equipmentContext=0;
    if(state.weapon){
        // Preserve the historically proven fast path, then query both native
        // animation-component types so medkits/grenades/etc. are not excluded
        // merely because they do not use DefaultAnimationComp at +0x1A4.
        addItemContext(animationContextFromComponent(field<void*>(state.weapon,0x1a4)));
        addItemContext(queryAnimationContext(state.weapon,0x91c2a4));
        addItemContext(queryAnimationContext(state.weapon,0x91c2a8));
    }
    state.bodyContext=0;
    // Soldier body suppression remains fail-closed and DefaultAnimationComp-only.
    if(state.actor){
        void* vt=field<void*>(state.actor,0);
        if(vt&&field<void*>(vt,0xc)){
            typedef void* (__thiscall* Query)(void*,u32);
            void* comp=method<Query>(state.actor,0xc)(state.actor,*engine<u32*>(0x91c2a4));
            state.bodyContext=animationContextFromComponent(comp);
        }
    }
}
static void stancePost(void* actor){
    if(actor!=state.actor||state.mode==Idle)return;u32 current=field<u32>(actor,0x230),requested=field<u32>(actor,0x234);
    if(state.mode==Requested){
        u32 reason=fastInvalidReason();if(reason){exit(reason);return;}
        if(current==1){state.mode=Active;state.activeAt=clock_ms();state.lastGroundAt=state.activeAt;state.lowSpeedCount=state.steepCount=0;state.lastSlopeGrade=0.0f;capturePresentationContexts();beginFov();++::SlideP1Debug.activations;publish();return;}
        if(current!=0&&current!=1){exit(ExitRequestRejected);return;}
        if(requested!=0&&requested!=1){exit(ExitRequestRejected);return;}
    } else if(state.mode==Active&&current!=1)exit(ExitStance);
}
static void contact(void* response){
    if(state.mode!=Active||response!=state.response)return;
    if(field<u8>(response,0xfb)){exit(ExitSwim);return;}
    // FA at CONSUME_PRE is the solved contact result, but a tiny terrain seam can
    // legitimately clear it for one or a few frames. Preserve a short coyote-style
    // ground window; Jump itself is cancelled synchronously from input().
    bool grounded=false;if(!contactContinuity(response,clock_ms(),grounded))exit(ExitAirborne);
}
static bool visualIdleForContext(void* context){
    if(state.mode!=Active||!enabled()||!context||!state.actor||!state.weapon)return false;
    if(local_actor()!=state.actor||field<u32>(state.actor,0x230)!=1)return false;
    return context==state.weaponContext||context==state.equipmentContext||context==state.bodyContext;
}

static bool slideCameraTarget(void* target,float adjusted[3]){
    if(state.mode!=Active||!enabled()||!state.actor||local_actor()!=state.actor)return false;
    if(field<u32>(state.actor,0x230)!=1)return false;
    float* table=field<float*>(state.actor,0x164);if(!table)return false;
    float* crouch=table+(0x96+3*1);float* prone=table+(0x96+3*2);
    // Target identity makes this camera-only and local: the native camera updater
    // selected this exact crouch pose entry before calling its vec3 interpolator.
    if(target!=(void*)crouch)return false;
    float cy=crouch[1],py=prone[1];if(!(cy==cy&&py==py)||cy>1000.0f||cy<-1000.0f||py>1000.0f||py<-1000.0f)return false;
    adjusted[0]=crouch[0];adjusted[1]=py+(cy-py)*cameraHeight();adjusted[2]=crouch[2];return true;
}

static float uphillGrade(float ax,float ay,float az,float dx,float dz){
    if(!state.response||state.entrySpeed<=0.0001f)return 0.0f;
    float nx=field<float>(state.response,0xc4),ny=field<float>(state.response,0xc8),nz=field<float>(state.response,0xcc);
    float grade=0.0f,n2=nx*nx+ny*ny+nz*nz;
    if(n2>0.000001f&&n2<16.0f&&nx==nx&&ny==ny&&nz==nz){
        float inv=1.0f/MovementMath::hsqrt(n2);nx*=inv;ny*=inv;nz*=inv;
        if(ny>0.05f){float oppose=-(nx*dx+nz*dz);if(oppose>0.0f)grade=oppose/ny;}
    }
    float forward=ax*dx+az*dz;
    if(ay>0.0f&&forward>0.5f){
        float rise=ay/forward;if(rise>grade)grade=rise;
        // BF2 can auto-step a stair while the current tread normal remains nearly
        // vertical-up. Treat measurable upward motion on such a flat contact as a
        // steep step for Slide only, without changing normal walking slope rules.
        if(ny>0.95f&&rise>0.18f&&grade<0.60f)grade=0.60f;
    }
    if(!(grade==grade)||grade<0.0f)return 0.0f;if(grade>4.0f)grade=4.0f;return grade;
}

static void parallelControl(float vx,float vz,float& dx,float& dz){
    // BF2 has already converted camera-relative WASD into this native world-space
    // horizontal vector. Do not rotate a stored heading and do not use an angular
    // turn-rate. Each submit simply superposes an instantaneous camera-relative
    // movement contribution onto the fixed entry momentum, then renormalizes the
    // resultant vector. Thus A/D (and view-relative W/A/S/D combinations) create
    // strafe/parallel displacement without changing the Slide scalar speed. No
    // steering state is retained: release the keys and the trajectory returns to
    // the original entry line on the next submit.
    dx=state.dirX;dz=state.dirZ;float m=MovementMath::hspeed(vx,vz);if(m<0.25f||!(m==m))return;
    float tx=vx/m,tz=vz/m;
    const float controlGain=0.55f;
    float nx=state.dirX+tx*controlGain,nz=state.dirZ+tz*controlGain;
    float n=MovementMath::hspeed(nx,nz);if(n>0.0001f){dx=nx/n;dz=nz/n;}
}

static void submit(void* response,float* v){
    if(state.mode!=Active||response!=state.response||!v)return;
    u32 reason=fastInvalidReason();if(reason){exit(reason);return;}
    if(field<u32>(state.actor,0x230)!=1){exit(ExitStance);return;}
    u32 now=clock_ms();bool grounded=false;if(!contactContinuity(response,now,grounded)){exit(ExitAirborne);return;}
    u32 elapsed=now-state.activeAt;if(elapsed>=durationMs()){exit(ExitTimeout);return;}
    float ax,ay,az;if(!PhysicsAccess::readVelocity(state.physics,ax,ay,az)){exit(ExitIdentity);return;}float actual=MovementMath::hspeed(ax,az);state.lastActual=actual;
    float nativeSpeed=MovementMath::hspeed(v[0],v[2]);
    float moveX=state.dirX,moveZ=state.dirZ;parallelControl(v[0],v[2],moveX,moveZ);
    // User-requested 2x tuning: launch at 2x captured pre-crouch actual speed,
    // then smoothly decay toward BF2's native crouch movement target.
    float startSpeed=state.entrySpeed*speedMultiplier();
    float endSpeed=nativeSpeed>startSpeed?startSpeed:nativeSpeed;
    float t=(float)elapsed/(float)durationMs();float k=MovementMath::smooth(t);
    float desired=startSpeed+(endSpeed-startSpeed)*k;if(desired>startSpeed)desired=startSpeed;if(desired<0.0f)desired=0.0f;
    // Uphill-only resistance. The solved response normal rejects genuinely steep
    // faces; positive actual Y/forward grade also catches BF2 stair auto-step where
    // the tread normal itself can still look flat. No extra raycasts are introduced.
    float grade=grounded?uphillGrade(ax,ay,az,moveX,moveZ):0.0f;state.lastSlopeGrade=grade;
    if(grade>SlideP1Defaults.slopeStartGrade){
        float span=SlideP1Defaults.slopeFullGrade-SlideP1Defaults.slopeStartGrade;
        float q=span>0.0001f?(grade-SlideP1Defaults.slopeStartGrade)/span:1.0f;
        float resistance=MovementMath::smooth(q);float factor=1.0f-(1.0f-SlideP1Defaults.slopeMinFactor)*resistance;
        if(factor<SlideP1Defaults.slopeMinFactor)factor=SlideP1Defaults.slopeMinFactor;desired*=factor;
    }
    if(grounded&&elapsed>100&&grade>=SlideP1Defaults.slopeExitGrade){
        if(++state.steepCount>=2){exit(ExitSteepSlope);return;}
    }else state.steepCount=0;
    // Forward-projected wall stop stays strict on ordinary flat contact, but a
    // short terrain transition is not allowed to accumulate a false wall hit.
    float forward=ax*moveX+az*moveZ;
    state.lastForward=forward;float blockedBelow=desired*0.40f;
    if(blockedBelow<SlideP1Defaults.wallExitSpeed)blockedBelow=SlideP1Defaults.wallExitSpeed;
    if(wallSampleEligible(grounded,grade,ay)&&elapsed>125&&forward<blockedBelow){if(++state.lowSpeedCount>=2){exit(ExitSpeedCollapse);return;}}else state.lowSpeedCount=0;
    v[0]=moveX*desired;v[2]=moveZ*desired; // immediate parallel control; Y and scalar desired speed untouched.
    state.lastNative=nativeSpeed;state.lastApplied=desired;++::SlideP1Debug.overrides;publish();
}
} // namespace SlideP1

namespace DiveP0 { static void submit(void*, float*); static void submitPost(void*); }

static void SlideP1Input(){SlideP1::input();}

// Vtable wrappers retain the original thiscall ABI using fastcall ECX/EDX.
// Every original BF2 method is invoked exactly once.
extern "C" void __fastcall SlideP1Stance(void* iface,void*){
    engine<VoidMethod>(0x5ac100)(iface);SlideP1::stancePost((u8*)iface-0x15c);
}


extern "C" void* __fastcall SlideP1CameraLerp(void* output,void*,void* current,void* target,float amount){
    float adjusted[3];if(SlideP1::slideCameraTarget(target,adjusted))target=adjusted;
    typedef void* (__thiscall* NativeLerp)(void*,void*,void*,float);
    return engine<NativeLerp>(0x45b0f0)(output,current,target,amount);
}
// BF2 Player::setFov virtual slot +0x88. Call the original body directly so the
// wrapper cannot recurse through its own vtable slot.
namespace DiveP0 { static void playerSetFov(void*,float,float); }

