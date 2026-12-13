#pragma once
#include <cstdint>
#include "root_paint_stack.hpp"
#include "hud_scene_state.hpp"

// Bounded reporting only: source categories concern one producer call chain,
// never a cursor position, click, HUD label, or authority to move a component.
namespace huddeploymentorigin {
enum class Origin:uint32_t { Unknown=0, Ui=1, Cursor=2, Mixed=3 };
enum class StackResult:uint32_t { Unknown=0, Match=1, NoMatch=2 };
template<class Read> uint32_t deploymentOwner(uint32_t exe,Read& read)noexcept {
 const auto state=hudanchor::readHudSceneState(exe,read);
 return state.scene==hudanchor::HudScene::Deployment?state.items:0;
}
struct Identity {uint32_t manager=0,system=0,uiRoot=0,pointer=0,pointerChild=0;bool systemKnown=false,cursorKnown=false;};
template<class Read> Identity identity(uint32_t exe,uint32_t expectedManager,Read& read)noexcept {
 Identity out;uint32_t manager=0,v=0,system=0,root=0,again=0;
 if(!exe||exe>UINT32_MAX-0x610893||!expectedManager||!read(exe+0x610890,manager)||manager!=expectedManager||
    manager>UINT32_MAX-0xf7||!read(manager,v)||v!=exe+0x526130||!read(manager+0xf4,system)||
    !system||system>UINT32_MAX-0x23||!read(system,v)||v!=exe+0x535410||
    !read(system+0x18,root)||!root||!read(exe+0x610890,again)||again!=manager||
    !read(manager+0xf4,again)||again!=system||!read(system+0x18,again)||again!=root)return out;
 out.manager=manager;out.system=system;out.uiRoot=root;out.systemKnown=true;
 uint32_t pointer=0,pv=0,draw=0,active=0,child=0;
 if(read(system+0x20,pointer)&&pointer&&pointer<=UINT32_MAX-0x13&&read(pointer,pv)&&pv&&pv<=UINT32_MAX-0x43&&
    read(pv+0x40,draw)&&draw==exe+0x428e70&&read(pointer+0x10,active)&&(active&255)&&
    read(pointer+0xc,child)&&child&&read(system+0x20,again)&&again==pointer&&
    read(pointer+0xc,again)&&again==child){out.pointer=pointer;out.pointerChild=child;out.cursorKnown=true;}
 return out;
}
template<class Read> StackResult cursorStack(uint32_t frame,uint32_t low,uint32_t high,uint32_t exe,
 const Identity& id,Read& read)noexcept {
 if(!id.systemKnown||!id.cursorKnown||!frame||low>=high||exe>UINT32_MAX-0x42a29b)return StackResult::Unknown;
 auto contains=[&](uint32_t p,uint32_t bytes){return !(p&3u)&&p>=low&&p<=high&&bytes<=high-p;};
 uint32_t at=frame;
 for(unsigned i=0;i<128;++i){uint32_t parent=0,ret=0;
  if(!contains(at,8)||!read(at,parent)||!read(at+4,ret))return StackResult::Unknown;
  if(ret==exe+0x428f32){
   if(!contains(at,28)||!contains(parent,16)||parent<at+28||parent-low<0x48)return StackResult::Unknown;
   uint32_t args[5]{};for(unsigned j=0;j<5;++j)if(!read(at+8+4*j,args[j]))return StackResult::Unknown;
   uint32_t pointerReturn=0,systemArg=0,paintReturn=0,now=0;
   if(args[0]!=id.system||args[1]!=parent-0x10||args[2]!=parent-0x2c||args[3]!=0||args[4]!=parent-0x48||
      !read(parent+4,pointerReturn)||pointerReturn!=exe+0x428d82||!read(parent+8,systemArg)||systemArg!=id.system||
      !read(parent+12,paintReturn)||paintReturn!=exe+0x42a29b||!read(id.system+0x20,now)||now!=id.pointer||
      !read(id.pointer+0xc,now)||now!=id.pointerChild)return StackResult::Unknown;
   return StackResult::Match;
  }
  if(!parent)return StackResult::NoMatch;
  if(parent<=at||!contains(parent,8))return StackResult::Unknown;at=parent;
 }
 return StackResult::Unknown;
}
template<class Read> Origin classify(uint32_t frame,uint32_t low,uint32_t high,uint32_t exe,
 const Identity& id,Read& read)noexcept {
 if(!id.systemKnown)return Origin::Unknown;
 const auto ui=hudpaintstack::scan(frame,low,high,exe+0x42a290,id.system,id.uiRoot,read).status;
 const auto cursor=cursorStack(frame,low,high,exe,id,read);
 const auto after=identity(exe,id.manager,read);
 if(!after.systemKnown||after.system!=id.system||after.uiRoot!=id.uiRoot)return Origin::Unknown;
 if(cursor==StackResult::Match&&ui==hudpaintstack::Status::NoMatch&&after.cursorKnown&&
    after.pointer==id.pointer&&after.pointerChild==id.pointerChild)return Origin::Cursor;
 if(ui==hudpaintstack::Status::Match&&cursor==StackResult::NoMatch)return Origin::Ui;
 return Origin::Unknown;
}
struct Receipt {
 // A short, bounded deployment-only search. After enough UI samples, later
 // UI-first batches are skipped to look for cursor/unknown starts; a skipped
 // batch is never asserted to be UI-only.
 enum {MaxBatches=12,MaxIntervals=64,IntervalMs=500,MaxProbesPerWindow=32,
       MaxCandidateProbes=512,UiQuota=2,CursorQuota=4,UnknownQuota=2};
 enum Fault:uint32_t { Gap=1,Truncated=2,SceneUnproven=4,UploadMismatch=8,FinalMismatch=16,MixedOrigins=32 };
 uint64_t generation=0;uint32_t quad=0,thread=0,sceneOwner=0,covered=0,intervals=0,flags=0,ui=0,cursor=0,unknown=0,batches=0,last=0;
 uint32_t probes=0,windowProbes=0,uiStarts=0,cursorStarts=0,unknownStarts=0,uiSamples=0,cursorSamples=0,unknownSamples=0,mixedSamples=0,skippedUi=0,skippedCursor=0,skippedUnknown=0;
 bool active=false,attempted=false,uploadSeen=false,uploadOk=false,exhaustionReported=false;
 bool due(uint32_t now)const noexcept{return !active&&batches<MaxBatches&&probes<MaxCandidateProbes&&
   !(uiStarts>=UiQuota&&cursorStarts>=CursorQuota&&unknownStarts>=UnknownQuota)&&
   (!attempted||uint32_t(now-last)>=IntervalMs||windowProbes<MaxProbesPerWindow);}
 bool probe(uint32_t now)noexcept {
  if(!due(now))return false;
  if(!attempted||uint32_t(now-last)>=IntervalMs){attempted=true;last=now;windowProbes=0;}
  ++windowProbes;return true;
 }
 // A failed/absent Deployment proof ends this burst, so ordinary gameplay
 // still incurs at most one optional scene probe per half-second window.
 void stopBurst()noexcept {windowProbes=MaxProbesPerWindow;}
 bool acceptFirst(Origin origin)noexcept {
  if(probes>=MaxCandidateProbes)return false;++probes;
  if(origin==Origin::Ui&&uiStarts>=UiQuota){++skippedUi;return false;}
  if(origin==Origin::Cursor&&cursorStarts>=CursorQuota){++skippedCursor;return false;}
  if(origin!=Origin::Ui&&origin!=Origin::Cursor&&unknownStarts>=UnknownQuota){++skippedUnknown;return false;}
  return true;
 }
 void started(Origin origin)noexcept {if(origin==Origin::Ui)++uiStarts;else if(origin==Origin::Cursor)++cursorStarts;else ++unknownStarts;}
 bool takeExhaustion()noexcept {if(exhaustionReported||probes<MaxCandidateProbes)return false;exhaustionReported=true;return true;}
 bool begin(uint32_t now,uint64_t gen,uint32_t q,uint32_t tid,uint32_t owner)noexcept {
  if(active||batches>=MaxBatches||!gen||!q||!tid||!owner)return false;
  if(!attempted){attempted=true;last=now;}active=true;++batches;
  generation=gen;quad=q;thread=tid;sceneOwner=owner;covered=intervals=flags=ui=cursor=unknown=0;uploadSeen=uploadOk=false;return true;
 }
 bool matches(uint64_t gen,uint32_t q,uint32_t tid)const noexcept{return active&&generation==gen&&quad==q&&thread==tid;}
 void production(uint64_t gen,uint32_t q,uint32_t tid,uint32_t first,uint32_t count,bool deployment,Origin origin)noexcept {
  if(!matches(gen,q,tid))return;if(first!=covered||!count||count<=first){flags|=Gap;return;}
  covered=count;if(!deployment)flags|=SceneUnproven;
  if(intervals>=MaxIntervals){flags|=Truncated;return;}++intervals;
  if(origin==Origin::Ui)++ui;else if(origin==Origin::Cursor)++cursor;else ++unknown;
 }
 void upload(uint64_t gen,uint32_t q,uint32_t tid,uint32_t count,bool success,bool deployment)noexcept {
  if(!matches(gen,q,tid))return;uploadSeen=true;uploadOk=success&&deployment&&count==covered;
  if(!uploadOk)flags|=UploadMismatch;if(!deployment)flags|=SceneUnproven;
 }
 Origin finish(uint64_t gen,uint32_t q,uint32_t tid,uint32_t count,bool batchValidated,bool deployment)noexcept {
  if(!matches(gen,q,tid))return Origin::Unknown;
  if(!deployment)flags|=SceneUnproven;if(!uploadSeen||!uploadOk||count!=covered||!batchValidated)flags|=FinalMismatch;
  if(ui&&cursor){flags|=MixedOrigins;++mixedSamples;}
  const Origin result=flags||unknown||!intervals?Origin::Unknown:ui?Origin::Ui:cursor?Origin::Cursor:Origin::Unknown;
  if(result==Origin::Ui)++uiSamples;else if(result==Origin::Cursor)++cursorSamples;
  else ++unknownSamples;
  active=false;return result;
 }
 void abandon()noexcept{if(active)++unknownSamples;active=false;}
};
}
