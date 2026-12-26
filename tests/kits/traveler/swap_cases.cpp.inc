static U emptyOtherMask=0;
static TravelerSwap setup(U selected,U initialMask,U winner,bool sameGun,bool sameOne){
 arming=false;memory.clear();slotOf.clear();active.clear();children.clear();usePhase.clear();carryBySlot.clear();uncarryBySlot.clear();
 lifeSeen=postLifeCalls=deadReads=0;seenOp=0;failureHit=false;identityLive=policyLive=true;alwaysFailCarry=false;totalCarry=selectionCalls=dieAfter=expireAfter=nonTargetDeactivations=0;CustomKitP349TravelerTrace.lastReason=0;
 TravelerSwap p={};p.ticket.actor=0x10000;p.ticket.actorId=77;p.ticket.player=0x20000;p.ticket.oldKit=0x30000;p.ticket.oldId=88;p.ticket.oldTemplate=0x31000;p.auxiliary=0x40000;p.count=9;p.selected=selected;
 cell(p.ticket.actor,0x10)=77;cell(p.ticket.actor,0x1f0)=p.ticket.oldKit;cell(p.ticket.oldKit,0x10)=88;cell(p.ticket.oldKit,0x14)=p.ticket.oldTemplate;
 cell(p.ticket.actor,0x1fc)=0x50000;cell(p.ticket.actor,0x200)=0x50000+36;cell(p.ticket.actor,0x1e0)=selected;
 for(U slot=1;slot<=8;++slot){
  if(slot>=4&&(emptyOtherMask&(1u<<slot)))continue;
  if((slot==2&&!(initialMask&1))||(slot==3&&!(initialMask&2)))continue;
  U item=0x100000+slot*0x10000;p.items[slot]=item;p.ids[slot]=100+slot;slotOf[item]=slot;
  cell(item,0x10)=100+slot;cell(item,0x1e4)=item+0x900;cell(item+0x900,4)=p.ticket.player;cell(0x50000,slot*4)=item;
  cell(item,0x400)=31+slot;cell(item,0x404)=700+slot;usePhase[item]=2;
  if(slot==selected){active[item]=1;cell(p.ticket.actor,0x1b8)=item;nativeAttach(p.ticket.actor,item);}
 }
 for(U slot:{1u,winner}){
  U item=p.items[slot],next=((slot==1?sameOne:sameGun)&&item)?item:0x800000+slot*0x10000;
  p.next[slot]=next;slotOf[next]=slot;if(next!=item){cell(next,0x10)=200+slot;nativeAttach(p.auxiliary,next);}p.nextIds[slot]=field(next,0x10);
 }
 arming=true;++scenarios;return p;
}
static void preserved(const TravelerSwap&p){
 check(field(p.ticket.actor,0x1f0)==p.ticket.oldKit,"actor keeps exact original Kit");
 check(field(p.ticket.oldKit,0x10)==p.ticket.oldId&&field(p.ticket.oldKit,0x14)==p.ticket.oldTemplate,"Kit ID and class template retained");
 for(U slot=4;slot<=8;++slot){
  check(TravelerItemAt(p.ticket.actor,slot)==p.items[slot],"4..8 same object pointer");if(!p.items[slot])continue;check(field(p.items[slot],0x10)==p.ids[slot],"4..8 same native ID");
  check(field(p.items[slot],0x400)==31+slot&&field(p.items[slot],0x404)==700+slot,"4..8 modeled ammo and capability unchanged");
 }
 check(TravelerOtherSlotsMatch(p),"all non-target slots match captured identity");
}
static void original(const TravelerSwap&p){
 for(U slot=1;slot<=3;++slot){check(TravelerItemAt(p.ticket.actor,slot)==p.items[slot],"rollback restores exact original item or original empty slot");
  if(p.next[slot]&&p.next[slot]!=p.items[slot])check(!field(p.next[slot],0x1e4)&&field(p.next[slot],0x28)==p.auxiliary,"rollback staged item unowned and cached exactly once");
 }
 check(field(p.ticket.actor,0x1e0)==p.selected&&TravelerSelected(p.ticket.actor,p.items[p.selected]),"rollback restores original active selection");preserved(p);
}
static void success(const TravelerSwap&p,U winner){
 check(TravelerItemAt(p.ticket.actor,1)==p.next[1],"slot1 random candidate applied");
 check(TravelerItemAt(p.ticket.actor,winner)==p.next[winner],"drawn firearm applied to own slot");
 check(!TravelerItemAt(p.ticket.actor,5-winner),"other firearm slot empty");
 check(field(p.ticket.actor,0x1e0)==winner&&TravelerSelected(p.ticket.actor,p.next[winner]),"success forces drawn firearm selected and active");
 for(U slot=2;slot<=3;++slot)if(p.items[slot])check(uncarryBySlot[slot]>0,"every original firearm is cleared even same-instance draw");
 check(carryBySlot[winner]>0,"drawn firearm is carried after clearing");
 if(p.next[1]==p.items[1])check(!uncarryBySlot[1]&&!carryBySlot[1],"unchanged slot1 avoids uncarry/carry");
 if(p.selected>=4){check(nonTargetDeactivations==1,"current 4+ normally stowed exactly once");check(usePhase[p.items[p.selected]]==0,"use/reload phase intentionally interrupted not falsely preserved");}
 preserved(p);
}
int main(){
 failOp="";
 for(U initial=0;initial<=3;++initial)for(U selected=1;selected<=8;++selected){
  if((selected==2&&!(initial&1))||(selected==3&&!(initial&2)))continue;
  for(U winner:{2u,3u})for(bool sameGun:{false,true})for(bool sameOne:{false,true}){
   label="success init="+std::to_string(initial)+" selected="+std::to_string(selected)+" winner="+std::to_string(winner)+" same="+std::to_string(sameGun)+std::to_string(sameOne);
   auto p=setup(selected,initial,winner,sameGun,sameOne);check(TravelerApplySwap(p),"successful one-gun swap");success(p,winner);
  }
 }
 for(const char*op:{"carry","proxy","uncarry","select","deselect","detach","attach"})for(int nth=1;nth<=6;++nth)for(bool after:{false,true})for(U initial=0;initial<=3;++initial)for(U selected:{1u,2u,3u,4u,8u}){
  if((selected==2&&!(initial&1))||(selected==3&&!(initial&2)))continue;
  for(U winner:{2u,3u})for(bool same:{false,true}){
   failOp=op;failAt=nth;failAfter=after;
   label=failOp+" nth="+std::to_string(nth)+" after="+std::to_string(after)+" init="+std::to_string(initial)+" selected="+std::to_string(selected)+" winner="+std::to_string(winner)+" same="+std::to_string(same);
   auto p=setup(selected,initial,winner,same,same);bool ok=TravelerApplySwap(p);
   preserved(p);if(ok)success(p,winner);else {check(failureHit,"unexpected failure without injected native fault");original(p);check(CustomKitP349TravelerTrace.lastReason!=TravelerRollbackIncomplete,"single native fault should not be incomplete rollback");}
  }
 }
 failOp="";
 for(U initial=0;initial<=3;++initial)for(U selected:{1u,4u,8u})for(U winner:{2u,3u}){
  for(U n=1;n<=2;++n){
   label="policy invalidation";auto p=setup(selected,initial,winner,false,false);expireAfter=n;check(!TravelerApplySwap(p),"policy invalidation rejects transaction");original(p);
   label="identity invalidation";p=setup(selected,initial,winner,false,false);dieAfter=n;check(!TravelerApplySwap(p),"death or Kit identity loss rejects transaction");check(totalCarry==n,"identity loss stops later carry and rollback");preserved(p);
  }
 }
 // Regression: a failed best-effort rollback bridge must not poison an
 // otherwise fully restored inventory/selection after policy cancellation.
 for(bool after:{false,true}){failOp="select";failAt=1;failAfter=after;label="policy invalidation plus rollback bridge failure";
  auto p=setup(1,0,2,false,false);expireAfter=1;check(!TravelerApplySwap(p),"cancelled policy never reports applied");original(p);check(CustomKitP349TravelerTrace.lastReason!=TravelerRollbackIncomplete,"successful final restoration overrides best-effort bridge failure");
 }
 failOp="";
 for(U empty=1;empty<32;++empty)for(U winner:{2u,3u}){emptyOtherMask=empty<<4;label="sparse non-target inventory";auto p=setup(2,1,winner,false,false);check(TravelerApplySwap(p),"sparse non-target slots are valid");success(p,winner);}
 emptyOtherMask=0;
 for(const char*event:{"query","detach","attach","carry","uncarry","deselect","select"})for(U nth=1;nth<=5;++nth){
  lifeEvent=event;lifeAt=nth;label="life loss after "+lifeEvent+" nth="+std::to_string(nth);auto p=setup(4,3,2,false,false);bool ok=TravelerApplySwap(p);
  if(!identityLive){check(!ok,"identity invalidation never claims applied");check(postLifeCalls==0,"no further native operation after callback changed life or Kit");check(deadReads==0,"no stale object reads after identity loss");}else check(ok,"unreached identity event keeps normal success");
  arming=false;preserved(p);
 }
 lifeEvent="";
 label="repeated native carry failure";auto p=setup(3,3,2,false,false);alwaysFailCarry=true;
 check(!TravelerApplySwap(p),"continuous native failure cannot claim success");check(CustomKitP349TravelerTrace.lastReason==TravelerRollbackIncomplete,"continuous native failure remains explicit reason43");
 check(!TravelerItemAt(p.ticket.actor,1)||!TravelerItemAt(p.ticket.actor,2)||!TravelerItemAt(p.ticket.actor,3),"continuous native failure may leave target slot empty, honest limitation");preserved(p);
 std::printf("PASS %u assertions across %u scenarios: production swap/rollback, audited native doubles, not gameplay.\n",assertions,scenarios);
}
