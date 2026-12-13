#include "selection_history.hpp"
static SelectionHistory::Book<256,28> BotHistory={};
struct BotHistoryReceipt {U player,playerKey,targets[4],items[4],itemIds[4],policy,historyRevision;};
static BotHistoryReceipt BotHistoryPending={};
// Stock BF2 1.50 native PlayerConnect/PlayerDisconnect tuple construction sites.
// [EDX] is the same live Player* passed by 4C5C10 to 45E270; no Python-index
// mapping or historical object dereference. Connect also protects address reuse.
static void __cdecl BotHistoryPlayerBoundary(U player){
 BotHistory.eraseSubject(player);
 if(player&&BotHistoryPending.player==player)BotHistoryPending=BotHistoryReceipt();
}
extern "C" __declspec(dllexport,naked) void CustomKitP349PlayerHistoryBoundaryHook(){__asm{
 pushfd
 pushad
 mov ebx,esp
 sub esp,528
 and esp,0FFFFFFF0h
 fxsave [esp]
 fninit
 push 01F80h
 ldmxcsr [esp]
 add esp,4
 push dword ptr [edx]
 call BotHistoryPlayerBoundary
 add esp,4
 fxrstor [esp]
 mov esp,ebx
 popad
 popfd
 push 04C5C10h
 ret
}}

