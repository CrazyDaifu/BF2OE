#pragma once
#include <cstdint>
#include "batch_core.hpp"
#include "root_paint_stack.hpp"
#include "deployment_origin_diagnostic.hpp"

// Bounded diagnostics. The old stack slot can choose when to sample, never
// establish cursor identity or grant drawing authority.
namespace phaseprobe {
struct Identity {uint32_t scene=0,system=0,root=0,pointer=0,child=0;};
inline bool same(const Identity& a,const Identity& b)noexcept {
 return a.scene&&a.scene==b.scene&&a.system&&a.system==b.system&&a.root&&a.root==b.root&&
        a.pointer&&a.pointer==b.pointer&&a.child&&a.child==b.child;
}
enum class Step { Stop, SkipLikelyUi, ProbeStrictCursor };
struct Scheduler {
 static constexpr unsigned MaxMarkerReads=2048,MaxHeavyProbes=8,MaxEvents=8192,MaxAgeMs=250;
 uint32_t rootFrame=0,paintFrame=0,thread=0,expectedReturn=0,started=0;
 Identity id{};unsigned events=0,reads=0,heavy=0,every=1;bool active=false;
 bool begin(const hudpaintstack::Evidence& evidence,uint32_t low,uint32_t high,uint32_t tid,
            uint32_t uiReturn,uint32_t now,const Identity& identity,unsigned sampleEvery=1)noexcept {
  const uint32_t root=evidence.frame,paint=evidence.paintFrame;
  if(evidence.status!=hudpaintstack::Status::Match||evidence.system!=identity.system||
     evidence.currentRoot!=identity.root||!root||root>UINT32_MAX-64||!paint||!tid||!uiReturn||
     !sampleEvery||(root&3)||low>=high||high<8||root<low||root>high-8||
     paint!=root+64||paint>high-8||!same(identity,identity))return false;
  rootFrame=root;paintFrame=paint;thread=tid;expectedReturn=uiReturn;started=now;id=identity;
  events=reads=heavy=0;every=sampleEvery;active=true;return true;
 }
 template<class Read> Step next(uint32_t now,uint32_t tid,uint32_t low,uint32_t high,Read& read)noexcept {
  // This is only a bounded scheduling hint. Live scene and identity are
  // separately revalidated before any source attribution is recorded.
  if(!active||tid!=thread||uint32_t(now-started)>MaxAgeMs||
     low>=high||high<8||rootFrame<low||rootFrame>high-8||paintFrame>high-8||
     events>=MaxEvents||reads>=MaxMarkerReads||heavy>=MaxHeavyProbes){active=false;return Step::Stop;}
  ++events;if((events-1)%every)return Step::SkipLikelyUi;
  ++reads;uint32_t ret=0;
  if(read(rootFrame+4,ret)&&ret==expectedReturn)return Step::SkipLikelyUi;
  // A changed/unreadable stale slot means only "probe now". Strict cursor
  // stack/identity validation must independently establish cursor origin.
  ++heavy;return Step::ProbeStrictCursor;
 }
};

enum class Result { Unknown, CursorIntervalSubmitted, CursorIntervalNativePending };
struct LateCursor {
 uint64_t generation=0;uint32_t quad=0,thread=0,first=0,end=0;Identity id{};bool active=false;
 bool matches(uint64_t gen,uint32_t q,uint32_t tid)const noexcept {
  return active&&generation==gen&&quad==q&&thread==tid;
 }
 bool begin(const hud_batch::Core& core,const hud_batch::Production& p,
            const Identity& identity,bool strictCursorMatch)noexcept {
  if(!strictCursorMatch||!same(identity,identity)||!p.valid||!core.batch.present||core.batch.poisoned||
     !p.thread||p.thread!=core.batch.thread||p.quad!=core.batch.quad||p.count!=core.batch.covered||
     (p.delta!=3&&p.delta!=6)||p.count<p.delta||p.count>=hud_batch::Capacity)return false;
  generation=core.batch.generation;quad=p.quad;thread=p.thread;first=p.count-p.delta;end=p.count;id=identity;active=true;return true;
 }
 Result finish(const hud_batch::Core& core,const hud_batch::Draw& draw,const Identity& current,
               bool preDrawTicketValid,uint32_t ticketNativeVB,
               bool drawIsNativeFallback,bool applied,bool submitted,bool restored)noexcept {
  if(!active||!same(id,current)||generation!=core.batch.generation||quad!=draw.quad||thread!=draw.thread||
     first>=end||end>draw.count||!preDrawTicketValid){active=false;return Result::Unknown;}
  active=false;
  if(drawIsNativeFallback)return Result::CursorIntervalNativePending;
  if(!draw.streamChecked||!draw.declarationFloat3||!draw.ordinaryFrequency||
     !ticketNativeVB||draw.streamVB!=ticketNativeVB||draw.streamOffset||draw.streamStride!=hud_batch::Stride)return Result::Unknown;
  if(applied&&submitted&&restored)return Result::CursorIntervalSubmitted;
  return Result::Unknown;
 }
 // Until every other interval has its own independently verified source,
 // the whole batch's origin remains unknown even after a cursor match.
 bool wholeBatchOriginKnown(uint32_t finalCount)const noexcept{return first==0&&end==finalCount;}
};

// Session-bounded orchestration of the production sampler. Every saved native
// address is used only by this observation and is revalidated before source
// attribution; no result is consumed by HUD placement or input handling.
struct Probe {
 enum { MaxAttempts=8,MaxMatches=4 };
 Scheduler scheduler;LateCursor late;
 unsigned attempts=0,matchesFound=0,reported=0;uint32_t manager=0;
 static Identity convert(uint32_t scene,const huddeploymentorigin::Identity& id)noexcept {
  return {scene,id.system,id.uiRoot,id.pointer,id.pointerChild};
 }
 template<class Read> bool arm(uint32_t now,uint32_t frame,uint32_t low,uint32_t high,
                                uint32_t tid,uint32_t exe,uint32_t currentManager,Read& read)noexcept {
  if(scheduler.active||late.active||attempts>=MaxAttempts||matchesFound>=MaxMatches||
     !exe||exe>UINT32_MAX-0x42a290)return false;
  const uint32_t scene=huddeploymentorigin::deploymentOwner(exe,read);
  if(!scene)return false;
  const auto native=huddeploymentorigin::identity(exe,currentManager,read);
  if(!native.systemKnown||!native.cursorKnown)return false;
  const auto id=convert(scene,native);
  const auto ui=hudpaintstack::scan(frame,low,high,exe+0x42a290,native.system,native.uiRoot,read);
  if(huddeploymentorigin::deploymentOwner(exe,read)!=scene)return false;
  const auto after=huddeploymentorigin::identity(exe,currentManager,read);
  if(!after.systemKnown||!after.cursorKnown||!same(id,convert(scene,after)))return false;
  if(!scheduler.begin(ui,low,high,tid,exe+0x42a290,now,id,1))return false;
  manager=currentManager;++attempts;return true;
 }
 template<class Read> bool producer(uint32_t now,uint32_t frame,uint32_t low,uint32_t high,
                                    uint32_t exe,const hud_batch::Core& core,const hud_batch::Production& p,Read& read)noexcept {
  if(late.active){if(!late.matches(core.batch.generation,p.quad,p.thread))late.active=false;else return false;}
  const Step step=scheduler.next(now,p.thread,low,high,read);
  if(step!=Step::ProbeStrictCursor)return false;
  const uint32_t scene=huddeploymentorigin::deploymentOwner(exe,read);
  const auto native=huddeploymentorigin::identity(exe,manager,read);
  const auto current=convert(scene,native);
  if(!native.systemKnown||!native.cursorKnown||!same(scheduler.id,current))return false;
  const auto origin=huddeploymentorigin::classify(frame,low,high,exe,native,read);
  if(origin!=huddeploymentorigin::Origin::Cursor||huddeploymentorigin::deploymentOwner(exe,read)!=scene)return false;
  if(!late.begin(core,p,current,true))return false;
  ++matchesFound;scheduler.active=false;return true;
 }
 template<class Read> Result finish(uint32_t exe,const hud_batch::Core& core,const hud_batch::Draw& draw,
                                     bool preDrawTicketValid,uint32_t ticketNativeVB,
                                     bool nativeFallback,bool applied,bool submitted,bool restored,Read& read)noexcept {
  if(!late.active)return Result::Unknown;
  const uint32_t scene=huddeploymentorigin::deploymentOwner(exe,read);
  const auto native=huddeploymentorigin::identity(exe,manager,read);
  const auto current=convert(scene,native);
  if(!native.systemKnown||!native.cursorKnown||huddeploymentorigin::deploymentOwner(exe,read)!=scene){late.active=false;return Result::Unknown;}
  return late.finish(core,draw,current,preDrawTicketValid,ticketNativeVB,nativeFallback,applied,submitted,restored);
 }
};
}
