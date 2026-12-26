static TravelerSwap fresh(U selected,U winner){
 failOp="";failAt=seenOp=0;failAfter=false;lifeEvent="";captureDenied=0;maintainReentry=insideMaintainReentry=forceInactive=false;
 equipment_lifecycle={};generic_holster={};EquipmentLifecycleDebug={};EquipmentCommitDebug={};EquipmentSwitchDebug={};CustomKitP349TravelerTrace={};
 genericClears=genericBegins=genericCancels=maintainReentries=nativeSwitches=0;replaceIdentityAt=0;TravelerCommittedSequence=0;TravelerCommitting=false;
 std::memset(TravelerTickets,0,sizeof(TravelerTickets));localActor=(void*)0x10000;RuntimeConfig.equipmentLifecycle=1;holsterReady=true;
 auto p=setup(selected,3,winner,false,false);p.ticket.epoch=10;p.ticket.ticket=22;p.ticket.sequence=1;p.ticket.team=1;
 cell(p.ticket.actor+0x15c,0)=0x8e7ea0;cell(p.ticket.actor,0x14)=0x999;
 for(auto entry:slotOf){U item=entry.first;cell(item,0x184)=item+0xa00;cell(item+0xa00,0x120)=0;cell(item+0xa00,0)=0x8f4fb0;cell(item+0xa00,-4)=item;}
 check(EquipmentPrepare((void*)p.ticket.actor),"peripheral prepare binds local actor identity");
 readyPlan=p;return p;
}
static bool commit(const TravelerSwap& p){readyPlan=p;TravelerTickets[0]=p.ticket;return CommitTraveler(p.ticket.epoch,p.ticket.ticket);}
static void queuePending(const TravelerSwap& p,U slot){
 check(slot!=p.selected,"test pending must differ from selected item");
 check(EquipmentSwitchDefer((void*)(p.ticket.actor+0x15c),(void*)p.items[slot],slot,0),"ordinary switch enters real production deferred queue");
 check(equipment_lifecycle.target==(void*)p.items[slot]&&equipment_lifecycle.slot==slot,"requested pending identity and slot recorded");
}
static void unchangedInventory(const TravelerSwap& p){
 for(U slot=1;slot<=3;++slot)check(TravelerItemAt(p.ticket.actor,slot)==p.items[slot],"baseline transaction leaves original inventory intact");preserved(p);
}
int main(){
#if !FIXED
 for(U selected:std::vector<U>{2,3})for(U winner:std::vector<U>{2,3}){
  label="baseline kill held "+std::to_string(selected)+" draw "+std::to_string(winner);auto p=fresh(selected,winner);
  check(!commit(p),"old production commit fails when first selection is deferred");original(p);
  check(equipment_lifecycle.target==(void*)p.items[1]&&equipment_lifecycle.slot==1,"failed old commit leaves slot1 pending");
  check(CustomKitP349TravelerTrace.applied==0&&CustomKitP349TravelerTrace.failed==1,"old commit reports failure, not a swap");
  EquipmentMaintain(0);unchangedInventory(p);
  check(TravelerSelected(p.ticket.actor,p.items[1])&&field(p.ticket.actor,0x1e0)==1,"old queued holster later switches only to slot1");
  check(EquipmentLifecycleDebug.commits==1,"old queue really replayed through production Maintain");
 }
 std::printf("PASS baseline reproduction: %u assertions across %u cases; main/sidearm trigger fails, rollback retains inventory, Maintain selects only slot1.\n",assertions,scenarios);
#else
 for(U selected:std::vector<U>{2,3})for(U winner:std::vector<U>{2,3})for(bool reentry:{false,true}){
  label="fixed normal and maintain reentry";auto p=fresh(selected,winner);maintainReentry=reentry;
  check(commit(p),"fixed full production commit applies one firearm");success(p,winner);
  check(!equipment_synchronous_selection,"commit lexical scope is fully released");
  check(!equipment_lifecycle.target&&!equipment_lifecycle.holster.weapon&&!generic_holster.stage,"successful commit clears pending presentation");
  check(equipment_lifecycle.replaying==0,"synchronous transaction never uses replaying");
  if(reentry)check(maintainReentries>0&&EquipmentCommitDebug.attempts==0,"reentrant maintain does not consume a transaction selection");
  maintainReentry=false;U before=field(p.ticket.actor,0x1e0);
  nativeSelect((void*)(p.ticket.actor+0x154),(void*)p.next[1],0);
  check(field(p.ticket.actor,0x1e0)==before&&equipment_lifecycle.target==(void*)p.next[1],"normal manual switch after scope still defers");
  EquipmentMaintain(0);check(TravelerSelected(p.ticket.actor,p.next[1]),"normal manual pending selection still completes");preserved(p);
 }
 for(U pending=2;pending<=8;++pending)for(U winner:std::vector<U>{2,3}){
  label="success supersedes preexisting pending slot "+std::to_string(pending);auto p=fresh(pending==2?3:2,winner);queuePending(p,pending);
  maintainReentry=true;check(commit(p),"successful commit survives preexisting pending and reentrant Maintain");success(p,winner);
  check(!equipment_lifecycle.target&&!equipment_lifecycle.targetOwner.proxy&&!equipment_lifecycle.holster.weapon&&!generic_holster.stage,"success clears prior target owner and generic phase");
  check(EquipmentCommitDebug.attempts==0,"old pending is not replayed during transaction");
  maintainReentry=false;EquipmentMaintain(0);check(TravelerSelected(p.ticket.actor,p.next[winner]),"later Maintain cannot resurrect old pending");
 }
 for(U pending=2;pending<=8;++pending)for(U winner:std::vector<U>{2,3}){
  label="failed swap preserves preexisting pending slot "+std::to_string(pending);auto p=fresh(pending==2?3:2,winner);queuePending(p,pending);
  void* oldProxy=equipment_lifecycle.targetOwner.proxy;unsigned clears=genericClears;
  failOp="carry";failAt=1;maintainReentry=true;
  check(!commit(p)&&failureHit,"injected native carry rejection causes real transaction rollback");original(p);
  check(equipment_lifecycle.target==(void*)p.items[pending]&&equipment_lifecycle.slot==pending&&equipment_lifecycle.targetOwner.proxy==oldProxy,"rollback preserves exact previous pending identity");
  check(generic_holster.stage&&genericClears==clears,"rollback does not erase preexisting holster presentation");
  check(!equipment_synchronous_selection&&EquipmentCommitDebug.attempts==0,"failed transaction releases scope without reentrant replay");
  maintainReentry=false;EquipmentMaintain(0);
  check(TravelerSelected(p.ticket.actor,p.items[pending]),"preexisting manual switch remains functional after rollback");preserved(p);
 }
 for(U selected:std::vector<U>{2,3}){
  label="native select rejected";auto p=fresh(selected,5-selected);failOp="select";failAt=1;
  check(!commit(p)&&failureHit,"native selection rejection is not mistaken for forced success");original(p);
  check(!equipment_synchronous_selection&&!equipment_lifecycle.target,"native refusal leaks no transaction pending");
  label="native selector reports inactive";p=fresh(selected,5-selected);forceInactive=true;
  check(!commit(p),"matching current pointer with inactive item is never treated as success");
  check(CustomKitP349TravelerTrace.applied==0&&CustomKitP349TravelerTrace.failed==1,"inactive boundary has honest failed commit outcome");preserved(p);
 }
 for(U winner:std::vector<U>{2,3})for(int nth=1;nth<=4;++nth){
  label="native selector fault at call "+std::to_string(nth);auto p=fresh(2,winner);queuePending(p,4);
  failOp="select";failAt=nth;bool ok=commit(p);
  if(failureHit){check(!ok,"injected native selector no-op cannot report applied");original(p);
   check(equipment_lifecycle.target==(void*)p.items[4]&&generic_holster.stage,"selection rollback preserves original pending");}
  else{check(ok,"unreached selector fault keeps transaction success");success(p,winner);}
  check(!equipment_synchronous_selection,"selection refusal never leaks retained lexical scope");
 }
 for(U at:std::vector<U>{1,2}){
  label="actor identity changes inside native selection "+std::to_string(at);auto p=fresh(2,3);queuePending(p,4);
  void* priorTarget=equipment_lifecycle.target;void* priorProxy=equipment_lifecycle.targetOwner.proxy;replaceIdentityAt=at;
  check(!commit(p),"identity loss during native callback cannot claim success");
  check(!identityLive&&postLifeCalls==0&&deadReads==0,"identity loss stops further stale native operations and object reads");
  check(equipment_lifecycle.target==priorTarget&&equipment_lifecycle.targetOwner.proxy==priorProxy,"failed identity-changed commit does not clear pending by reused actor address");
  check(!equipment_synchronous_selection,"identity-changing callback still releases lexical scope");arming=false;preserved(p);
 }
 label="scope capture denial";{
  auto p=fresh(2,3);queuePending(p,4);void* target=equipment_lifecycle.target;U calls=selectionCalls;
  captureDenied=(void*)p.ticket.actor;check(!commit(p),"failed retained actor capture rejects commit");
  check(selectionCalls==calls,"failed scope capture never starts native transaction");
  check(CustomKitP349TravelerTrace.lastReason==TravelerSelectionUnavailable,"capture failure records selection unavailable");
  check(equipment_lifecycle.target==target&&!equipment_synchronous_selection,"capture failure preserves existing pending and releases stack");original(p);
 }
 label="nested scopes and lifecycle epoch reset";{
  auto p=fresh(2,3);void* actor=(void*)p.ticket.actor;void* other=(void*)0x70000;cell((U)other,0x10)=999;
  {
   EquipmentSynchronousSelection outer(actor);check(outer.live(actor)&&EquipmentSelectingSynchronously(actor),"outer retains actor identity");
   auto* outerPointer=equipment_synchronous_selection;
   {EquipmentSynchronousSelection inner(other);check(EquipmentSelectingSynchronously(actor)&&EquipmentSelectingSynchronously(other),"nested other actor scope does not hide outer actor");
    {EquipmentSynchronousSelection same(actor);check(EquipmentSelectingSynchronously(actor),"nested same actor scope remains synchronous");}
    check(EquipmentSelectingSynchronously(other),"inner still owns identity after nested return");}
   check(equipment_synchronous_selection==outerPointer&&!EquipmentSelectingSynchronously(other),"inner scope restores exact previous stack");
   ++equipment_lifecycle.epoch;equipment_lifecycle.replaying=0;
   check(EquipmentSelectingSynchronously(actor),"same identity lexical scope survives lifecycle epoch change");
   check(!EquipmentSwitchDefer((void*)(p.ticket.actor+0x15c),(void*)p.items[1],1,0),"same actor selection remains synchronous after lifecycle epoch reset");
   check(!equipment_lifecycle.target,"synchronous selection never creates deferred pending");
  }
  check(!equipment_synchronous_selection&&!EquipmentSelectingSynchronously(actor),"outer scope exits without leaked exception");
  queuePending(p,4);EquipmentMaintain(0);check(TravelerSelected(p.ticket.actor,p.items[4]),"manual delay resumes after nested scopes and epoch change");
 }
 for(bool replaceProxy:{false,true}){
  label=replaceProxy?"same address and ID reused with new proxy":"same address reused with new actor ID";
  auto p=fresh(2,3);void* actor=(void*)p.ticket.actor;U proxy=field(p.ticket.actor,0x7c);U refs=field(proxy,0);
  {
   EquipmentSynchronousSelection scope(actor);check(field(proxy,0)==refs+1,"scope retains actual native proxy reference");
   if(replaceProxy){U nextProxy=proxy+0x400;cell(proxy,4)=0;cell(p.ticket.actor,0x7c)=nextProxy;cell(nextProxy,0)=1;cell(nextProxy,4)=p.ticket.actor;}
   else ++cell(p.ticket.actor,0x10);
   check(!scope.live(actor)&&!EquipmentSelectingSynchronously(actor),"reused address does not inherit old synchronous identity");
   queuePending(p,4);
   EquipmentMaintain(0);check(TravelerSelected(p.ticket.actor,p.items[4]),"maintain is not suppressed for replacement identity");
  }
  check(!equipment_synchronous_selection,"invalidated identity scope still unlinks safely");
  check(field(proxy,0)==(replaceProxy?1:refs),"scope releases retained proxy without a leak after identity replacement");
 }
 label="scope for a different actor";{
  auto p=fresh(2,3);void* other=(void*)0x70000;cell((U)other,0x10)=999;
  {EquipmentSynchronousSelection scope(other);check(!EquipmentSelectingSynchronously((void*)p.ticket.actor),"nonmatching actor is outside scope");queuePending(p,4);}
  EquipmentMaintain(0);check(TravelerSelected(p.ticket.actor,p.items[4]),"unrelated actor scope cannot bypass local player holster");
 }
 std::printf("PASS fixed integration: %u assertions across %u cases; real Commit/Select/Defer/Maintain/scope and rollback, explicit native doubles only.\n",assertions,scenarios);
#endif
 return 0;
}