// Spawn customization: receive into an actor with no current Kit. Both native
// receive wrappers are supported; this does not classify every existing-object
// receive as a respawn. Existing-object calls must identify the verified Player.
extern "C" void* _ReturnAddress();
#pragma intrinsic(_ReturnAddress)
extern "C" unsigned __int64 __rdtsc();
#pragma intrinsic(__rdtsc)
struct BotReceiveRecord {U sequence,generation,mode,caller,actor,actorId,oldKit,kit,kitId,player,ai,team,position,localTeam,localPosition,reason,poolCount,target,prepared,result,first,observedPlayerSlot;};
struct BotReceiveStats {U magic,version,recordBytes,count,prepared,applied,denied,randomState;BotReceiveRecord records[128];};
extern "C" __declspec(dllexport) BotReceiveStats CustomKitP349BotTrace={0x3154424b,1,sizeof(BotReceiveRecord)};
static_assert(sizeof(BotReceiveRecord)==88,"Bot candidate diagnostic record ABI");
// Private copied diagnostics, not an exported/persisted ABI. No historical
// object is dereferenced by the file writer.
struct BotReceiveDiagnostic {U boundPlayer,staticTicket,progressionTicket,progressionMode,policyReady,slotCounts[2],poolFailure[2],receiveResult,observed,appliedMask;char names[2][64];};
static BotReceiveRecord BotPendingRecord={};static BotReceiveDiagnostic BotPendingDiagnostic={};
static bool BotReceivePending=false;
static U BotSelectionFailure=0;
static void WriteBotReceiveLog(const BotReceiveRecord&,const BotReceiveDiagnostic&);
static U actorPlayer(U actor){
 if(field(actor,0x154)!=0x8e7f80||field(0x8e7f80,0x10)!=0x5a6bc0)return 0;
 U proxy=field(actor,0x168);if(!proxy)return 0;U player=field(proxy,4);
 return player&&field(player,0)==0x8ac530?player:0;
}
static bool botPlayerContext(U player,U* team){
 if(!player||field(player,0)!=0x8ac530||field(0x8ac530,0x60)!=0x504b00||field(0x8ac530,0xe4)!=0x504ac0)return false;
 if(!*(B*)(player+0xd4))return false;
 *team=field(player,0xd8);return *team>=1&&*team<=2;
}
static U botRandom(){U s=CustomKitP349BotTrace.randomState;if(!s)s=(U)__rdtsc()^CustomKitP349ExternalTrace.generation^0x9e3779b9u;if(!s)s=1;s^=s<<13;s^=s>>17;s^=s<<5;CustomKitP349BotTrace.randomState=s;return s;}
static bool botRandomIndex(U count,U* index){if(!count)return false;U threshold=(0u-count)%count;for(U n=0;n<16;n++){U r=botRandom();if(r>=threshold){*index=r%count;return true;}}return false;}
// A mod may declare more than 64 ordinary weapons in one slot. Grow the
// deduplication list rather than treating the 65th legal item as an empty pool.
// This private scratch owns no engine object and is released on every exit.
struct BotRandomCandidate {U target,link;};
struct BotRandomPool {
 BotRandomCandidate* items;U count,capacity;
 BotRandomPool():items(0),count(0),capacity(0){}
 ~BotRandomPool(){kitFree(items);}
 bool add(U target,U link){
  for(U i=0;i<count;++i)if(items[i].target==target)return true;
  if(count==capacity){
   const U limit=0xffffffffu/sizeof(BotRandomCandidate);if(count==limit)return false;
   U next=capacity?capacity>limit/2?limit:capacity*2:64;
   void* memory=kitReallocate(items,next*sizeof(BotRandomCandidate));if(!memory)return false;
   items=(BotRandomCandidate*)memory;capacity=next;
  }
  items[count++]={target,link};return true;
 }
};
static bool selectBotRandom(U root,U team,U position,U slot,U* target,U* link,U* count,U previous=0){
 // No Saved choices, player pool expansion, global setKit or shared edits.
 *target=*link=*count=0;BotSelectionFailure=2;if(slot!=2&&slot!=3)return false;U policyTicket=UnlockPolicyStaticTicket();BotSelectionFailure=3;if(!policyTicket)return false;U begin,end;BotSelectionFailure=4;if(!vectorBounds(root,&begin,&end))return false;
 BotRandomPool pool;typedef U (__thiscall* Type)(U);
 for(U at=begin;at<end;at+=4){U outer=field(at,0);char name[64];if(!outer||!copyString((Str*)(outer+4),name,64)||!safeName(name))continue;
  U container=lookupTemplate(name);if(!container||!templateName(container,name)||((Type)field(field(container,0),0x10))(container)!=*(U*)0x91c300)continue;
  // Match the editor's bounded ordinary unlock-level range; do not turn
  // negative/corrupt levels or special99 activation containers into this pool.
  // Local-human progression must never empty an independent Bot pool.
  // Static equipment conditions remain mandatory below.
  U level=field(container,0x240);if(!level||level>64)continue;
  U inner,last;BotSelectionFailure=5;if(!vectorBounds(container,&inner,&last))return false;
  for(;inner<last;inner+=4){U child=field(inner,0);char weapon[64];if(!child||!copyString((Str*)(child+4),weapon,64)||!safeName(weapon))continue;
   U item=lookupTemplate(weapon);if(!item||!templateName(item,weapon)||((Type)field(field(item,0),0x10))(item)!=*(U*)0x91c250||field(item,0x270)!=slot)continue;
   if(!UnlockPolicyAllows(weapon,team,position))continue;
   BotSelectionFailure=6;if(!pool.add(item,child))return false;*count=pool.count;
  }
 }
 U index;BotSelectionFailure=7;if(!UnlockPolicyStaticTicketCurrent(policyTicket))return false;BotSelectionFailure=*count?8:1;U previousIndex=*count;for(U i=0;i<*count;i++)if(pool.items[i].target==previous){previousIndex=i;break;}
 if(!botRandomIndex(SelectionHistory::eligibleCount(*count,previousIndex),&index))return false;index=SelectionHistory::poolIndex(index,*count,previousIndex);*target=pool.items[index].target;*link=pool.items[index].link;BotSelectionFailure=0;return true;
}
// Keep the existing diagnostic export ABI: it samples primary slot3 only.
// Live Bot receive calls the slot-aware selector independently for slots2/3.
extern "C" __declspec(dllexport) U __cdecl CustomKitP349SelectBotRandom(U team,U position,U* target,U* link,U* count){
 U root=checkedKit(team,position);return root&&selectBotRandom(root,team,position,3,target,link,count)?1:0;
}
static void prepareBotReceive(U actor,U kit,U caller,U first){
 BotHistoryPending=BotHistoryReceipt();BotHistoryPending.historyRevision=BotHistory.revision;
 BotReceiveRecord r={};r.sequence=CustomKitP349BotTrace.count+1;r.generation=CustomKitP349ExternalTrace.generation;r.mode=RuntimeConfig.customKitBotMode;r.caller=caller;r.actor=actor;r.kit=kit;r.first=first;r.position=0xffffffffu;r.reason=1;
 BotReceiveDiagnostic diagnostic={};diagnostic.staticTicket=UnlockPolicyStaticTicket();diagnostic.progressionTicket=UnlockPolicyTicket();diagnostic.progressionMode=Progression.mode;diagnostic.policyReady=UnlockPolicyReady()?1:0;
 do {
  if(!CustomKitP349Enabled||!CustomKitP349ExternalTrace.ready||!r.generation||!actor||!kit)break;
  r.actorId=field(actor,0x10);r.oldKit=field(actor,0x1f0);r.kitId=field(kit,0x10);
  U temp=field(actor,0x14);typedef U (__thiscall* Type)(U);r.reason=2;if(!temp||((Type)field(field(temp,0),0x10))(temp)!=*(U*)0x91c240)break;
  // The verified existing-object wrapper (5AA900 -> 5AA925) passes Player*
  // explicitly before receive/carry. The actor control proxy may not yet be
  // bound at this stage of spawn. Prefer that argument, but never override a
  // different already-bound owner. The name/factory wrapper passes null and
  // must still obtain its Player from the actor; unknown callers stay closed.
  r.reason=5;if(caller!=0x5aa9a9&&caller!=0x5aa92a)break;
  U boundPlayer=actorPlayer(actor);r.player=boundPlayer;diagnostic.boundPlayer=boundPlayer;
  // Missing ownership is allowed, corrupted/foreign control identity is not.
  r.reason=3;if(field(actor,0x154)!=0x8e7f80||field(0x8e7f80,0x10)!=0x5a6bc0||(!boundPlayer&&field(actor,0x168)&&field(field(actor,0x168),4)))break;
  r.reason=11;if(caller==0x5aa92a){if(!first||(boundPlayer&&first!=boundPlayer))break;r.player=first;}
  r.reason=3;if(!botPlayerContext(r.player,&r.team))break;
  if(field(0x8ac530,0x50)!=0x5049c0)break;
  typedef U (__thiscall* PlayerKey)(U);U playerKey=((PlayerKey)0x5049c0)(r.player);if((int)playerKey<0)break;
  BotHistoryPending.player=r.player;BotHistoryPending.playerKey=playerKey;
  r.ai=*(B*)(r.player+0xd4);r.observedPlayerSlot=field(r.player,0x58);
  r.reason=4;if(RuntimeConfig.magic!=0x32434642||RuntimeConfig.version!=RuntimeConfigVersion||r.mode<1||r.mode>2)break;
  // Keep held Kits and already owned incoming Kits out of this spawn lane.
  r.reason=12;if(r.oldKit)break;
  r.reason=13;if(field(kit,0)!=0x8e5fb0)break;
  r.reason=14;if(field(kit,0x28))break;
  // Derive class from the incoming root's unique current setKit mapping.
  // Player+58 is only logged; it is not a Bot class predicate.
  U root=field(kit,0x14),matches=0;for(U p=0;p<7;p++)if(root&&checkedKit(r.team,p)==root){r.position=p;++matches;}
  r.reason=6;if(matches!=1||!field(kit,0x170))break;
  Choice* plan=0;U randomTargets[4]={},randomLinks[4]={},randomPolicyTicket=0;
  if(r.mode==1){
   r.reason=7;if(!localContext(&r.localTeam,&r.localPosition,0)||r.localTeam!=r.team||r.player==currentPlayer())break;
   // Each Bot follows the saved plan for its own uniquely mapped root class;
   // changing the player's current selected class does not discard other plans.
   r.reason=8;if(SavedContextGeneration!=r.generation)break;plan=SavedContexts[(r.team-1)*7+r.position];if(!choiceCount(plan))break;
  }else{
   r.reason=9;randomPolicyTicket=UnlockPolicyStaticTicket();if(!randomPolicyTicket)break;for(U slot=2;slot<=3;slot++){U count=0;selectBotRandom(root,r.team,r.position,slot,&randomTargets[slot],&randomLinks[slot],&count,BotHistory.previous(r.generation,r.player,playerKey,((r.team-1)*7+r.position)*2+slot-2));r.poolCount+=count;diagnostic.slotCounts[slot-2]=count;diagnostic.poolFailure[slot-2]=BotSelectionFailure;if(randomLinks[slot])copyString((Str*)(randomLinks[slot]+4),diagnostic.names[slot-2],64);}
   if((!randomTargets[2]&&!randomTargets[3])||!UnlockPolicyStaticTicketCurrent(randomPolicyTicket)||r.generation!=CustomKitP349ExternalTrace.generation)break;
  }
  ActiveKit=kit;ActiveTemp=root;ActiveId=r.kitId;ActiveHead=field(kit,0x170);ActiveGeneration=r.generation;fillBytes(SelectedItems,0,sizeof(SelectedItems));
  ActiveBotRandomPolicy=r.mode==2;ActiveUnlockPolicyTicket=r.mode==2?randomPolicyTicket:UnlockPolicyTicket();
  for(U slot=1;slot<=8;slot++){
   U target=0,link=0;if(r.mode==2){if(slot!=2&&slot!=3)continue;target=randomTargets[slot];link=randomLinks[slot];if(!target)continue;}
   else{if(!plan[slot].name[0])continue;if(!resolveChoice(&plan[slot],r.team,r.position,&target,&link)){++CustomKitP349EditorTrace.rejected;continue;}}
   U origin=defaultLink(root,slot);if(origin)link=origin;if(!ActiveUnlockPolicyTicketCurrent(ActiveUnlockPolicyTicket,kit)){++CustomKitP349EditorTrace.rejected;continue;}SelectedItems[slot]=makeExtra(kit,root,target,link,2);
   if(SelectedItems[slot]){if(r.mode==2){BotHistoryPending.targets[slot]=target;BotHistoryPending.items[slot]=SelectedItems[slot];BotHistoryPending.itemIds[slot]=field(SelectedItems[slot],0x10);BotHistoryPending.policy=randomPolicyTicket;}r.target=target;++r.result;}else ++CustomKitP349EditorTrace.originalFallback;
  }
  r.reason=10;if(!r.result){ActiveKit=0;ActiveUnlockPolicyTicket=0;ActiveBotRandomPolicy=false;fillBytes(SelectedItems,0,sizeof(SelectedItems));break;}
  typedef void (__thiscall* Rebuild)(U);ExtraDiagnosticEvent(ExtraDiagnostic::Rebuild,2,kit,ActiveHead,0,0,0,0,2,ActiveId,ActiveTemp);((Rebuild)0x596080)(kit);r.prepared=1;r.reason=0;++CustomKitP349BotTrace.prepared;CustomKitP349BotTrace.applied+=r.result;
 }while(false);
 if(r.reason)++CustomKitP349BotTrace.denied;
 // Commit complete record before publishing count; sampler is read-only.
 CustomKitP349BotTrace.records[(r.sequence-1)%128]=r;CustomKitP349BotTrace.count=r.sequence;
 BotPendingRecord=r;BotPendingDiagnostic=diagnostic;BotReceivePending=true;
}
static void finishBotReceive(U actor,U kit,U result){
 if(!BotReceivePending)return;BotReceivePending=false;
 BotPendingDiagnostic.receiveResult=result;
 // Observe only the just-returned live receive arguments. Inventory entries
 // are compared as scalar IDs; never dereference a past selected item.
 if((result&255)&&BotPendingRecord.prepared&&actor==BotPendingRecord.actor&&kit==BotPendingRecord.kit&&field(actor,0x10)==BotPendingRecord.actorId&&field(actor,0x1f0)==kit&&field(kit,0x10)==BotPendingRecord.kitId){
  U begin=field(actor,0x1fc),end=field(actor,0x200);
  if(begin&&end>=begin&&!((end-begin)&3)&&(end-begin)/4>3){
   BotPendingDiagnostic.observed=1;
   for(U slot=2;slot<=3;++slot)if(SelectedItems[slot]&&field(begin,slot*4)==SelectedItems[slot]){
    BotPendingDiagnostic.appliedMask|=1u<<(slot-2);
    // Only the successful native receive and the exact carried selected instance
    // can advance history; failed makeExtra/receive/partial slots cannot.
    const BotReceiveRecord& r=BotPendingRecord;
    if(r.mode==2&&BotHistoryPending.player==r.player&&BotHistoryPending.historyRevision==BotHistory.revision&&r.generation==CustomKitP349ExternalTrace.generation&&actorPlayer(actor)==r.player&&
       BotHistoryPending.items[slot]==SelectedItems[slot]&&UnlockPolicyStaticTicketCurrent(BotHistoryPending.policy))
    {U item=SelectedItems[slot],owner=field(item,0x1e4);
     if(field(item,0x10)==BotHistoryPending.itemIds[slot]&&field(item,0x14)==BotHistoryPending.targets[slot]&&owner&&field(owner,4)==r.player)
      BotHistory.commit(r.generation,r.player,BotHistoryPending.playerKey,((r.team-1)*7+r.position)*2+slot-2,BotHistoryPending.targets[slot]);
    }
   }
  }
 }
 WriteBotReceiveLog(BotPendingRecord,BotPendingDiagnostic);
}
