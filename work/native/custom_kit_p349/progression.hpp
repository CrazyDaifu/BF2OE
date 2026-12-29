// Per-round local-player progression. Python supplies verified event results;
// all engine pointers and HUD calls stay outside this scalar state.
extern "C" long _InterlockedCompareExchange(long volatile*,long,long);
extern "C" long _InterlockedExchange(long volatile*,long);
#pragma intrinsic(_InterlockedCompareExchange,_InterlockedExchange)
enum ProgressionMode {ProgressionDisabled=0,ProgressionPending=1,ProgressionReady=2,ProgressionError=3};
// Private bridge state is slot-aware; persisted RuntimeConfig remains unchanged.
static const U ProgressionBridgeVersion=2;
static const U ProgressionSlotCount=8,ProgressionContextCount=14*ProgressionSlotCount;
static U ProgressionIndex(U team,U position,U slot){return ((team-1)*7+position)*ProgressionSlotCount+slot-1;}
struct ProgressionNotice {U epoch,team,position,slot,previous,level;};
struct ProgressionState {U mode,epoch,sequence,killsPerLevel,kills[ProgressionContextCount],levels[ProgressionContextCount],errors,dropped;};
static_assert(sizeof(ProgressionNotice)==24&&sizeof(ProgressionState)==920,"Slot progression private bridge layout");
static ProgressionState Progression={ProgressionPending,1,0,5};
// The local player's active team owns one cross-class step per source slot.
// Keep the existing state/bridge layout; levels[] remains projected raw levels
// for existing notices, while admission uses the shared ordinal step.
static U ProgressionActiveTeam=0,ProgressionSharedSteps[8]={};
static bool ProgressionOtherEquipmentUnlocked=false;
static bool ProgressionLevelStep(U,U,U,U,U*);
static U ProgressionLevelAtStep(U,U,U,U);
static volatile long ProgressionLock=0;
static bool ProgressionHudHeader=false;
static bool ProgressionConfiguredEnabled=false;
// Script mode is owned by the editor pack, not a native settings DWORD.
// The launcher gate is independent of the unlock/Traveler progression mode.
// Published by the simulation thread, rendered on the HUD thread.
// Scalar feedback only. Script text and user strings never reach console commands.
static volatile long RuleLines[3]={-1,-1,-1}; // -1 healthy, 0 unknown line
static volatile long RuleProgress[5]={}; // elapsed, duration, kills, target, display flags
static volatile long RuleFeedbackDirty=0;
static volatile long LoadoutAccessState=0; // 0 locked, 1 open, 2 open with notice
// Additive grants never bypass the source pool or the host's equipment mask.
struct RuleGrant {U slots,classes,count;char names[32][64];};
static RuleGrant CurrentGrant={};
// A later grant supersedes an unread one. Never queue an expired award
// behind an equipment list. The HUD consumes one complete scalar snapshot.
static volatile long GrantNoticePending=0;
static long GrantSeconds=0;
static bool hasGrant(){return CurrentGrant.slots||CurrentGrant.classes||CurrentGrant.count;}
static void ClearRuleGrant(){CurrentGrant.slots=CurrentGrant.classes=CurrentGrant.count=0;}
static U ProgressionRuleKind=0; // 0: cross-class local/team/slot unlock, 1: Traveler, 2: both
static U ProgressionRuleErrors=0,TravelerKillsPerTrigger=2;
static void ResetTravelerTickets();
static ProgressionNotice ProgressionNotices[16]={};
static U ProgressionNoticeRead=0,ProgressionNoticeCount=0;
static bool BeginProgressionWrite(){
 if(_InterlockedCompareExchange(&ProgressionLock,1,0))return false;
 _InterlockedExchange(&UnlockPolicyChanging,1);++UnlockAdmissionEpoch;if(!UnlockAdmissionEpoch)++UnlockAdmissionEpoch;return true;
}
static void EndProgressionWrite(){_InterlockedExchange(&UnlockPolicyChanging,0);_InterlockedExchange(&ProgressionLock,0);}
static void ResetProgressionValues(){
 ResetTravelerTickets();
 ProgressionRuleErrors=0;
 ++Progression.epoch;if(!Progression.epoch)++Progression.epoch;Progression.sequence=0;
 for(U i=0;i<ProgressionContextCount;i++){Progression.kills[i]=Progression.levels[i]=0;}
 ProgressionNoticeRead=ProgressionNoticeCount=0;
 ProgressionActiveTeam=0;ProgressionOtherEquipmentUnlocked=false;ClearRuleGrant();
 GrantSeconds=0;_InterlockedExchange(&GrantNoticePending,0);
 for(U i=0;i<8;i++)ProgressionSharedSteps[i]=0;
}
// Called by match's explicit empty-source scope observation as well as real
// source matches. Team changes retire unlock state only, without resetting the
// combined rule manager's epoch or Traveler's counters/tickets.
static bool ObserveProgressionTeam(U epoch,U team){
 if(epoch!=Progression.epoch||team<1||team>2)return false;
 if(team==ProgressionActiveTeam)return true;
 if(!BeginProgressionWrite())return false;
 bool valid=epoch==Progression.epoch;
 if(valid&&team!=ProgressionActiveTeam){
  _InterlockedExchange(&GrantNoticePending,hasGrant()?4:0);
  GrantSeconds=0;ProgressionActiveTeam=team;ClearRuleGrant();Progression.sequence=0;ProgressionOtherEquipmentUnlocked=false;
  for(U i=0;i<ProgressionContextCount;i++)Progression.kills[i]=Progression.levels[i]=0;
  for(U i=0;i<8;i++)ProgressionSharedSteps[i]=0;
  ProgressionRuleErrors&=~1u;ProgressionNoticeRead=ProgressionNoticeCount=0;
  if(Progression.mode!=ProgressionDisabled&&ProgressionRuleKind!=1)Progression.mode=ProgressionPending;
 }
 EndProgressionWrite();return valid;
}
static bool ConfigureProgression(bool enabled,U killsPerLevel,U kind=0,U travelerKills=2){
 if(killsPerLevel<1||killsPerLevel>1000||travelerKills<1||travelerKills>1000||kind>2||!BeginProgressionWrite())return false;
 bool wasEnabled=Progression.mode!=ProgressionDisabled;
 if(wasEnabled!=enabled||Progression.killsPerLevel!=killsPerLevel||ProgressionRuleKind!=kind||TravelerKillsPerTrigger!=travelerKills){ResetProgressionValues();Progression.mode=enabled?ProgressionPending:ProgressionDisabled;}
 ProgressionRuleKind=kind;TravelerKillsPerTrigger=travelerKills;ProgressionConfiguredEnabled=enabled;Progression.killsPerLevel=killsPerLevel;EndProgressionWrite();return true;
}
static bool ResetProgressionRound(){
 if(!BeginProgressionWrite())return false;ResetProgressionValues();
 if(Progression.mode!=ProgressionDisabled)Progression.mode=ProgressionPending;
 EndProgressionWrite();return true;
}
static bool FailProgression(U epoch,int kind=-1){
 if(!BeginProgressionWrite())return false;
 if(epoch!=Progression.epoch||Progression.mode==ProgressionDisabled){EndProgressionWrite();return false;}
 // A Traveler-only error must not close already earned unlock levels.
 if(kind!=1||ProgressionRuleKind==1)Progression.mode=ProgressionError;
 ++Progression.errors;
 ProgressionRuleErrors|=kind<0?3u:(1u<<(U)kind);
 if(ProgressionRuleErrors&2)ResetTravelerTickets();
 if(ProgressionRuleErrors&1){_InterlockedExchange(&GrantNoticePending,0);ClearRuleGrant();for(U i=0;i<ProgressionContextCount;i++)Progression.levels[i]=0;for(U i=0;i<8;i++)ProgressionSharedSteps[i]=0;ProgressionOtherEquipmentUnlocked=false;ProgressionNoticeRead=ProgressionNoticeCount=0;}
 EndProgressionWrite();return true;
}
static bool PublishGrant(U epoch,U team,U slots,U classes,const char* names){
 if(slots>255||classes>127||!BeginProgressionWrite())return false;
 bool ok=epoch==Progression.epoch&&team==ProgressionActiveTeam&&team&&ProgressionConfiguredEnabled&&
         ProgressionRuleKind!=1&&!(ProgressionRuleErrors&1);
 if(ok){
  bool had=hasGrant(),different=CurrentGrant.slots!=slots||CurrentGrant.classes!=classes;
  U priorCount=CurrentGrant.count;
  ClearRuleGrant();
  while(*names&&ok){
   if(CurrentGrant.count==32){ok=false;break;}
   char* dst=CurrentGrant.names[CurrentGrant.count];U len=0;
   while(*names&&*names!=','){
    char c=*names++;
    if(len==63||!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-')){ok=false;break;}
    if(!different&&dst[len]!=c)different=true;
    dst[len++]=c;
   }
   if(!ok||!len){ok=false;break;}
   if(dst[len])different=true;
   dst[len]=0;++CurrentGrant.count;if(*names)++names;
  }
  if(ok){
   CurrentGrant.slots=slots;CurrentGrant.classes=classes;Progression.mode=ProgressionReady;
   if(GrantSeconds<0)_InterlockedExchange(&GrantNoticePending,0);
   else if(!hasGrant()){if(had)_InterlockedExchange(&GrantNoticePending,4);}
   else if(different||priorCount!=CurrentGrant.count||GrantSeconds){
    U kind=GrantSeconds?3:(slots==255?1:2);
    _InterlockedExchange(&GrantNoticePending,(GrantSeconds<<3)|kind);
   }
   GrantSeconds=0;
  }
  else ClearRuleGrant();
 }
 EndProgressionWrite();return ok;
}
static bool ProgressionAllows(U team,U position,U slot,U level,const char* name=0){
 if(UnlockPolicyChanging||team<1||team>2||position>6||slot<1||slot>8||level>64)return false;
 if(Progression.mode==ProgressionDisabled||ProgressionRuleKind==1)return true;
 if(!level)return true;
 if((ProgressionRuleErrors&1)||Progression.mode!=ProgressionReady||team!=ProgressionActiveTeam)return false;
 if(name)for(U i=0;i<CurrentGrant.count;++i)if(unlockPolicySame(name,CurrentGrant.names[i]))return true;
 if((CurrentGrant.slots&(1u<<(slot-1)))||(CurrentGrant.classes&(1u<<position)))return true;
 if(slot!=2&&slot!=3)return ProgressionOtherEquipmentUnlocked;
 U step=0;return ProgressionLevelStep(team,position,slot,level,&step)&&step<=ProgressionSharedSteps[slot-1];
}
// The current complete custom-kit policy owns ordinary declared unlock levels.
// Disabled Python progression means no progression restriction, not a fallback
// to account unlock state. Static equipment/pool/identity checks remain in resolveChoice.
static bool CustomKitOwnsUnlocks(){return ProgressionHudHeader&&UnlockPolicyReady();}
// Caller must validate level against the current directory before publication.
static bool PublishProgression(U epoch,U sequence,U team,U position,U slot,U kills,U level){
 if(team<1||team>2||position>6||slot<1||slot>8||level>64||!sequence||!BeginProgressionWrite())return false;
 U index=ProgressionIndex(team,0,slot),step=0;
 bool ok=ProgressionRuleKind!=1&&Progression.mode!=ProgressionDisabled&&!(ProgressionRuleErrors&1)&&team==ProgressionActiveTeam&&epoch==Progression.epoch&&sequence==Progression.sequence+1&&kills==Progression.kills[index]+1&&ProgressionLevelStep(team,position,slot,level,&step)&&level>=ProgressionLevelAtStep(team,position,slot,ProgressionSharedSteps[slot-1]);
 if(ok){
  U old=ProgressionLevelAtStep(team,position,slot,ProgressionSharedSteps[slot-1]);Progression.sequence=sequence;Progression.mode=ProgressionReady;
  if(step>ProgressionSharedSteps[slot-1])ProgressionSharedSteps[slot-1]=step;
  for(U p=0;p<7;p++){U at=ProgressionIndex(team,p,slot);Progression.kills[at]=kills;Progression.levels[at]=ProgressionLevelAtStep(team,p,slot,ProgressionSharedSteps[slot-1]);}
  if(level)ProgressionOtherEquipmentUnlocked=true;
  if(level>old){
   if(ProgressionNoticeCount<16){U at=(ProgressionNoticeRead+ProgressionNoticeCount)%16;ProgressionNotices[at]={epoch,team,position,slot,old,level};++ProgressionNoticeCount;}
   else ++Progression.dropped;
  }
 }
 EndProgressionWrite();return ok;
}
static bool PopProgressionNotice(ProgressionNotice* notice){
 if(!notice||_InterlockedCompareExchange(&ProgressionLock,1,0))return false;
 bool ok=ProgressionNoticeCount!=0;
 if(ok){*notice=ProgressionNotices[ProgressionNoticeRead];ProgressionNoticeRead=(ProgressionNoticeRead+1)%16;--ProgressionNoticeCount;}
 _InterlockedExchange(&ProgressionLock,0);return ok;
}
static void BeginProgressionHud(){ProgressionHudHeader=false;}
static bool HandleProgressionCommand(const char* text){
 if(!unlockPolicyPrefix(text,"__ckxp_progress_"))return false;
 if(!UnlockPolicyBuilding)return true;
 const char* at=text+16;U enabled=0,kills=0,kind=0,travelerKills=0;
 if(ProgressionHudHeader||!unlockPolicyNumber(at,1,'_',&enabled)||!unlockPolicyNumber(at,1000,'_',&kills)||!unlockPolicyNumber(at,2,'_',&kind)||!unlockPolicyNumber(at,1000,0,&travelerKills)||!kills||!travelerKills||!ConfigureProgression(enabled!=0,kills,kind,travelerKills)){UnlockPolicyFailed=true;return true;}
 ProgressionHudHeader=true;return true;
}
static void SealProgressionHud(){if(!ProgressionHudHeader){UnlockPolicyFailed=true;FailProgression(Progression.epoch);}}
