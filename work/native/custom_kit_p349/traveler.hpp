// Traveler changes only carried engine itemIndex 1/2/3 in the existing Kit.
// Only the deferred Python Timer callback consumes a verified kill ticket.
// Slot 1 is randomized; slots 2+3 share one draw and exactly one stays occupied.
// Spawn/enable never enter this path. Native carry preserves all other instances.
#include "traveler_log.hpp"
#include "selection_history.hpp"
static SelectionHistory::Book<1,28> TravelerHistory={};
static U TravelerSelectedTargets[4]={};
struct TravelerTicket {
 U ticket,epoch,generation,player,actor,actorId,actorTemplate,team,policy,sequence;
 U oldKit,oldId,oldTemplate,oldHead,playerKey,historyRevision;
};
struct TravelerStats {U magic,version,events,queued,commits,applied,cancelled,noPool,failed,lastReason,lastActor,lastKit,lastClass,randomState,captureRejected,lastCaptureReason,selectionReason,playerContext,ownerMatched,primarySelected,primaryActive,retiredOutgoing,retireFailed;};
static_assert(sizeof(TravelerStats)==92,"Traveler private diagnostic v4");
extern "C" __declspec(dllexport) TravelerStats CustomKitP349TravelerTrace={0x31565254,4};
// Stable scalar diagnostics for the Python log. Never expose a game pointer to
// user scripts. A rejected trigger must remain visible after the next callback.
enum TravelerReason {TravelerOkay=0,TravelerQueueFull=2,TravelerIncomingMismatch=3,TravelerChoiceChanged=4,TravelerPolicyChanged=5,TravelerStaleTicket=6,TravelerNoLoadout=7,TravelerReceiveFailed=8,
 TravelerContextUnavailable=10,TravelerWrongTeam=11,TravelerWrongActor=12,TravelerNotAlive=13,TravelerNotHuman=14,TravelerInVehicle=15,TravelerReceiving=16,TravelerMissingKit=17,TravelerMissingGeneration=18,
 TravelerDirectoryBusy=20,TravelerNoPrimary=21,TravelerNoSecondary=22,TravelerNoRoot=23,
 TravelerPlayerUnavailable=24,TravelerPlayerNotBound=25,TravelerPrimaryNotSelected=26,TravelerPrimaryNotActive=27,TravelerKitNotAttached=28,TravelerWeaponOwnerMismatch=29,TravelerRetirementUnavailable=30,
 TravelerSharedAmmo=40,TravelerCarryUnsupported=41,TravelerSelectionUnavailable=42,TravelerRollbackIncomplete=43,TravelerInventoryUnsupported=44};
