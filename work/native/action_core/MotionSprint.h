#pragma once
// Inside MotionDiagnostic. One local owner, capture-only copies. Never keep the
// schedule lock across a native call. A new update replaces an unpublished one.
namespace MovementCapture {
using namespace bf2oe_motion_schedule;
struct Identity {
    u32 actor,weapon,context,skeleton,thread;
    constexpr bool matches(const Identity& in) const {
        return actor==in.actor && weapon==in.weapon && context==in.context &&
               skeleton==in.skeleton && thread==in.thread;
    }
};
// Serialized by scheduleLock. A frame may see zero or several simulation
// calls. Repeated step serials are intentional, gaps do not imply a release.
struct Tracker {
    SprintStep latest;
    Identity stepOwner,owner;
    Movement pending;
    u32 epoch,loss;
    bool updating;
    constexpr void reset(){
        latest.serial=0;updating=false;pending.update=0;
    }
    constexpr void observe(Identity in,SprintStep s){
        s.serial=latest.serial+1;
        latest=s;stepOwner=in;
    }
    constexpr void begin(Identity in,u32 currentEpoch,bool valid,u32 drops,u32 tick,u32 mode,float dt,float speed){
        pending.update=0;updating=valid;
        if(!valid)return;
        owner=in;epoch=currentEpoch;loss=drops;
        pending.playCount=pending.weightCount=0;
        pending.dt=dt;pending.worldTick=tick;pending.mode=mode;pending.speed=speed;
        pending.step.serial=0;
        if(latest.serial && stepOwner.matches(in) && latest.worldTick==tick)
            pending.step=latest;
    }
    constexpr void play(u32 context,u32 thread,PlaySample p){
        if(!updating || owner.context!=context || owner.thread!=thread)return;
        const u32 i=pending.playCount++;
        if(i<MaxPlays)pending.plays[i]=p;
    }
    constexpr void complete(Identity in,u32 currentEpoch,u32 drops,u32 serial){
        pending.update=updating && owner.matches(in) && epoch==currentEpoch && loss==drops ? serial : 0;
        updating=false;
    }
    constexpr void sample(Identity in,WeightSample w){
        if(!pending.update || !owner.matches(in))return;
        const u32 i=pending.weightCount++;
        if(i<MaxWeights)pending.weights[i]=w;
    }
    constexpr void publish(Identity in,u32 currentEpoch,u32 drops,u32 serial,u32 pass,Movement& out){
        out.update=0;
        if(pass && pending.update && pending.update==serial &&
           owner.matches(in) && epoch==currentEpoch && loss==drops){
            pending.pass=pass;
            out=pending;
        }
        pending.update=0;updating=false;
    }
};
static Tracker tracker={};
static Identity key(const OwnedMotion::Input& in){
    return {(u32)in.actor,(u32)in.weapon,(u32)in.context,(u32)in.skeleton,in.thread};
}
static u32 tick(){return *engine<u32*>(0x9a7428);} // B420 4C4420
static volatile long generation;
static bool enter(){
    if(!ScheduleEnter()){_InterlockedIncrement(&scheduleDropped);return false;}
    if(scheduleActive)return true;
    ScheduleLeave();return false;
}
}
static void ResetMovement(){
    using namespace MovementCapture;
    _InterlockedIncrement(&generation);
    tracker.reset();
}

// Observe the exact 66E860 call, including adjusted stamina dt. +348 is a
// one-update latch, not the player's held state. No interpretation of result 43.
static int ScheduleSprint(void* sprint,void* actor,u32 flags,bool blocked,float factor,float dt,float applied){
    using namespace MovementCapture;
    const long session=generation;
    const auto in=Input(Thread(),nullptr);
    const auto update=engine<SwimSprintUpdate>(0x66e860);
    if(in.actor!=actor || (in.proof&OwnedMotion::Required)!=OwnedMotion::Required ||
       sprint!=(u8*)actor+0x334 || field<void*>(actor,0)!=engine<void*>(0x8e80f8))
        return update(sprint,blocked,factor,applied);
    SprintStep s={};
    s.worldTick=tick();s.flags=flags;s.blocked=blocked;
    s.dt=dt;s.appliedDt=applied;s.factor=factor;
    s.requested=s.previousRequest=~0u;
    void* player=LocalInfantryAccess::currentLocalPlayer();
    if(player && field<void*>(player,0)==engine<void*>(0x8ac530)){
        s.requested=field<u8>(player,0x187);
        s.previousRequest=field<u8>(player,0x188);
    }
    s.pending=field<u8>(sprint,0x14);
    s.activeBefore=field<u8>(sprint,0x16);
    s.staminaBefore=field<float>(sprint,0x10);
    const int result=update(sprint,blocked,factor,applied);
    s.result=(u32)result;
    s.pendingAfter=field<u8>(sprint,0x14);
    s.activeAfter=field<u8>(sprint,0x16);
    s.staminaAfter=field<float>(sprint,0x10);
    typedef int (__stdcall* Query)(long long*);
    long long q=0;
    if((*engine<Query*>(0x87f124))(&q)){s.qpcLow=(u32)q;s.qpcHigh=(u32)((unsigned long long)q>>32);}
    if(enter()){
        if(session==generation)tracker.observe(key(in),s);
        ScheduleLeave();
    }
    return result;
}

static void BeginMovement(const OwnedMotion::Input& in,u32 currentEpoch,bool valid,float dt){
    using namespace MovementCapture;
    if(!enter())return;
    tracker.begin(key(in),currentEpoch,valid,scheduleDropped,tick(),NativeFirstPersonTransitionMode,
                  dt,field<float>(in.context,0x20));
    ScheduleLeave();
}
static void SchedulePlay(void* context,u32 token,void* trigger,void* bundle,u32 priority,
                         float start,float speed,void* result){
    using namespace MovementCapture;
    if(!enter())return;
    tracker.play((u32)context,Thread(),{token,(u32)trigger,(u32)bundle,priority,(u32)result,start,speed});
    ScheduleLeave();
}
// Caller holds scheduleLock. Only a matching return can promote Play observations.
static void CompleteMovement(const OwnedMotion::Input& in,u32 currentEpoch,u32 serial){
    using namespace MovementCapture;
    tracker.complete(key(in),currentEpoch,scheduleDropped,serial);
}
static void ScheduleWeight(const OwnedMotion::Input& in,u32 apply,u32 eventPath,
                           void* instance,void* source,void* bundle,u32 decision,
                           u32 original,u32 selected,u32 eventBits){
    using namespace MovementCapture;
    if(!enter())return;
    // The bridge may substitute the weight source. Both original FMULs
    // still use ECX (the actual sampled instance), including side snapshots.
    tracker.sample(key(in),{apply,eventPath,(u32)instance,(u32)source,(u32)bundle,decision,
        original,selected,field<u32>(instance,0x20),field<u32>(instance,0x24),eventBits,
        field<float>(source,0x1c)});
    ScheduleLeave();
}
static void PublishMovement(const OwnedMotion::Input& in,u32 currentEpoch,u32 pass){
    using namespace MovementCapture;
    tracker.publish(key(in),currentEpoch,scheduleDropped,schedule.update.serial,pass,schedule.movement);
}
