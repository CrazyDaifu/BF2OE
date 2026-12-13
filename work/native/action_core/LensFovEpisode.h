#pragma once
// Bounded value-only scheduling history, never a retained mask or pointer dereference.
namespace LensFovEpisode {
struct Identity {unsigned player,actor,weapon,zoom,actorSerial,weaponSerial,templ,level;};
struct Policy {unsigned ratio,threshold,strength,coefficient,nativeDefault,scale;};
inline bool sameActor(const Identity&a,const Identity&b){return a.player==b.player&&a.actor==b.actor&&a.actorSerial==b.actorSerial;}
inline bool sameWeapon(const Identity&a,const Identity&b){return sameActor(a,b)&&a.weapon==b.weapon&&a.zoom==b.zoom&&a.weaponSerial==b.weaponSerial&&a.templ==b.templ;}
inline bool same(const Identity&a,const Identity&b){return sameWeapon(a,b)&&a.level==b.level;}
inline bool samePolicy(const Policy&a,const Policy&b){return a.ratio==b.ratio&&a.threshold==b.threshold&&a.strength==b.strength&&a.coefficient==b.coefficient&&a.nativeDefault==b.nativeDefault&&a.scale==b.scale;}
enum Qualification {Unknown=0,Confirmed=1,Deferred=2};
struct Entry {unsigned qualification;Identity id;Policy policy;unsigned target;};
struct Completed {bool valid,coupled;Identity id;Policy policy;unsigned target,nativeDefault,scale,output,present,nativeCurrent,attempt,nativeTarget;};
struct State {
 unsigned mode;bool active,released,coupled,blocked,trial,trialUsed,successful,settledTrial,waitingTarget;
 Identity id;Policy policy;unsigned target;Entry entries[4];unsigned next;Completed last;
 void reset(){mode=0;active=released=coupled=blocked=trial=trialUsed=successful=settledTrial=waitingTarget=false;id={};policy={};target=next=0;last={};for(unsigned i=0;i<4;++i)entries[i]={};}
 void setMode(unsigned value){if(value!=1){reset();mode=value;return;}if(mode!=1){reset();mode=1;}}
 void owner(const Identity& current){
  if(last.valid&&!sameWeapon(last.id,current))last.valid=false;
  if(id.actor&&!sameActor(id,current)){const unsigned m=mode;reset();mode=m;}
  else if(active&&!sameWeapon(id,current)){active=released=coupled=blocked=trial=trialUsed=successful=settledTrial=waitingTarget=false;}
  if(!active)id=current;
 }
 unsigned lookup(const Identity& current,unsigned rawTarget,const Policy& configured)const{
  for(unsigned i=0;i<4;++i)if(entries[i].qualification&&same(entries[i].id,current)&&entries[i].target==rawTarget&&samePolicy(entries[i].policy,configured))return entries[i].qualification;
  return Unknown;
 }
 // A learned target or a freshly checked authored level qualifies only a transient draw.
 // It must never arm the camera or turn a waiting episode into an active one.
 unsigned waitingGlassTarget(const Identity& current,const Policy& configured,unsigned authored=0)const{
  if(mode!=1||active||!waitingTarget||!current.level||!same(id,current))return 0;
  for(const auto& entry:entries){
   if(!entry.qualification||!same(entry.id,current))continue;
   if(entry.qualification!=Confirmed||!samePolicy(entry.policy,configured))return 0;
   return !authored||entry.target==authored?entry.target:0;
  }
  return authored;
 }
 void store(unsigned qualification){
  unsigned slot=4;for(unsigned i=0;i<4;++i)if(entries[i].qualification&&same(entries[i].id,id)){slot=i;break;}
  if(slot==4){slot=next;next=(next+1u)%4u;}entries[slot]={qualification,id,policy,target};
 }
 void release(){
  if(!active)return;
  if(!settledTrial){if(trial&&trialUsed&&!successful&&!blocked)store(Deferred);settledTrial=true;}
  released=true;
 }
 void input(const Identity& current,bool ads){owner(current);if(active&&!ads)release();}
 void invalidate(){last.valid=false;if(active){coupled=false;blocked=true;trial=false;}waitingTarget=false;}
 bool observe(const Identity& current,bool ads,unsigned rawTarget,const Policy& configured,bool eligible,bool atStart,bool waitTarget){
  owner(current);
  if(!ads){if(active){release();if(!samePolicy(policy,configured)||!eligible)invalidate();}return mode==1&&active&&coupled&&!blocked;}
  if(!active||released||!same(id,current)){
   // A committed ADS level can precede its native target. Wait only while the
   // actual camera is still at HIP; never start compensation after native zoom.
   if(waitTarget&&atStart){active=false;coupled=false;waitingTarget=true;id=current;return false;}
   active=true;released=false;blocked=false;successful=settledTrial=trialUsed=waitingTarget=false;
   id=current;policy=configured;target=rawTarget;
   const unsigned qualification=lookup(current,rawTarget,configured);
   coupled=mode==1&&eligible&&atStart&&qualification!=Deferred;
   trial=coupled&&qualification==Unknown;
  }else if(target!=rawTarget||!samePolicy(policy,configured)||!eligible)invalidate();
  return mode==1&&coupled&&!blocked;
 }
 void completed(unsigned nativeDefault,unsigned scale,unsigned output,unsigned present,unsigned nativeCurrent=0,unsigned actualTarget=0,unsigned attempt=0){last={true,active&&coupled&&!blocked,id,policy,target,nativeDefault,scale,output,present,nativeCurrent,attempt,actualTarget?actualTarget:target};}
 void submitted(float progress){if(active&&trial&&coupled&&!released&&progress>0.0f)trialUsed=true;}
 bool learn(const Identity& current,unsigned rawTarget,const Policy& configured){
  if(mode!=1||!active||released||blocked||!same(id,current)||target!=rawTarget||!samePolicy(policy,configured))return false;
  successful=true;store(Confirmed);return true; // Never changes this episode's mode.
 }
 unsigned status() const {unsigned count=0;for(unsigned i=0;i<4;++i)if(entries[i].qualification)++count;return mode|(active?4u:0u)|(coupled?8u:0u)|(released?16u:0u)|(blocked?32u:0u)|(waitingTarget?64u:0u)|(trial?128u:0u)|(count<<8)|(trialUsed?4096u:0u)|(successful?8192u:0u)|((active?lookup(id,target,policy):0u)<<14);}
};
}