static TravelerTicket TravelerTickets[16]={};
static U TravelerNextTicket=0,TravelerKills=0,TravelerSequence=0,TravelerCommittedSequence=0;
static bool TravelerCommitting=false;
static TravelerTicket TravelerActive={};
static Choice TravelerChoices[4]={};
static U TravelerRoot=0,TravelerClass=0,TravelerIncoming=0,TravelerItems[4]={};
static TravelerLogSnapshot TravelerLastLog={};
static bool TravelerLogArmed=false;
// Copy only objects known live at this call site. Historical addresses remain
// scalar evidence with observed=0; diagnostic code must not revive them.
static TravelerLogObject TravelerObserve(U object){
 TravelerLogObject value={};if(!object)return value;
 value.address=object;value.id=field(object,0x10);value.temp=field(object,0x14);value.parent=field(object,0x28);value.flags=field(object,4);value.exiting=*(B*)(object+0x13d);value.observed=1;return value;
}
static TravelerLogObject TravelerObserveAux(U kit){
 TravelerLogObject value={};U auxiliary=field(kit,0x184);value.address=auxiliary;
 U child=field(kit,0x30);for(U n=0;child&&n<1024;++n){
  if(child==auxiliary&&field(child,0x28)==kit)return TravelerObserve(child);
  child=field(child,0x2c);
 }return value;
}
static void TravelerLogPhase(const char* phase,U result,U reason){
 TravelerLastLog.result=result;TravelerLastLog.reason=reason;
 TravelerLogWrite(TravelerLogArmed,phase,TravelerLastLog);
 // Later stages must not present old observations as fresh object reads.
 TravelerLastLog.actor.observed=TravelerLastLog.oldKit.observed=TravelerLastLog.incoming.observed=TravelerLastLog.oldAux.observed=TravelerLastLog.newAux.observed=0;
}
// EXE:X490/E315, B420 STATIC: receive's first argument is Player*, not a bool.
// Player virtual+50 (5049C0) reads its key; carry+18 (5965B0) stores that key
// into Kit+15C. Passing null skips this native association and child setup.
static bool TravelerPlayerKey(U player,U* key){
 if(!player||field(player,0)!=0x8ac530||field(0x8ac530,0x50)!=0x5049c0)return false;
 typedef U (__thiscall* Get)(U);*key=((Get)0x5049c0)(player);return (int)*key>=0;
}
static void ResetTravelerTickets(){TravelerHistory.clear();fillBytes(TravelerTickets,0,sizeof(TravelerTickets));TravelerKills=TravelerSequence=TravelerCommittedSequence=0;TravelerLogArmed=false;fillBytes(&TravelerLastLog,0,sizeof(TravelerLastLog));}
static bool TravelerEnabled(U epoch){return CustomKitP349Enabled&&CustomKitP349ExternalTrace.ready&&ProgressionConfiguredEnabled&&ProgressionRuleKind!=0&&ProgressionHudHeader&&Progression.epoch==epoch&&Progression.mode!=ProgressionDisabled&&!(ProgressionRuleErrors&2)&&UnlockPolicyReady();}
static bool TravelerCapture(U team,TravelerTicket* ticket,U* reason=0){
 if(reason)*reason=TravelerOkay;
 U actualTeam=0,position=0,actor=0;
 U failure=TravelerOkay;
 if(!localContext(&actualTeam,&position,&actor))failure=TravelerContextUnavailable;
 else if(actualTeam!=team)failure=TravelerWrongTeam;
 else if(!actor||field(actor,0)!=0x8e80f8)failure=TravelerWrongActor;
 else if(!LocalInfantryAccess::aliveAndControlled((void*)actor))failure=TravelerNotAlive;
 U player=failure?0:currentPlayer();
 if(!failure){if(!player||*(B*)(player+0xd4))failure=TravelerNotHuman;else if(field(actor,0x28))failure=TravelerInVehicle;else if(field(actor,0x1f4))failure=TravelerReceiving;}
 if(!failure){typedef U (__thiscall* Get)(U);U control=actor+0x154;U owner=((Get)field(field(control,0),0x10))(control);if(owner!=player)failure=TravelerPlayerUnavailable;}
 U kit=failure?0:field(actor,0x1f0);if(!failure&&(!kit||field(kit,0)!=0x8e5fb0||!field(kit,0x170)))failure=TravelerMissingKit;
 U playerKey=0;if(!failure&&!TravelerPlayerKey(player,&playerKey))failure=TravelerPlayerUnavailable;
 if(failure){if(reason)*reason=failure;return false;}
 ticket->generation=CustomKitP349ExternalTrace.generation;ticket->player=player;ticket->actor=actor;ticket->actorId=field(actor,0x10);ticket->actorTemplate=field(actor,0x14);ticket->team=team;
 ticket->oldKit=kit;ticket->oldId=field(kit,0x10);ticket->oldTemplate=field(kit,0x14);ticket->oldHead=field(kit,0x170);ticket->playerKey=playerKey;ticket->historyRevision=TravelerHistory.revision;
 if(!ticket->generation){if(reason)*reason=TravelerMissingGeneration;return false;}return true;
}
static bool TravelerSameLife(const TravelerTicket& a,const TravelerTicket& b){return a.generation==b.generation&&a.player==b.player&&a.playerKey==b.playerKey&&a.actor==b.actor&&a.actorId==b.actorId&&a.actorTemplate==b.actorTemplate&&a.team==b.team;}
static bool TravelerSameKit(const TravelerTicket& a,const TravelerTicket& b){return a.oldKit==b.oldKit&&a.oldId==b.oldId&&a.oldTemplate==b.oldTemplate&&a.oldHead==b.oldHead;}
// Kept for the installed shared hook ABI. Traveler no longer drops a Kit.
extern "C" __declspec(dllexport) U __cdecl CustomKitP349SuppressTravelerDrop(U,U){return 0;}
// A queued request contains no weapon admission. Bind the loaded static-rule
// batch here; choose against the latest progression levels at commit time.
// The current Kit and each candidate use the normal per-read admission ticket.
static bool TravelerLive(const TravelerTicket& ticket){TravelerTicket now={};return TravelerEnabled(ticket.epoch)&&ticket.policy==UnlockPolicyEpoch&&TravelerCapture(ticket.team,&now)&&TravelerSameLife(ticket,now)&&TravelerSameKit(ticket,now);}
static U TravelerRandom(){U s=CustomKitP349TravelerTrace.randomState;if(!s)s=(U)__rdtsc()^CustomKitP349ExternalTrace.generation^0x8f6a2c31u;if(!s)s=1;s^=s<<13;s^=s>>17;s^=s<<5;CustomKitP349TravelerTrace.randomState=s;return s;}
static bool TravelerRandomIndex(U count,U* index){if(!count)return false;U threshold=(0u-count)%count;for(U n=0;n<16;n++){U r=TravelerRandom();if(r>=threshold){*index=r%count;return true;}}return false;}
static bool TravelerRowChoice(const DirectoryRow& row,U team,U position,U slot,Choice* choice,U* target,U* link){
 if(row.slot!=slot||row.type!=*(U*)0x91c250||(row.status!=0&&row.status!=2)||row.level>64||!poolAllows(row.team,row.kit,team,position))return false;
 choice->team=row.team;choice->position=row.kit;choice->slot=slot;choice->level=row.level;nameCopy(choice->name,row.name);
 return resolveChoice(choice,team,position,target,link);
}
static bool TravelerSelectWeapon(U team,U position,U firstSlot,U lastSlot,Choice* selected,U previous,U* selectedTarget){
 U rows=CustomKitP349DirectoryTrace.count;if(!rows||rows>0xffffffffu/sizeof(U))return false;
 U* targets=(U*)kitReallocate(0,rows*sizeof(U));if(!targets)return false;
 U count=0,eligible=0;bool okay=true;Choice fallback={};U fallbackTarget=0;
 for(U i=0;i<rows;i++){
  const DirectoryRow& row=CustomKitP349DirectoryTrace.rows[i];if(row.slot<firstSlot||row.slot>lastSlot)continue;
  Choice choice={};U target=0,link=0;if(!TravelerRowChoice(row,team,position,row.slot,&choice,&target,&link))continue;
  // Resolve each row only once; scalar template IDs deduplicate eligible source
  // Kits/levels without repeating expensive native admission for every pair.
  bool duplicate=false;for(U j=0;j<count;j++)if(targets[j]==target){duplicate=true;break;}
  if(duplicate)continue;targets[count++]=target;
  // Slots 2+3 share ONE reservoir, not a 50/50 category split.
  if(target==previous){fallback=choice;fallbackTarget=target;continue;}
  U index=0;if(!TravelerRandomIndex(++eligible,&index)){okay=false;break;}if(!index){*selected=choice;*selectedTarget=target;}
 }
 kitFree(targets);if(okay&&!eligible&&fallbackTarget){*selected=fallback;*selectedTarget=fallbackTarget;}return okay&&count!=0;
}
static bool TravelerSelectLoadout(const TravelerTicket& ticket){
 CustomKitP349TravelerTrace.selectionReason=TravelerOkay;
 if(DirectoryBusy||DirectoryBorrowDepth||DirectoryResetPending){CustomKitP349TravelerTrace.selectionReason=TravelerDirectoryBusy;return false;}
 if(CustomKitP349DirectoryTrace.generation!=CustomKitP349ExternalTrace.generation)CustomKitP349CollectDirectory();
 DirectoryReadBorrow borrow;if(!borrow.live()||!TravelerLive(ticket))return false;
 // UI slots 1/2/3 are engine itemIndex 1/2/3, not zero-based 0/1/2.
 // Keep the actual carried Kit template, including a picked-up Kit. A spawn
 // menu selection is not evidence of the class currently worn by this actor.
 U chosen=0,count=0;
 for(U p=0;p<7;p++)if(checkedKit(ticket.team,p)==ticket.oldTemplate){chosen=p;++count;}
 if(count!=1){CustomKitP349TravelerTrace.selectionReason=TravelerNoRoot;return false;}
 U group=((ticket.team-1)*7+chosen)*2;
 U previous1=TravelerHistory.previous(ticket.generation,ticket.player,ticket.playerKey,group);
 U previous23=TravelerHistory.previous(ticket.generation,ticket.player,ticket.playerKey,group+1);
 Choice selected[4]={},firearm={};U targets[4]={},firearmTarget=0;
 if(!TravelerSelectWeapon(ticket.team,chosen,1,1,&selected[1],previous1,&targets[1])||!TravelerSelectWeapon(ticket.team,chosen,2,3,&firearm,previous23,&firearmTarget)){
  CustomKitP349TravelerTrace.selectionReason=TravelerNoLoadout;return false;
 }
 if(firearm.slot!=2&&firearm.slot!=3)return false;selected[firearm.slot]=firearm;targets[firearm.slot]=firearmTarget;
 if(!borrow.live()||!TravelerLive(ticket))return false;
 CustomKitP349TravelerTrace.selectionReason=TravelerOkay;TravelerClass=chosen;TravelerRoot=ticket.oldTemplate;copyBytes(TravelerChoices,selected,sizeof(selected));copyBytes(TravelerSelectedTargets,targets,sizeof(targets));return true;
}
static bool TravelerPublish(U epoch,U sequence,U team,U kills,bool trigger,U* ticket){
 *ticket=0;if(!TravelerEnabled(epoch)||TravelerCommitting||!sequence)return false;
 TravelerTicket captured={};U captureReason=0;if(trigger&&!TravelerCapture(team,&captured,&captureReason)){trigger=false;++CustomKitP349TravelerTrace.captureRejected;CustomKitP349TravelerTrace.lastCaptureReason=captureReason;CustomKitP349TravelerTrace.lastReason=captureReason;}
 if(!BeginProgressionWrite())return false;
 bool ok=TravelerEnabled(epoch)&&sequence==TravelerSequence+1&&kills==TravelerKills+1;
 if(ok){
  TravelerSequence=sequence;TravelerKills=kills;Progression.mode=ProgressionReady;++CustomKitP349TravelerTrace.events;
  if(trigger){
   for(U i=0;i<16;i++)if(!TravelerTickets[i].ticket){
    ++TravelerNextTicket;if(!TravelerNextTicket||TravelerNextTicket>0x7fffffffu)TravelerNextTicket=1;
    captured.ticket=TravelerNextTicket;captured.epoch=epoch;captured.policy=UnlockPolicyEpoch;captured.sequence=sequence;TravelerTickets[i]=captured;*ticket=captured.ticket;++CustomKitP349TravelerTrace.queued;CustomKitP349TravelerTrace.lastReason=TravelerOkay;break;
   }
   if(!*ticket){++CustomKitP349TravelerTrace.cancelled;CustomKitP349TravelerTrace.lastReason=2;}
  }
 }
 EndProgressionWrite();return ok;
}
// The receive hook remains shared with spawn customization. Traveler no longer
// enters it: replacing a complete Kit also reset non-target equipment/charge.
static bool prepareTravelerReceive(U,U,U,U){return false;}
static U TravelerReceivePlayer(U,U,U,U firstPlayer){return firstPlayer;}
static bool TravelerInventoryMatches(U actor,U slot,U wanted){
 U begin=field(actor,0x1fc),end=field(actor,0x200);return begin&&end>=begin&&(end-begin)%4==0&&slot<(end-begin)/4&&field(begin,slot*4)==wanted;
}
struct TravelerSwap {TravelerTicket ticket;U auxiliary,policy,count,selected,items[64],ids[64],next[4],nextIds[4];};
static U TravelerItemAt(U actor,U slot){U begin=field(actor,0x1fc),end=field(actor,0x200);return begin&&end>=begin&&!((end-begin)&3)&&slot<(end-begin)/4?field(begin,slot*4):0;}
static U TravelerCarryInterface(U item,U slot){
 if(!item||(field(item,4)&0x20)||*(B*)(item+0x13d))return 0;
 typedef U (__thiscall* Query)(U,U);typedef U (__thiscall* Get)(U);
 U iface=((Query)field(field(item,0),0xc))(item,*(U*)0x91c194);
 // These are the stock Weapon methods audited in 5E1EC0/5E1F80. The
 // interface owns Player proxy references; never write those fields ourselves.
 if(iface!=item+0x16c||field(field(iface,0),0x10)!=0x5e1ec0||field(field(iface,0),0x14)!=0x5e1f80||field(field(iface,0),0x30)!=0x5e07f0)return 0;
 return ((Get)0x5e07f0)(iface)==slot?iface:0;
}
// Resolve a shared source only against captured carried items, without ever
// dereferencing an arbitrary source pointer. 0xffffffff means absent/unmatched.
static void TravelerAmmoSourceSlot(const TravelerSwap& plan){
 TravelerLastLog.ammo.sourceSlot=0xffffffffu;U source=TravelerLastLog.ammo.source;
 if(source)for(U slot=0;slot<plan.count;++slot)if(plan.items[slot]&&plan.items[slot]+0x170==source){TravelerLastLog.ammo.sourceSlot=slot;break;}
}
static bool TravelerIndependentAmmo(U item,U phase=0,U slot=0){
 if(!item)return true;typedef U (__thiscall* Query)(U,U);
 U iface=((Query)field(field(item,0),0xc))(item,*(U*)0x91c3dc);if(!iface)return true;
 U ammo=field(iface,0x24);if(!ammo)return true;
 // Inspect only known layouts. ReplenishingAmmoComp (605EB0 -> 6230A0)
 // shares these base fields and the 621F90 link method, but is admitted only
 // for untouched carried slots 4..8, never as a 1..3 replacement/candidate.
 TravelerLogAmmo evidence={};evidence.phase=phase;evidence.slot=slot;evidence.item=item;evidence.itemId=field(item,0x10);evidence.itemTemplate=field(item,0x14);
 evidence.iface=iface;evidence.component=ammo;evidence.vtable=field(ammo,0);
 bool known=evidence.vtable==0x8f5420||(phase==1&&slot>=4&&slot<=8&&evidence.vtable==0x8f5798);
 if(!known)evidence.rejection=1;
 else{
  evidence.owner=field(ammo,-4);
  if(evidence.owner!=item)evidence.rejection=2;
  else{
   evidence.source=field(ammo,0x48);
   // Preserve fail-closed short circuit: no template reads after live sharing.
   if(evidence.source)evidence.rejection=3;
   else{
    evidence.temp=field(ammo,0x4c);
    if(!evidence.temp)evidence.rejection=4;
    else{evidence.linkedLength=field(evidence.temp,0x58);if(evidence.linkedLength)evidence.rejection=5;}
   }
  }
 }
 if(evidence.rejection)TravelerLastLog.ammo=evidence;
 return evidence.rejection==0;
}
static bool TravelerOwned(U item,U player){U owner=item?field(item,0x1e4):0;return owner&&field(owner,4)==player;}
static bool TravelerIdentityLive(const TravelerSwap& plan){
 TravelerTicket now={};return TravelerCapture(plan.ticket.team,&now)&&TravelerSameLife(plan.ticket,now)&&TravelerSameKit(plan.ticket,now)&&field(plan.ticket.oldKit,0x184)==plan.auxiliary&&field(plan.auxiliary,0x28)==plan.ticket.oldKit&&!*(B*)(plan.auxiliary+0x13d);
}
static bool TravelerSwapLive(const TravelerSwap& plan){return TravelerIdentityLive(plan)&&TravelerEnabled(plan.ticket.epoch)&&plan.ticket.policy==UnlockPolicyEpoch&&UnlockPolicyTicketCurrent(plan.policy);}
static bool TravelerStow(const TravelerSwap& plan,U item){
 if(!item)return true;if(!TravelerIdentityLive(plan)||field(item,0x1e4))return false;U parent=field(item,0x28);
 if(parent==plan.auxiliary)return true;
 if(parent&&parent!=plan.ticket.oldKit)return false;
 // 5962B7/59632A use the auxiliary CommonObject for non-admitted items.
 // Retaining these map-owned instances makes rollback and later reuse safe.
 typedef void (__thiscall* Move)(U,U);
 if(parent)((Move)0x71da00)(parent,item);
 if(!TravelerIdentityLive(plan)||field(item,0x28))return false;
 ((Move)0x71ed00)(plan.auxiliary,item);return TravelerIdentityLive(plan)&&field(item,0x28)==plan.auxiliary;
}
static bool TravelerCarry(const TravelerSwap& plan,U item,U slot){
 if(!TravelerIdentityLive(plan))return false;U iface=TravelerCarryInterface(item,slot);if(!iface||!TravelerIdentityLive(plan)||TravelerItemAt(plan.ticket.actor,slot))return false;
 U parent=field(item,0x28);if(parent&&parent!=plan.auxiliary&&parent!=plan.ticket.oldKit)return false;
 typedef void (__thiscall* Detach)(U,U);typedef void (__thiscall* Carry)(U,U,U);
 if(parent)((Detach)0x71da00)(parent,item);
 if(!TravelerIdentityLive(plan)||field(item,0x28))return false;
 ((Carry)0x5e1ec0)(iface,plan.ticket.player,plan.ticket.actor);
 return TravelerIdentityLive(plan)&&TravelerInventoryMatches(plan.ticket.actor,slot,item)&&TravelerOwned(item,plan.ticket.player);
}
static bool TravelerUncarry(const TravelerSwap& plan,U item,U slot){
 if(!TravelerIdentityLive(plan))return false;U iface=TravelerCarryInterface(item,slot);if(!iface||!TravelerIdentityLive(plan)||!TravelerInventoryMatches(plan.ticket.actor,slot,item)||!TravelerOwned(item,plan.ticket.player))return false;
 U parent=field(item,0x28);if(parent&&parent!=plan.ticket.actor)return false;
 // 5E1F80 -> 5AA750 removes just this inventory entry without destroying it.
 typedef void (__thiscall* Uncarry)(U,U,U);((Uncarry)0x5e1f80)(iface,plan.ticket.player,plan.ticket.actor);
 return TravelerIdentityLive(plan)&&!TravelerItemAt(plan.ticket.actor,slot)&&!field(item,0x28)&&!field(item,0x1e4)&&TravelerStow(plan,item);
}
static bool TravelerSelected(U actor,U item){
 if(!item)return false;typedef U (__thiscall* Current)(U,U);
 return ((Current)field(field(actor+0x154,0),0x74))(actor+0x154,0)==item&&*(B*)(item+0x1cc);
}
static bool TravelerSelect(const TravelerSwap& plan,U item){
 if(!item||!TravelerIdentityLive(plan))return false;typedef void (__thiscall* Select)(U,U,U);
 ((Select)0x5a9280)(plan.ticket.actor+0x154,item,0);return TravelerIdentityLive(plan)&&TravelerSelected(plan.ticket.actor,item);
}
static bool TravelerSelectSaved(const TravelerSwap& plan,bool original){
 if(!TravelerIdentityLive(plan))return false;U slot=original?plan.selected:(plan.next[2]?2:3);
 U wanted=original?plan.items[slot]:plan.next[slot];if(!wanted||!TravelerInventoryMatches(plan.ticket.actor,slot,wanted))return false;
 if(TravelerSelected(plan.ticket.actor,wanted))return true;
 // Same-slot native select may return early after deselect. Use any available
 // other target slot, not a fixed slot 2 which can legitimately be empty.
 if(field(plan.ticket.actor,0x1e0)==slot){
  U alternate=0;for(U s=1;s<=3;++s)if(s!=slot&&TravelerItemAt(plan.ticket.actor,s)){alternate=s;break;}
  if(alternate&&!TravelerSelect(plan,TravelerItemAt(plan.ticket.actor,alternate)))return false;
 }
 // With no alternate, this can only succeed if the old object remained active
 // (e.g. a loose-proxy failure cleared current pointers but not its active bit).
 return TravelerIdentityLive(plan)&&TravelerSelect(plan,wanted);
}
static bool TravelerOtherSlotsMatch(const TravelerSwap& plan){
 U begin=field(plan.ticket.actor,0x1fc),end=field(plan.ticket.actor,0x200);
 if(!begin||end-begin!=plan.count*4)return false;
 for(U slot=0;slot<plan.count;++slot)if(slot<1||slot>3){U item=field(begin,slot*4);if(item!=plan.items[slot]||(item&&field(item,0x10)!=plan.ids[slot]))return false;}
 return true;
}
static bool TravelerReleaseLoose(const TravelerSwap& plan,U slot){
 if(!TravelerIdentityLive(plan)||TravelerItemAt(plan.ticket.actor,slot))return false;
 U item=plan.next[slot];if(!item)return true;
 if(field(item,0x10)!=plan.nextIds[slot])return false;
 U owner=field(item,0x1e4);
 if(owner){
  if(!TravelerOwned(item,plan.ticket.player)||field(item,0x28))return false;
  U iface=TravelerCarryInterface(item,slot);if(!iface||!TravelerIdentityLive(plan))return false;
  // Also applies when next==original: re-carrying the same drawn gun can fail
  // after acquiring its proxy but before addItem. Never carry it twice.
  typedef void (__thiscall* Uncarry)(U,U,U);((Uncarry)0x5e1f80)(iface,plan.ticket.player,plan.ticket.actor);
 }
 return TravelerIdentityLive(plan)&&!TravelerItemAt(plan.ticket.actor,slot)&&!field(item,0x1e4)&&TravelerStow(plan,item);
}
static bool TravelerRestore(TravelerSwap& plan){
 // Roll back only the same live actor/Kit; a policy change cannot strand a
 // half-applied transaction. No new admission is granted during restoration.
 if(!TravelerIdentityLive(plan))return false;bool okay=true;
 // Park BEFORE clearing the last staged gun. Otherwise original slot 1 with
 // originally empty 2/3 has no alternate left to defeat same-slot early return.
 if(field(plan.ticket.actor,0x1e0)==plan.selected){
  for(U slot=1;slot<=3;++slot)if(slot!=plan.selected&&TravelerItemAt(plan.ticket.actor,slot)){
   // Best effort only: final restored inventory/selection decides success.
   TravelerSelect(plan,TravelerItemAt(plan.ticket.actor,slot));break;
  }
 }
 for(U slot=1;slot<=3;++slot){
  if(!TravelerIdentityLive(plan))return false;U current=TravelerItemAt(plan.ticket.actor,slot),old=plan.items[slot];
  if(old&&field(old,0x10)!=plan.ids[slot]){okay=false;continue;}
  if(current==old&&old){if(!TravelerOwned(old,plan.ticket.player))okay=false;continue;}
  if(current&&(current!=plan.next[slot]||field(current,0x10)!=plan.nextIds[slot]||!TravelerUncarry(plan,current,slot))){okay=false;continue;}
  // An originally empty slot still needs staged/proxy-only cleanup.
  if(!TravelerReleaseLoose(plan,slot)){okay=false;continue;}
  if(old&&!TravelerCarry(plan,old,slot))okay=false;
 }
 if(!TravelerIdentityLive(plan))return false;
 for(U slot=1;slot<=3;++slot)if(!TravelerInventoryMatches(plan.ticket.actor,slot,plan.items[slot]))okay=false;
 if(!TravelerOtherSlotsMatch(plan))okay=false;
 if(!TravelerSelectSaved(plan,true))okay=false;return okay;
}
static bool TravelerApplySwap(TravelerSwap& plan){
 if(!TravelerSwapLive(plan)||!TravelerOtherSlotsMatch(plan)||!plan.next[1]||bool(plan.next[2])==bool(plan.next[3]))return false;
 for(U slot=1;slot<=3;++slot)if(!TravelerInventoryMatches(plan.ticket.actor,slot,plan.items[slot])||(plan.items[slot]&&field(plan.items[slot],0x10)!=plan.ids[slot])||(plan.next[slot]&&field(plan.next[slot],0x10)!=plan.nextIds[slot]))return false;
 // All candidates are ready before ANY player-visible selection or mutation.
 U alternate=plan.selected==1?(plan.items[2]?2:(plan.items[3]?3:(plan.next[2]?2:3))):1;
 bool okay=true;
 // Both guns can originally be empty. Stage the already prepared draw only as
 // a native selection bridge; rollback restores that original empty slot too.
 if(!TravelerItemAt(plan.ticket.actor,alternate))okay=TravelerSwapLive(plan)&&TravelerCarry(plan,plan.next[alternate],alternate);
 if(okay)okay=TravelerSwapLive(plan)&&TravelerSelect(plan,TravelerItemAt(plan.ticket.actor,alternate));
 if(okay)okay=TravelerSwapLive(plan);
 if(okay){typedef void (__thiscall* Deselect)(U,U);((Deselect)0x5a8e50)(plan.ticket.actor+0x15c,alternate);okay=TravelerSwapLive(plan);}
 // Clear BOTH gun slots before installing the single draw, even if it is the
 // same object/template. Slot 1 retains its instance only on an identical draw.
 for(U slot=1;okay&&slot<=3;++slot)if(slot!=1||plan.next[1]!=plan.items[1]){
  U current=TravelerItemAt(plan.ticket.actor,slot);
  if(current){U id=current==plan.items[slot]?plan.ids[slot]:(current==plan.next[slot]?plan.nextIds[slot]:0);
   okay=TravelerSwapLive(plan)&&id&&field(current,0x10)==id&&TravelerUncarry(plan,current,slot);
  }
  if(okay)okay=TravelerSwapLive(plan);
 }
 for(U slot=1;okay&&slot<=3;++slot)if(plan.next[slot]&&(slot!=1||plan.next[1]!=plan.items[1])){
  okay=TravelerSwapLive(plan)&&field(plan.next[slot],0x10)==plan.nextIds[slot]&&TravelerCarry(plan,plan.next[slot],slot);
  if(okay)okay=TravelerSwapLive(plan);
 }
 for(U slot=1;okay&&slot<=3;++slot)okay=TravelerInventoryMatches(plan.ticket.actor,slot,plan.next[slot]);
 if(okay)okay=TravelerOtherSlotsMatch(plan)&&TravelerSelectSaved(plan,false)&&TravelerSwapLive(plan);
 if(!okay){bool restored=TravelerRestore(plan);CustomKitP349TravelerTrace.lastReason=restored?TravelerReceiveFailed:TravelerRollbackIncomplete;}
 return okay;
}
static bool TravelerPrepareSwap(const TravelerTicket& ticket,TravelerSwap& plan){
 plan.ticket=ticket;plan.policy=UnlockPolicyTicket();CustomKitP349TravelerTrace.lastReason=TravelerInventoryUnsupported;
 TravelerLogObject aux=TravelerObserveAux(ticket.oldKit);if(!aux.observed||aux.exiting)return false;plan.auxiliary=aux.address;
 if(field(field(plan.auxiliary,0),0xf0)!=0x71ed00||field(field(plan.auxiliary,0),0xf4)!=0x71da00)return false;
 U begin=field(ticket.actor,0x1fc),end=field(ticket.actor,0x200);
 if(!begin||end<begin||((end-begin)&3)||(end-begin)/4>64||(end-begin)/4<4)return false;plan.count=(end-begin)/4;
 CustomKitP349TravelerTrace.lastReason=TravelerSelectionUnavailable;
 plan.selected=field(ticket.actor,0x1e0);if(!plan.selected||plan.selected>=plan.count||plan.selected>8)return false;
 for(U slot=0;slot<plan.count;++slot){U item=field(begin,slot*4);plan.items[slot]=item;plan.ids[slot]=item?field(item,0x10):0;}
 for(U slot=0;slot<plan.count;++slot)if(!TravelerIndependentAmmo(plan.items[slot],1,slot)){TravelerAmmoSourceSlot(plan);CustomKitP349TravelerTrace.lastReason=TravelerSharedAmmo;return false;}
 for(U slot=1;slot<=3;++slot)if((slot==1||plan.items[slot])&&(!TravelerCarryInterface(plan.items[slot],slot)||!TravelerOwned(plan.items[slot],ticket.player))){CustomKitP349TravelerTrace.lastReason=TravelerCarryUnsupported;return false;}
 if(!TravelerSelected(ticket.actor,plan.items[plan.selected]))return false;
 CustomKitP349TravelerTrace.lastReason=TravelerChoiceChanged;
 DirectoryReadBorrow borrow;if(!borrow.live()||!TravelerSwapLive(plan))return false;
 if(!TravelerChoices[1].name[0]||bool(TravelerChoices[2].name[0])==bool(TravelerChoices[3].name[0]))return false;
 ActiveUnlockPolicyTicket=plan.policy;bool complete=true;
 for(U slot=1;slot<=3;++slot){
  if(!TravelerChoices[slot].name[0])continue;
  U target=0,link=0;if(!resolveChoice(&TravelerChoices[slot],ticket.team,TravelerClass,&target,&link)){complete=false;break;}
  if(!borrow.live()||!TravelerSwapLive(plan)){CustomKitP349TravelerTrace.lastReason=TravelerPolicyChanged;complete=false;break;}
  U origin=defaultLink(ticket.oldTemplate,slot);if(origin)link=origin;
  if(!borrow.live()||!TravelerSwapLive(plan)){CustomKitP349TravelerTrace.lastReason=TravelerPolicyChanged;complete=false;break;}
  U item=makeExtra(ticket.oldKit,ticket.oldTemplate,target,link,3);
  // Object creation can reenter callbacks. Never read/stow against a replaced
  // life/Kit. A policy-only change still allows safely stowing this uncarried
  // candidate under the SAME Kit, then rejecting admission without carrying it.
  if(!TravelerIdentityLive(plan)){CustomKitP349TravelerTrace.lastReason=TravelerPolicyChanged;complete=false;break;}
  plan.next[slot]=item;plan.nextIds[slot]=item?field(item,0x10):0;
  // Cache every uncarried staged object under aux even when later admission
  // fails. A failed preparation must not add duplicate main-Kit carry slots.
  if(item&&item!=plan.items[slot]&&!TravelerStow(plan,item)){complete=false;break;}
  if(!borrow.live()||!TravelerSwapLive(plan)){CustomKitP349TravelerTrace.lastReason=TravelerPolicyChanged;complete=false;break;}
  if(!item){complete=false;break;}
  if(!TravelerCarryInterface(item,slot)){CustomKitP349TravelerTrace.lastReason=TravelerCarryUnsupported;complete=false;break;}
  if(!TravelerIndependentAmmo(item,2,slot)){TravelerAmmoSourceSlot(plan);CustomKitP349TravelerTrace.lastReason=TravelerSharedAmmo;complete=false;break;}
  if(!borrow.live()||!TravelerSwapLive(plan)){CustomKitP349TravelerTrace.lastReason=TravelerPolicyChanged;complete=false;break;}
 }
 ActiveUnlockPolicyTicket=0;if(complete)CustomKitP349TravelerTrace.lastReason=TravelerOkay;return complete;
}
static bool CancelTraveler(U epoch,U ticket){
 for(U i=0;i<16;i++)if(TravelerTickets[i].ticket==ticket&&TravelerTickets[i].epoch==epoch){TravelerTickets[i].ticket=0;++CustomKitP349TravelerTrace.cancelled;return true;}return false;
}
static bool CommitTraveler(U epoch,U ticket){
 if(!ticket)return false;
 TravelerTicket pending={};for(U i=0;i<16;i++)if(TravelerTickets[i].ticket==ticket){pending=TravelerTickets[i];TravelerTickets[i].ticket=0;break;}
 if(!pending.ticket||pending.epoch!=epoch||!pending.sequence||pending.sequence<=TravelerCommittedSequence||TravelerCommitting||ReceiveBusy||!TravelerLive(pending)){++CustomKitP349TravelerTrace.cancelled;CustomKitP349TravelerTrace.lastReason=6;return false;}
 if(!TravelerSelectLoadout(pending)){++CustomKitP349TravelerTrace.noPool;CustomKitP349TravelerTrace.lastReason=TravelerNoLoadout;return false;}
 TravelerActive=pending;TravelerIncoming=pending.oldKit;TravelerCommitting=true;
 fillBytes(&TravelerLastLog,0,sizeof(TravelerLastLog));TravelerLogArmed=true;
 TravelerLastLog.ticket=pending.ticket;TravelerLastLog.epoch=pending.epoch;TravelerLastLog.destinationClass=TravelerClass;
 TravelerLastLog.actor=TravelerObserve(pending.actor);TravelerLastLog.oldKit=TravelerObserve(pending.oldKit);TravelerLastLog.oldAux=TravelerObserveAux(pending.oldKit);
 nameCopy(TravelerLastLog.kitName,(const char*)CustomKitP349ExternalTrace.kits[(pending.team-1)*7+TravelerClass]);nameCopy(TravelerLastLog.primaryName,TravelerChoices[3].name);nameCopy(TravelerLastLog.secondaryName,TravelerChoices[2].name);
 TravelerSwap plan={};bool prepared=TravelerPrepareSwap(pending,plan),applied=false;
 if(prepared){
  // Reject older callbacks after any newer mutation attempt, including a
  // rolled-back attempt. Same-life future requests retain the unchanged Kit.
  TravelerCommittedSequence=pending.sequence;++CustomKitP349TravelerTrace.commits;
  TravelerLogPhase("before_slot_swap",0,0);
  // 5A9280 crosses EquipmentSwitchGateHook. This transaction and its rollback
  // require synchronous selection, not a later ordinary holster replay.
  ::EquipmentSynchronousSelection selection((void*)pending.actor);
  if(selection.live((void*)pending.actor))applied=TravelerApplySwap(plan);
  else CustomKitP349TravelerTrace.lastReason=TravelerSelectionUnavailable;
  // A successful forced swap supersedes an earlier user-requested switch. A
  // failed, restored transaction leaves that original request intact.
  if(applied&&selection.live((void*)pending.actor)&&::NativeIdentityLive(::equipment_lifecycle.actorOwner,(void*)pending.actor)){
   ::EquipmentClearPending();::GenericHolsterClear();
  }
 }else{++CustomKitP349TravelerTrace.noPool;}
 TravelerCommitting=false;
 CustomKitP349TravelerTrace.lastActor=pending.actor;CustomKitP349TravelerTrace.lastKit=pending.oldKit;CustomKitP349TravelerTrace.lastClass=TravelerClass;
 if(applied){
  U group=((pending.team-1)*7+TravelerClass)*2;
  if(pending.historyRevision==TravelerHistory.revision){TravelerHistory.commit(pending.generation,pending.player,pending.playerKey,group,TravelerSelectedTargets[1]);
  TravelerHistory.commit(pending.generation,pending.player,pending.playerKey,group+1,TravelerSelectedTargets[2]?TravelerSelectedTargets[2]:TravelerSelectedTargets[3]);}
  ++CustomKitP349TravelerTrace.applied;CustomKitP349TravelerTrace.lastReason=TravelerOkay;}
 else{++CustomKitP349TravelerTrace.failed;if(!CustomKitP349TravelerTrace.lastReason)CustomKitP349TravelerTrace.lastReason=TravelerReceiveFailed;}
 for(U i=0;i<16;++i)if(TravelerTickets[i].ticket&&TravelerTickets[i].epoch==epoch&&TravelerTickets[i].sequence<=TravelerCommittedSequence){TravelerTickets[i].ticket=0;++CustomKitP349TravelerTrace.cancelled;}
 TravelerLogPhase("completed",applied?1:0,CustomKitP349TravelerTrace.lastReason);
 fillBytes(&TravelerActive,0,sizeof(TravelerActive));return applied;
}

#include "traveler_probe.hpp"
#include "traveler_emitter.hpp"
