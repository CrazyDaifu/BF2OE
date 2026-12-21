#pragma once
// D55: bounded observation of the current held weapon's loaded ADS reference.
// Include after NativeRootReloadPolicy.h. Call tick only on the native input /
// simulation owner thread. It never retains or dereferences an old native pointer.
// The snapshot is an asset observation, NOT a live render pose or lens receipt.
namespace AdsReferenceRead {
enum Reason { Ready=0, NoCurrentOwner=1, UnsupportedLayout=2, MissingAsset=3,
              InvalidPose=4, ChangedDuringRead=5, BudgetPending=6, Expired=7, Busy=8, RevisionExhausted=9 };
struct Identity {
 u32 actor,weapon,actorSerial,weaponSerial,context,skeleton,pose,definition;
};
struct Snapshot {
 u32 size,version,known,reason,observedAt,animation,attempts,successes,revision;
 Identity identity;
 PoseMatrix camera,root,mesh,relative;
};
struct Current {void *actor,*player,*weapon,*zoom,*component,*context,*skeleton,*pose,*definition;Identity identity;};
static Snapshot snapshot={0};
static volatile long lock=0;
static u32 lastAttempt=0,attempted=0;
static u32 revisionSequence=0; // Never wraps or reuses a published diagnostic epoch.
static bool enter(){return _InterlockedCompareExchange(&lock,1,0)==0;}
static void leave(){_InterlockedExchange(&lock,0);}
static void zero(Snapshot& s,u32 reason){
 u32* words=(u32*)&s;for(u32 i=0;i<sizeof(s)/4;++i)words[i]=0;
 s.size=sizeof(s);s.version=1;s.reason=reason;
}
static void publish(Snapshot& next){
 // The zero epoch can never be accepted by a multi-query diagnostic consumer.
 // Once exhausted, stay unknown until process restart rather than wrap/reuse.
 if(revisionSequence>=0xfffffffeu){
  revisionSequence=0xffffffffu;
  u32 tries=next.attempts,success=next.successes;zero(next,RevisionExhausted);
  next.attempts=tries;next.successes=success;
 }else next.revision=++revisionSequence;
 snapshot=next;
}
static void invalidate(u32 reason){
 Snapshot next;zero(next,reason);next.attempts=snapshot.attempts;next.successes=snapshot.successes;
 publish(next);
}
static bool same(const Identity& a,const Identity& b){
 return a.actor==b.actor&&a.weapon==b.weapon&&a.actorSerial==b.actorSerial&&
 a.weaponSerial==b.weaponSerial&&a.context==b.context&&a.skeleton==b.skeleton&&
 a.pose==b.pose&&a.definition==b.definition;
}
// All addresses are obtained afresh from the current native owner. The numeric
// identity in a previous snapshot is comparison-only and is never dereferenced.
static bool current(Current& c){
 c.actor=local_actor();c.player=LocalInfantryAccess::currentLocalPlayer();c.weapon=c.zoom=0;
 if(!LensSelectedContext(c.actor,c.player,c.weapon,c.zoom,false))return false;
 if(field<u32>(c.actor,0x2b8)||!field<u8>(c.weapon,0x1cc))return false;
 c.component=field<void*>(c.weapon,0x1a4);
 if(!c.component||field<void*>(c.component,0)!=engine<void*>(0x8f6ca0))return false;
 c.context=field<void*>(c.component,4);c.skeleton=field<void*>(c.actor,0x288);
 if(!c.context||!c.skeleton)return false;
 c.pose=field<void*>(c.skeleton,4);c.definition=field<void*>(c.skeleton,8);
 if(!c.pose||!c.definition)return false;
 c.identity.actor=(u32)c.actor;c.identity.weapon=(u32)c.weapon;
 c.identity.actorSerial=field<u32>(c.actor,0x10);c.identity.weaponSerial=field<u32>(c.weapon,0x10);
 c.identity.context=(u32)c.context;c.identity.skeleton=(u32)c.skeleton;
 c.identity.pose=(u32)c.pose;c.identity.definition=(u32)c.definition;
 return true;
}
static void* animation(void* weapon,void* context){
 if(WeaponProfileIndex(weapon)<0){
  const bool side=(field<u32>(context,8)&16)!=0;
  u32 kind=0;
  return AdsPoseReference::genericClip(context,side,RootAuthoredSideIdle(weapon,context,side),kind);
 }
 return RootSingleAnimation(RootSingleBundle(RootNamedTrigger(context,"zoom_still")));
}
static bool read(Current& c,Snapshot& out){
 SemanticRig::Layout rig,verified;
 if(!SemanticRig::profile(c.actor,c.skeleton,rig)){out.reason=UnsupportedLayout;return false;}
 void* asset=animation(c.weapon,c.context);if(!asset){out.reason=MissingAsset;return false;}
 // Existing verified sampler, not RootPrepare: no reload gates/caches/counters.
 if(!SemanticRig::supports(asset,rig)||!RootReadAssetFrame(asset,rig.camera,0,&out.camera)||!RootReadAssetFrame(asset,rig.root,0,&out.root)||
    !RootReadAssetFrame(asset,rig.mesh,0,&out.mesh)){out.reason=InvalidPose;return false;}
 out.relative=PoseMul(PoseMul(out.mesh,out.root),PoseInv(out.camera));
 if(!PoseRigid(out.camera)||!PoseRigid(out.root)||!PoseRigid(out.mesh)||!PoseRigid(out.relative)){
  out.reason=InvalidPose;return false;
 }
 Current after;
 if(!current(after)||!same(c.identity,after.identity)||c.component!=after.component||
    !SemanticRig::profile(after.actor,after.skeleton,verified)||verified.revision!=rig.revision||animation(after.weapon,after.context)!=asset||!SemanticRig::supports(asset,rig)){out.reason=ChangedDuringRead;return false;}
 out.identity=after.identity;out.animation=(u32)asset;out.known=1;out.reason=Ready;return true;
}
static void tick(u32 now){
 if(!enter())return;
 Current c;
 if(!current(c)){invalidate(NoCurrentOwner);leave();return;}
 if(snapshot.known&&!same(c.identity,snapshot.identity))invalidate(BudgetPending);
 // A switch cannot bypass the global sampling budget. Only fresh owner identity
 // checks run at input frequency; tree lookup and bone sampling run at most 4 Hz.
 if(attempted&&(u32)(now-lastAttempt)<250u){leave();return;}
 attempted=1;lastAttempt=now;
 Snapshot next;zero(next,BudgetPending);next.attempts=snapshot.attempts+1;next.successes=snapshot.successes;
 if(read(c,next)){next.observedAt=now;++next.successes;}
 else {u32 reason=next.reason,tries=next.attempts,success=next.successes;zero(next,reason);next.attempts=tries;next.successes=success;}
 publish(next);leave();
}
// Copy-only getter; no native reads, no original pointers, no root state writes.
// Expiry also protects stopped input/death/loading without relying on another tick.
static bool copy(Snapshot& out,u32 now){
 zero(out,Busy);if(!enter())return false;out=snapshot;leave();
 if(!out.size)zero(out,NoCurrentOwner);
 if(out.known&&(u32)(now-out.observedAt)>=250u){
  u32 tries=out.attempts,success=out.successes;zero(out,Expired);out.attempts=tries;out.successes=success;
 }
 return out.known!=0;
}
}
