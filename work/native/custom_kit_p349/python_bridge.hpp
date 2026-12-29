// BF2 Python bridge: private CPython 2.7.12+ fork plus an exact x86 retail 2.3 fallback.
// Init is called only with an initialized interpreter and its GIL held, from
// the separately verified Python bootstrap seam. This file installs no hooks.
// Declarations follow the private BF2-CPython 2.7.12+ fork headers; the 2.3 compatibility path is limited to the documented object prefix below.
#include <stddef.h>
#include <string.h>
struct ProgressionPyObject;
typedef ProgressionPyObject* (__cdecl* ProgressionPyFunction)(ProgressionPyObject*,ProgressionPyObject*);
struct ProgressionPyMethod {const char* name;ProgressionPyFunction call;int flags;const char* doc;};
// PyObject stays opaque except for the narrow CPython 2.3 Py_DECREF fallback.
// Retail BF2 2.3 has no Py_DecRef export; both supported x86 ABIs share the
// documented non-debug PyObject/PyTypeObject prefix and tp_dealloc position.
struct ProgressionPyLegacyObjectPrefix {int refcount;void* type;};
struct ProgressionPyLegacyTypePrefix {int refcount;void* type;int size;const char* name;int basicSize;int itemSize;void (__cdecl* dealloc)(ProgressionPyObject*);};
static_assert(sizeof(ProgressionPyMethod)==16,"BF2 CPython x86 PyMethodDef ABI");
static_assert(sizeof(ProgressionPyLegacyObjectPrefix)==8,"BF2 CPython x86 PyObject prefix ABI");
static_assert(offsetof(ProgressionPyLegacyTypePrefix,dealloc)==24,"BF2 CPython x86 tp_dealloc ABI");
static_assert(sizeof(ProgressionPyLegacyTypePrefix)==28,"BF2 CPython x86 PyTypeObject prefix ABI");
static void __cdecl ProgressionPyLegacyDecref(ProgressionPyObject* object){
 if(!object)return;
 ProgressionPyLegacyObjectPrefix* prefix=(ProgressionPyLegacyObjectPrefix*)object;
 if(--prefix->refcount!=0)return;
 ProgressionPyLegacyTypePrefix* type=(ProgressionPyLegacyTypePrefix*)prefix->type;
 type->dealloc(object);
}
struct ProgressionPythonApi {
 ProgressionPyObject* (__cdecl* initModule)(const char*,ProgressionPyMethod*,const char*,ProgressionPyObject*,int);
 int (__cdecl* parse)(ProgressionPyObject*,const char*,...);
 ProgressionPyObject* (__cdecl* build)(const char*,...);
 ProgressionPyObject* (__cdecl* boolean)(long);
 ProgressionPyObject* (__cdecl* integer)(long);
 ProgressionPyObject* (__cdecl* list)(int);
 int (__cdecl* setItem)(ProgressionPyObject*,int,ProgressionPyObject*);
 void (__cdecl* decref)(ProgressionPyObject*);
 void (__cdecl* error)(ProgressionPyObject*,const char*);
 // Exported exception pointer cells, not retained interpreter PyObjects.
 ProgressionPyObject** valueError;
 ProgressionPyObject** runtimeError;
 int (__cdecl* initialized)();
 const char* (__cdecl* version)();
};
static const int ProgressionPythonApiVersion=1012;
static ProgressionPythonApi ProgressionPython={};
static bool MatchProgressionDefinition(U,U,const char*,const char*,U*,U*,U*,U*);
static bool IsProgressionLevel(U,U,U,U);
static void NotifyProgressionUi();
static void ProgressionPyRelease(ProgressionPyObject* object){if(object)ProgressionPython.decref(object);}
static ProgressionPyObject* ProgressionPyError(const char* text){ProgressionPython.error(*ProgressionPython.valueError,text);return 0;}
static ProgressionPyObject* ProgressionPyNone(){return ProgressionPython.build("");}
static bool ReadProgressionPythonState(U* mode,U* epoch,U* sequence,U* killsPerLevel){
 if(_InterlockedCompareExchange(&ProgressionLock,1,0))return false;
 *mode=Progression.mode;*epoch=Progression.epoch;*sequence=Progression.sequence;*killsPerLevel=Progression.killsPerLevel;
 _InterlockedExchange(&ProgressionLock,0);return true;
}
// Full round/session reset only. Per-Player BOT connection boundaries are
// handled by the native identity hook, independent of Python/progression state.
static ProgressionPyObject* SelectionHistoryPyReset(ProgressionPyObject*,ProgressionPyObject* args){
 int scope=3;if(!ProgressionPython.parse(args,"|i",&scope))return 0;
 if(scope<1||scope>3)return ProgressionPyError("invalid history reset scope");
 if(scope&1)TravelerHistory.clear();if(scope&2)BotHistory.clear();return ProgressionPython.boolean(1);
}
static ProgressionPyObject* ProgressionPySnapshot(ProgressionPyObject*,ProgressionPyObject* args){
 if(!ProgressionPython.parse(args,""))return 0;
 U mode,epoch,sequence,killsPerLevel;
 if(!ReadProgressionPythonState(&mode,&epoch,&sequence,&killsPerLevel)){ProgressionPython.error(*ProgressionPython.runtimeError,"progression state is busy");return 0;}
 return ProgressionPython.build("{s:N,s:i,s:i,s:i,s:i,s:i,s:i,s:i,s:i}","enabled",ProgressionPython.boolean(mode!=ProgressionDisabled),"epoch",(int)epoch,"mode",(int)mode,"sequence",(int)sequence,"kills_per_level",(int)killsPerLevel,"rule_kind",(int)ProgressionRuleKind,"rule_errors",(int)ProgressionRuleErrors,"traveler_kills_per_level",(int)TravelerKillsPerTrigger,"progression_api",(int)ProgressionBridgeVersion);
}
static bool ProgressionResetReason(const char* reason){
 const char* allowed[]={"install","reset","status_2","status_3","status_5","status_6","local_connect","local_disconnect"};
 for(U n=0;n<8;n++){U i=0;for(;allowed[n][i]&&reason[i]&&allowed[n][i]==reason[i];i++);if(!allowed[n][i]&&!reason[i])return true;}return false;
}
static ProgressionPyObject* ProgressionPyConfigure(ProgressionPyObject*,ProgressionPyObject* args){
 int enabled=0,kills=0,kind=0,travelerKills=2;if(!ProgressionPython.parse(args,"ii|ii",&enabled,&kills,&kind,&travelerKills))return 0;
 if(enabled<0||enabled>1||kills<1||kills>1000||kind<0||kind>2||travelerKills<1||travelerKills>1000)return ProgressionPyError("invalid progression configuration");
 bool ok=ConfigureProgression(enabled!=0,(U)kills,(U)kind,(U)travelerKills);if(ok)NotifyProgressionUi();return ProgressionPython.boolean(ok);
}
static ProgressionPyObject* ProgressionPyReset(ProgressionPyObject*,ProgressionPyObject* args){
 const char* reason=0;if(!ProgressionPython.parse(args,"s",&reason))return 0;
 if(!ProgressionResetReason(reason))return ProgressionPyError("unknown progression reset reason");
 if(!ResetProgressionRound()){ProgressionPython.error(*ProgressionPython.runtimeError,"progression reset is busy");return 0;}
 NotifyProgressionUi();
 U mode,epoch,sequence,killsPerLevel;
 if(!ReadProgressionPythonState(&mode,&epoch,&sequence,&killsPerLevel)){ProgressionPython.error(*ProgressionPython.runtimeError,"progression state is busy");return 0;}
 return ProgressionPython.build("{s:N,s:i,s:i,s:i,s:i,s:i,s:i,s:i,s:i}","enabled",ProgressionPython.boolean(mode!=ProgressionDisabled),"epoch",(int)epoch,"mode",(int)mode,"sequence",(int)sequence,"kills_per_level",(int)killsPerLevel,"rule_kind",(int)ProgressionRuleKind,"rule_errors",(int)ProgressionRuleErrors,"traveler_kills_per_level",(int)TravelerKillsPerTrigger,"progression_api",(int)ProgressionBridgeVersion);
}
static ProgressionPyObject* ProgressionPyMatch(ProgressionPyObject*,ProgressionPyObject* args){
 int epoch=0,team=0;const char* kit=0;const char* weapon=0;
 if(!ProgressionPython.parse(args,"iiss",&epoch,&team,&kit,&weapon))return 0;
 if(epoch<=0||team<1||team>2)return ProgressionPyError("invalid epoch or team");
 U position=0,slot=0,levels[65],count=0;
 if(!MatchProgressionDefinition((U)epoch,(U)team,kit,weapon,&position,&slot,levels,&count))return ProgressionPyNone();
 if(position>6||slot<1||slot>8||!count||count>65||levels[0])return ProgressionPyError("invalid native progression metadata");
 for(U i=0;i<count;i++)if(levels[i]>64||(i&&levels[i]<=levels[i-1]))return ProgressionPyError("native levels must be sorted and unique");
 U mode,current,sequence,killsPerLevel;
 if(!ReadProgressionPythonState(&mode,&current,&sequence,&killsPerLevel)||current!=(U)epoch||mode==ProgressionDisabled||(ProgressionRuleErrors&1)||ProgressionRuleKind==1)return ProgressionPyNone();
 ProgressionPyObject* list=ProgressionPython.list((int)count);if(!list)return 0;
 for(U i=0;i<count;i++){
  ProgressionPyObject* value=ProgressionPython.integer((long)levels[i]);if(!value){ProgressionPyRelease(list);return 0;}
  // PyList_SetItem steals value, including its failure path.
  if(ProgressionPython.setItem(list,(int)i,value)){ProgressionPyRelease(list);return 0;}
 }
 return ProgressionPython.build("{s:i,s:i,s:i,s:N,s:N}","epoch",epoch,"class_index",(int)position,"slot",(int)slot,"is_primary",ProgressionPython.boolean(slot==3),"levels",list);
}
static ProgressionPyObject* ProgressionPyPublish(ProgressionPyObject*,ProgressionPyObject* args){
 int epoch,sequence,team,position,slot,kills,level;
 if(!ProgressionPython.parse(args,"iiiiiii",&epoch,&sequence,&team,&position,&slot,&kills,&level))return 0;
 if(epoch<=0||sequence<=0||team<1||team>2||position<0||position>6||slot<1||slot>8||kills<1||level<0||level>64)return ProgressionPyError("invalid progression publication");
 if(!IsProgressionLevel((U)team,(U)position,(U)slot,(U)level))return ProgressionPython.boolean(0);
 bool ok=PublishProgression((U)epoch,(U)sequence,(U)team,(U)position,(U)slot,(U)kills,(U)level);if(ok)NotifyProgressionUi();return ProgressionPython.boolean(ok);
}
static ProgressionPyObject* ProgressionPyFail(ProgressionPyObject*,ProgressionPyObject* args){
 int epoch,kind=-1;const char* code=0;if(!ProgressionPython.parse(args,"is|i",&epoch,&code,&kind))return 0;
 if(epoch<0||kind< -1||kind>1)return ProgressionPyError("invalid progression failure epoch or kind");
 U n=0;for(;code[n]&&n<64;n++)if(!((code[n]>='a'&&code[n]<='z')||code[n]=='_'))return ProgressionPyError("invalid progression failure code");
 if(!n||n==64)return ProgressionPyError("invalid progression failure code");
 bool ok=FailProgression((U)epoch,kind);if(ok)NotifyProgressionUi();return ProgressionPython.boolean(ok);
}
static ProgressionPyObject* TravelerPyContext(ProgressionPyObject*,ProgressionPyObject* args){
 int epoch=0,team=0;const char* kit=0;if(!ProgressionPython.parse(args,"iis",&epoch,&team,&kit))return 0;
 if(epoch<=0||team<1||team>2||(*kit&&!safeName(kit)))return ProgressionPyError("invalid Traveler context");
 if(!*kit)return ProgressionPyNone();
 if(!TravelerEnabled((U)epoch))return ProgressionPyNone();
 U position=7,count=0;for(U p=0;p<7;p++)if(equals(kit,(const char*)CustomKitP349ExternalTrace.kits[(team-1)*7+p])){position=p;++count;}
 if(count!=1)return ProgressionPyNone();
 return ProgressionPython.build("{s:i,s:i}","epoch",epoch,"class_index",(int)position);
}
static ProgressionPyObject* TravelerPyEvent(ProgressionPyObject*,ProgressionPyObject* args){
 int epoch,sequence,team,kills,trigger;if(!ProgressionPython.parse(args,"iiiii",&epoch,&sequence,&team,&kills,&trigger))return 0;
 if(epoch<=0||sequence<=0||team<1||team>2||kills<1||trigger<0||trigger>1)return ProgressionPyError("invalid Traveler event");
 U ticket=0;bool ok=TravelerPublish((U)epoch,(U)sequence,(U)team,(U)kills,trigger!=0,&ticket);
 return ProgressionPython.build("{s:N,s:i}","accepted",ProgressionPython.boolean(ok),"ticket",(int)ticket);
}
static ProgressionPyObject* TravelerPyCommit(ProgressionPyObject*,ProgressionPyObject* args){
 int epoch,ticket;if(!ProgressionPython.parse(args,"ii",&epoch,&ticket))return 0;
 if(epoch<=0||ticket<=0)return ProgressionPyError("invalid Traveler ticket");
 return ProgressionPython.boolean(CommitTraveler((U)epoch,(U)ticket));
}
static ProgressionPyObject* TravelerPyCancel(ProgressionPyObject*,ProgressionPyObject* args){
 int epoch,ticket;if(!ProgressionPython.parse(args,"ii",&epoch,&ticket))return 0;
 if(epoch<=0||ticket<=0)return ProgressionPyError("invalid Traveler cancellation");
 return ProgressionPython.boolean(CancelTraveler((U)epoch,(U)ticket));
}
static const char* TravelerReasonText(U reason){
 switch(reason){
  case TravelerOkay:return "ok";case TravelerQueueFull:return "queue_full";case TravelerIncomingMismatch:return "incoming_kit_mismatch";
  case TravelerChoiceChanged:return "weapon_admission_changed";case TravelerPolicyChanged:return "rule_policy_changed";
  case TravelerStaleTicket:return "ticket_expired_or_player_changed";case TravelerNoLoadout:return "no_legal_loadout";case TravelerReceiveFailed:return "native_receive_not_confirmed";
  case TravelerContextUnavailable:return "local_context_unavailable";case TravelerWrongTeam:return "team_changed";case TravelerWrongActor:return "not_local_infantry";
  case TravelerNotAlive:return "player_not_alive_or_controlled";case TravelerNotHuman:return "not_local_human";case TravelerInVehicle:return "actor_has_parent";
  case TravelerReceiving:return "kit_receive_in_progress";case TravelerMissingKit:return "current_kit_unavailable";case TravelerMissingGeneration:return "map_not_ready";
  case TravelerDirectoryBusy:return "equipment_directory_busy";case TravelerNoPrimary:return "no_legal_primary";case TravelerNoSecondary:return "no_legal_secondary";case TravelerNoRoot:return "class_kit_unavailable";
  case TravelerPlayerUnavailable:return "native_player_key_unavailable";case TravelerPlayerNotBound:return "new_kit_player_not_bound";
  case TravelerPrimaryNotSelected:return "new_primary_not_selected";case TravelerPrimaryNotActive:return "new_primary_not_activated";
  case TravelerKitNotAttached:return "new_kit_not_attached_to_actor";
  case TravelerWeaponOwnerMismatch:return "new_primary_player_reference_missing";
  // The old full-Kit retirement path is no longer used by Traveler.
  case TravelerSharedAmmo:return "shared_or_unknown_ammo";
  case TravelerCarryUnsupported:return "unsupported_carry_interface";
  case TravelerSelectionUnavailable:return "current_weapon_not_active";
  case TravelerRollbackIncomplete:return "slot_rollback_incomplete";
  case TravelerInventoryUnsupported:return "unsupported_inventory_layout";
  case ExtraRetireInvalidKit:return "old_kit_cleanup_identity_changed";
  case ExtraRetireInvalidNode:return "old_kit_cleanup_node_changed";
  case ExtraRetireInvalidChildren:return "old_kit_cleanup_children_invalid";
  case ExtraRetireItemChanged:return "old_kit_cleanup_item_changed";
  case ExtraRetireDetachFailed:return "old_kit_cleanup_native_retirement_failed";
 }return "unknown";
}
static ProgressionPyObject* TravelerPyStatus(ProgressionPyObject*,ProgressionPyObject* args){
 if(!ProgressionPython.parse(args,""))return 0;
 const TravelerStats& s=CustomKitP349TravelerTrace;
 return ProgressionPython.build("{s:i,s:i,s:i,s:i,s:i,s:i,s:i,s:i,s:s,s:s,s:s,s:i}",
  "events",(int)s.events,"queued",(int)s.queued,"commits",(int)s.commits,"applied",(int)s.applied,
  "cancelled",(int)s.cancelled,"no_pool",(int)s.noPool,"failed",(int)s.failed,"capture_rejected",(int)s.captureRejected,
  "reason",TravelerReasonText(s.lastReason),"capture_reason",TravelerReasonText(s.lastCaptureReason),"selection_reason",TravelerReasonText(s.selectionReason),"epoch",(int)Progression.epoch);
}
static ProgressionPyObject* LoadoutAccessPy(ProgressionPyObject*,ProgressionPyObject* args){
 int state=0;if(!ProgressionPython.parse(args,"i",&state))return 0;
 if(state<0||state>2)return ProgressionPyError("invalid loadout access state");
 if(_InterlockedExchange(&LoadoutAccessState,state)!=state)NotifyProgressionUi();
 return ProgressionPython.boolean(1);
}
static ProgressionPyObject* LoadoutGrantPy(ProgressionPyObject*,ProgressionPyObject* args){
 int epoch,team,slots,classes;const char* names=0;
 if(!ProgressionPython.parse(args,"iiiis",&epoch,&team,&slots,&classes,&names))return 0;
 bool ok=PublishGrant(epoch,team,slots,classes,names);
 if(ok)NotifyProgressionUi();
 return ProgressionPython.boolean(ok);
}
static ProgressionPyObject* RuleFeedbackPy(ProgressionPyObject*,ProgressionPyObject* args){
 int kind,line,elapsed,duration,kills,target,flags;
 if(!ProgressionPython.parse(args,"iiiiiii",&kind,&line,&elapsed,&duration,&kills,&target,&flags))return 0;
 if(kind<0||kind>2||line< -1||elapsed<0||duration<0||kills<0||target<0||flags<0||flags>7)
  return ProgressionPyError("invalid rule feedback");
 bool changed=_InterlockedExchange(&RuleLines[kind],line)!=line;
 if(kind==0){
  int counters[]={elapsed,duration,kills,target,flags};
  for(U i=0;i<5;++i)if(_InterlockedExchange(&RuleProgress[i],counters[i])!=counters[i])changed=true;
 }
 if(changed){_InterlockedExchange(&RuleFeedbackDirty,1);NotifyProgressionUi();}
 return ProgressionPython.boolean(1);
}
static ProgressionPyObject* GrantTimePy(ProgressionPyObject*,ProgressionPyObject* args){
 int epoch,seconds;
 if(!ProgressionPython.parse(args,"ii",&epoch,&seconds))return 0;
 if((U)epoch!=Progression.epoch||seconds< -1||seconds>86400)return ProgressionPython.boolean(0);
 GrantSeconds=seconds;return ProgressionPython.boolean(1);
}
static ProgressionPyMethod ProgressionPythonMethods[17]={};
extern "C" __declspec(dllexport) U __cdecl CustomKitP349InitPythonBridge(void* module,void* resolver){
 if(!module||!resolver)return 0;
 typedef void* (__stdcall* Resolve)(void*,const char*);
 Resolve proc=(Resolve)resolver;ProgressionPythonApi api;
 api.initModule=(decltype(api.initModule))proc(module,"Py_InitModule4");
 api.parse=(decltype(api.parse))proc(module,"PyArg_ParseTuple");api.build=(decltype(api.build))proc(module,"Py_BuildValue");
 api.boolean=(decltype(api.boolean))proc(module,"PyBool_FromLong");api.integer=(decltype(api.integer))proc(module,"PyInt_FromLong");
 api.list=(decltype(api.list))proc(module,"PyList_New");api.setItem=(decltype(api.setItem))proc(module,"PyList_SetItem");api.decref=(decltype(api.decref))proc(module,"Py_DecRef");
 api.error=(decltype(api.error))proc(module,"PyErr_SetString");api.initialized=(decltype(api.initialized))proc(module,"Py_IsInitialized");api.version=(decltype(api.version))proc(module,"Py_GetVersion");
 ProgressionPyObject** value=(ProgressionPyObject**)proc(module,"PyExc_ValueError");ProgressionPyObject** runtime=(ProgressionPyObject**)proc(module,"PyExc_RuntimeError");
 if(!api.initModule||!api.parse||!api.build||!api.boolean||!api.integer||!api.list||!api.setItem||!api.error||!api.initialized||!api.version||!value||!runtime){
  if(api.error&&api.initialized&&api.initialized()&&runtime&&*runtime)api.error(*runtime,"BF2OE Python rules bridge is missing a required CPython export.");
  return 0;
 }
 if(!api.initialized()||!*value||!*runtime)return 0;
 const char* version=api.version();if(!version){api.error(*runtime,"BF2OE Python rules bridge could not read the interpreter version.");return 0;}
 const size_t versionLength=strlen(version);
 const bool legacy23=versionLength>=4&&version[0]=='2'&&version[1]=='.'&&version[2]=='3'&&version[3]=='.';
 const bool fork27=versionLength>=7&&version[0]=='2'&&version[1]=='.'&&version[2]=='7'&&version[3]=='.'&&version[4]=='1'&&version[5]=='2'&&version[6]=='+';
 // Py_InitModule4 below performs CPython's API_VERSION 1012 check. The fork
 // exports Py_DecRef; stock BF2 2.3 does not, so only that exact line uses the
 // documented release-build Py_DECREF prefix fallback above.
 if(!legacy23&&!fork27){api.error(*runtime,"BF2OE Python rules require retail 2.3 or the BF2 CPython 2.7.12+ fork (API 1012); this interpreter is unsupported.");return 0;}
 if(!api.decref){if(!legacy23){api.error(*runtime,"BF2OE Python 2.7 rules bridge requires the fork's Py_DecRef export.");return 0;}api.decref=ProgressionPyLegacyDecref;}
 api.valueError=value;api.runtimeError=runtime;ProgressionPython=api;
 BotHistory.clear();TravelerHistory.clear(); // successful interpreter/session initialization boundary
 // The static method storage outlives all created PyCFunctions. Rebuild entries
 // for each init; no module or interpreter object survives Py_Finalize here.
 ProgressionPythonMethods[0]={"snapshot",ProgressionPySnapshot,1,"Read scalar progression state."};
 ProgressionPythonMethods[1]={"configure",ProgressionPyConfigure,1,"Configure from the owned progression config."};
 ProgressionPythonMethods[2]={"reset",ProgressionPyReset,1,"Reset current-round local progression."};
 ProgressionPythonMethods[3]={"match",ProgressionPyMatch,1,"Match cached current Kit and unambiguous event-source slot metadata."};
 ProgressionPythonMethods[4]={"publish",ProgressionPyPublish,1,"Publish one sequenced verified local kill."};
 ProgressionPythonMethods[5]={"fail",ProgressionPyFail,1,"Keep enabled progression closed after a rule error."};
 ProgressionPythonMethods[6]={"traveler_context",TravelerPyContext,1,"Read cached current-Kit class without a primary-weapon filter."};
 ProgressionPythonMethods[7]={"traveler_event",TravelerPyEvent,1,"Publish a Traveler kill and optionally queue one live-receive ticket."};
 ProgressionPythonMethods[8]={"traveler_commit",TravelerPyCommit,1,"Consume one ticket from the deferred simulation Timer callback."};
 ProgressionPythonMethods[9]={"traveler_cancel",TravelerPyCancel,1,"Cancel one queued ticket without changing equipment or kill counts."};
 ProgressionPythonMethods[10]={"traveler_status",TravelerPyStatus,1,"Read Traveler counters and rejection reasons; no game pointers or mutation."};
 ProgressionPythonMethods[11]={"selection_history_reset",SelectionHistoryPyReset,1,"Clear successful draw histories on connection/round boundary."};
 ProgressionPythonMethods[12]={"loadout_access",LoadoutAccessPy,1,"Set the round loadout launcher state."};
 ProgressionPythonMethods[13]={"loadout_grant",LoadoutGrantPy,1,"Replace additive round grants."};
 ProgressionPythonMethods[14]={"rule_feedback",RuleFeedbackPy,1,"Update launcher progress or a rule error line."};
 ProgressionPythonMethods[15]={"grant_time",GrantTimePy,1,"Set duration for a reward notice."};
 ProgressionPythonMethods[16]={0,0,0,0};
 // This call-site marker lets targeted release checks distinguish a rebuilt
 // fork-capable bridge from an older 2.3-only template. Source checks alone
 // cannot establish which bridge is present in a deployed BF2.exe.
 return ProgressionPython.initModule("bf2oe_native",ProgressionPythonMethods,"BF2OE local custom-loadout progression. BF2OE.CKPY.FORK27.API1012.REV1",0,ProgressionPythonApiVersion)!=0;
}
