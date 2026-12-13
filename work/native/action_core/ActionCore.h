#pragma once
// Shared input observation and trace layout. Each action owns its live requests.
namespace ActionCore {
typedef unsigned int Word;
enum Kind { Fire, Reload, Jump, Select, AdsEnter, AdsExit, StartInspect, ObserveFrame };
enum Source { Physical, BufferedPhysical, QuickAction, AutoReturn, HoldReconcile, Cosmetic };
enum Result { Pass, Defer, Drop, CancelCosmeticAndPass };
enum Block { NoBlock=0, ReloadBlock=1, DeployBlock=2, BusyBlock=4, QuickBlock=8, ZoomBlock=16, MovementBlock=32, UnknownBlock=64 };
enum Invalid { NoInvalid=0, ContextInvalid=1, WeaponChanged=2, ActorChanged=4, InputDisabled=8, FreshInput=16, Expired=32, IdentityUnverified=64 };
enum Known { LocalKnown=1, ActiveKnown=2, AmmoKnown=4, ZoomKnown=8, AnimationKnown=16, LifeKnown=32, BusyKnown=64, SprintKnown=128, GenerationKnown=256, FireKnown=512 };
enum ReloadVariant { ReloadUnknown, TacticalReload, EmptyReload };
enum ReloadPhase { ReloadUnobserved, ReloadRequested, ReloadAccepted, ReloadInProgress, ReloadCompleted, ReloadCancelled };
struct ReloadFacts {
    ReloadVariant variant;ReloadPhase phase;
    Word acceptedKnown,animationPlaying,completionKnown;
    Word timingKnown,startedAt,durationMs;
};
struct InputSnapshot {
    Word words[70]; // native by-value InputPacket is 0x118 bytes
    Word ring,packet,serial,blocked,now;
    Word reloadHeld,knifeHeld,grenadeHeld;
};
struct ActionFacts {
    Word actor,weapon,context,actorEpoch,weaponEpoch,known;
    Word localInfantry,inputBlocked,weaponActive,alive;
    Word ammoState,fireState,zoomed,reloadPlaying,deploying,weaponBusy;
    Word moving,sprinting,quickMask,inspectTracked;
    ReloadFacts reload;
};
struct Intent { Kind kind; Source source; Word sequence; };
struct Decision { Result result; Word blockers,invalidators,maxDeferMs; Kind cancel; };
struct Context {
    Word actor,weapon,ring,actorEpoch,weaponEpoch,blocked,initialized;
    void update(Word a,Word w,Word r,Word b,bool actorIdentityChanged=false,bool weaponIdentityChanged=false) {
        bool actorChange=!initialized || actor!=a || ring!=r || blocked!=b || actorIdentityChanged;
        if(actorChange)++actorEpoch;
        if(actorChange || weapon!=w || weaponIdentityChanged)++weaponEpoch;
        actor=a;weapon=w;ring=r;blocked=b;initialized=1;
    }
};
inline bool valid(const InputSnapshot& s,Word action) {
    return action<64 && (s.words[64+action/32]&(1u<<(action%32)))!=0;
}
inline float value(const InputSnapshot& s,Word action) {
    union Bits { Word u;float f; } v;v.u=action<64?s.words[action]:0;return v.f;
}
inline bool down(const InputSnapshot& s,Word a) {return valid(s,a)&&value(s,a)>0.5f;}
inline bool selecting(const InputSnapshot& s) {
    for(Word a=14;a<=22;++a)if(down(s,a))return true;
    return down(s,45)||down(s,60)||down(s,61);
}
inline Decision decision(Result r,Word b=0,Word invalid=0,Word delay=0) {
    Decision d={r,b,invalid,delay,StartInspect};return d;
}
struct TraceRow { Word sequence,serial,actorEpoch,weaponEpoch,source,kind,result,blockers,invalidators; };
struct Trace {
    Word enabled,sequence;TraceRow rows[128];
    void append(Word serial,Word ae,Word we,const Intent& i,const Decision& d) {
        if(!enabled)return;
        Word next=sequence+1;TraceRow& r=rows[(next-1)&127];r.sequence=0;
        r.serial=serial;r.actorEpoch=ae;r.weaponEpoch=we;r.source=i.source;r.kind=i.kind;
        r.result=d.result;r.blockers=d.blockers;r.invalidators=d.invalidators;r.sequence=next;sequence=next;
    }
};
} // namespace ActionCore
