// P3: selections are names plus current-round provenance, never template pointers.
struct Choice {U team,position,slot,level;char name[64];};
struct EditorStats {
 U magic,version,generation,team,position,view,page,filtered,draftCount,savedCount,saves,picks,rejected,resets;
 U receiveCalls,localReceives,prepared,extrasMade,rebuilds,selectedAdmitted,otherDenied,originalFallback,busy,capacity;
 U lastActor,lastLocalActor,lastKit,lastReason;char savedNames[9][64],lastTarget[64],lastKitName[64];
};
extern "C" {
 
 __declspec(dllexport) EditorStats CustomKitP349EditorTrace={0x3354494b,1};
}
static_assert(sizeof(EditorStats)==816,"P3 capture ABI");
static Choice Saved[9]={},VisibleChoices[8]={},SavedContexts[14][9]={};
static U SavedContextGeneration=0;
struct DeploymentStatus {U revision,failed,pending,unavailable,creation,confirmed,receiveFailed;};
static DeploymentStatus Deployments[14]={};
static U editorContext(){return (CustomKitP349EditorTrace.team-1)*7+CustomKitP349EditorTrace.position;}
static bool failedSlot(U slot){U context=editorContext();return context<14&&slot<=8&&(Deployments[context].failed&(1u<<slot))!=0;}

static U* Filtered=0;static U FilteredCapacity=0,VisibleGen=0,VisibleTeam=0,VisiblePosition=0;
// Indices only. A directory rebuild may replace rows within the same map.
struct EditorListKey {
 U generation,builds,team,position,slot,ticket;
 bool matches(const EditorListKey& other)const{
  return ticket&&ticket==other.ticket&&generation==other.generation&&builds==other.builds&&
         team==other.team&&position==other.position&&slot==other.slot;
 }
};
static EditorListKey FilterKey={};
static U CachedCount=0,SidebarRows[9]={};
static void ResetDirectoryFilter(){FilterKey.ticket=0;kitFree(Filtered);Filtered=0;FilteredCapacity=0;}
static bool reserveFiltered(U required){
 if(required<=FilteredCapacity)return true;if(required>0xffffffffu/(4*sizeof(U))){++CustomKitP349DirectoryTrace.overflow;return false;}
 void* memory=kitReallocate(Filtered,required*4*sizeof(U));if(!memory){++CustomKitP349DirectoryTrace.overflow;return false;}
 Filtered=(U*)memory;FilteredCapacity=required;return true;
}
// Private diagnostic ABI; no new equipment admission rule or input hook.
struct ClickStats {U magic,version,attempts,accepted,rejected,lastReason,lastIndex,lastView,visibleGeneration,currentGeneration,renderErrors,renderReady;};
extern "C" __declspec(dllexport) ClickStats CustomKitP349ClickTrace={0x314c434b,1};
static_assert(sizeof(ClickStats)==48,"Kit click diagnostic ABI");
static U ExtraCount=0,ActiveKit=0,ActiveId=0,ActiveHead=0,ActiveTemp=0,ActiveGeneration=0;
static U ActiveUnlockPolicyTicket=0;
static bool ActiveBotRandomPolicy=false;
static bool ActiveUnlockPolicyTicketCurrent(U ticket,U kit){
 // The independent ticket is scoped to the exact active Bot Kit. Traveler
 // preparations for the local Kit and every human/mode1 path retain the
 // progression-aware ticket even if a native call re-enters another feature.
 return ActiveBotRandomPolicy&&kit&&kit==ActiveKit?UnlockPolicyStaticTicketCurrent(ticket):UnlockPolicyTicketCurrent(ticket);
}
static U SelectedItems[9]={};static bool ReceiveBusy=false;
#include "extra_diagnostic.hpp"
struct Extra {U kit,id,temp,head,item,target,node,generation,itemId,retirementUncertain;::NativeIdentityCell owner;};
static Extra* Extras=0;
static U ExtraCapacity=0,ExtraPending=0;
// Reserve before calling the engine. Nested creation must leave space for
// every outstanding receive, even if a destructor runs during creation.
struct ExtraReservation {
 bool held;
 ExtraReservation():held(false){
  if(ExtraCount+ExtraPending>=ExtraCapacity){
   const U limit=0xffffffffu/sizeof(Extra);
   if(ExtraCapacity>=limit)return;
   U next=ExtraCapacity?(ExtraCapacity>limit/2?limit:ExtraCapacity*2):64;
   void* memory=kitReallocate(Extras,next*sizeof(Extra));if(!memory)return;
   Extras=(Extra*)memory;ExtraCapacity=next;
  }
  ++ExtraPending;held=true;
 }
 ~ExtraReservation(){if(held)--ExtraPending;}
};
static void ExtraDiagnosticEvent(U kind,U phase,U kit,U head,U node,U item,U target,U observedProxyObject=0,U source=0,U currentId=0,U currentTemp=0){
 ExtraDiagnostic::Record r={};r.kind=kind;r.phase=phase;r.source=source;r.id=currentId;r.temp=currentTemp;r.kit=kit;r.head=head;r.node=node;r.item=item;r.target=target;r.count=ExtraCount;
 r.selected1=SelectedItems[1];r.selected2=SelectedItems[2];r.selected3=SelectedItems[3];
 for(U i=0;i<ExtraCount;++i){const Extra& e=Extras[i];if(e.kit==kit&&e.item==item&&(!node||e.node==node)){r.id=e.id;r.temp=e.temp;r.head=e.head;r.node=e.node;r.itemId=e.itemId;r.proxy=(U)e.owner.proxy;r.proxyObject=observedProxyObject;break;}}
 ExtraDiagnostic::emit(r);
}
struct LifecycleStats {U magic,version,checks,stale,erased,dropped,rejected,lastKit,lastOldId,lastNewId,lastItem,lastNode,lastActor;};
extern "C" __declspec(dllexport) LifecycleStats CustomKitP349LifecycleTrace={0x3646494b,1};
static_assert(sizeof(LifecycleStats)==52,"Kit retirement capture ABI");
// Retain only the canonical proxy cell, not the engine object. Stock 7207B0 /
// 720819 nulls proxy+4 on identity renewal too; retained proxies do not prove death.
// Never read a historical Kit to decide whether its record has expired.
static void eraseExtraRecord(U index){
 ::NativeIdentityClear(Extras[index].owner);--ExtraCount;
 if(index<ExtraCount)Extras[index]=Extras[ExtraCount];
 fillBytes(&Extras[ExtraCount],0,sizeof(Extra));
}
// Identity invalidation also occurs on pool renewal (720819), not just death.
// Keep provenance until a trusted current Kit can remove its exact old tree key,
// or the concrete Kit destructor notifies us. Never dereference a historical Kit.
static void pruneDestroyedExtras(){
 // Identity renewal alone cannot retire an entry. Release idle storage only
 // at a lifecycle boundary, never invalidate live records on map reset.
 if(!ExtraCount&&!ExtraPending&&ExtraCapacity>256){kitFree(Extras);Extras=0;ExtraCapacity=0;}
}
extern "C" __declspec(dllexport) void __cdecl CustomKitP349OnKitDestruct(U kit){
 if(!kit)return;
 for(U i=0;i<ExtraCount;){const Extra& e=Extras[i];if(e.kit!=kit){++i;continue;}
  ExtraDiagnosticEvent(ExtraDiagnostic::Drop,3,e.kit,e.head,e.node,e.item,e.target);
  eraseExtraRecord(i);++CustomKitP349LifecycleTrace.dropped;
 }
}

struct ExtraOwnerLease {
 ::NativeIdentityCell owner;
 ExtraOwnerLease(){fillBytes(&owner,0,sizeof(owner));}
 ~ExtraOwnerLease(){::NativeIdentityClear(owner);}
};
static void nameCopy(char* dst,const char* src){for(U i=0;i<64;i++){dst[i]=src[i];if(!src[i])return;}dst[63]=0;}
static U choiceCount(Choice* choices){U count=0;for(U i=1;i<=8;i++)if(choices[i].name[0])++count;return count;}
static void ClearWorkingChoices(){fillBytes(Saved,0,sizeof(Saved));fillBytes(VisibleChoices,0,sizeof(VisibleChoices));fillBytes(CustomKitP349EditorTrace.savedNames,0,sizeof(CustomKitP349EditorTrace.savedNames));CustomKitP349EditorTrace.draftCount=CustomKitP349EditorTrace.savedCount=0;VisibleGen=0;}
static void StoreChoices(U slot){
 FilterKey.ticket=0;
 if(CustomKitP349EditorTrace.generation&&CustomKitP349EditorTrace.generation==SavedContextGeneration&&CustomKitP349EditorTrace.team>=1&&CustomKitP349EditorTrace.team<=2&&CustomKitP349EditorTrace.position<7)
 {
  U context=editorContext();DeploymentStatus& state=Deployments[context];
  // A reset is still a plan change. Do not invent work for untouched slots,
  // or lose an earlier single-slot reset when the player resets the rest.
  U changed=0;
  for(U i=1;i<=8;++i)if((!slot||slot==i)&&(Saved[i].name[0]||SavedContexts[context][i].name[0]))changed|=1u<<i;
  ++state.revision;state.pending|=changed;
  state.failed&=~changed;state.unavailable&=~changed;state.creation&=~changed;
  state.confirmed&=~changed;state.receiveFailed&=~changed;
  copyBytes(SavedContexts[context],Saved,sizeof(Saved));
 }
}
static void ClearChoices(){ClearWorkingChoices();StoreChoices(0);}
static void ResetEditor(){ResetInteraction(ProbeResetEditor);ClearWorkingChoices();fillBytes(SavedContexts,0,sizeof(SavedContexts));SavedContextGeneration=0;CustomKitP349EditorTrace.generation=0;CustomKitP349EditorTrace.team=0;CustomKitP349EditorTrace.position=0;CustomKitP349EditorTrace.view=0;CustomKitP349EditorTrace.page=0;++CustomKitP349EditorTrace.resets;pruneDestroyedExtras();ActiveKit=0;ActiveUnlockPolicyTicket=0;ActiveBotRandomPolicy=false;fillBytes(SelectedItems,0,sizeof(SelectedItems));}
static U currentPlayer(){U manager=*(U*)0xa08f60;if(!manager)return 0;typedef U (__thiscall* Get)(U);U player=((Get)field(field(manager,0),0x30))(manager);return player&&field(player,0)==0x8ac530?player:0;}
static bool localContext(U* team,U* position,U* actor){
 U player=currentPlayer();if(!player)return false;
 if(field(0x8ac530,0xe4)!=0x504ac0||field(0x8ac530,0x16c)!=0x6a5f50||field(0x8ac530,0x44)!=0x4fdbf0)return false;
 typedef U (__thiscall* Get)(U);*team=((Get)0x504ac0)(player);*position=((Get)0x6a5f50)(player);
 if(actor)*actor=((Get)0x4fdbf0)(player);
 return *team>=1&&*team<=2&&*position<7;
}
static bool syncEditor(){
 U team=0,pos=0;if(!CustomKitP349Enabled||!CustomKitP349ExternalTrace.ready||!CustomKitP349ExternalTrace.generation||!localContext(&team,&pos,0))return false;
 if(SavedContextGeneration!=CustomKitP349ExternalTrace.generation){fillBytes(Deployments,0,sizeof(Deployments));fillBytes(SavedContexts,0,sizeof(SavedContexts));SavedContextGeneration=CustomKitP349ExternalTrace.generation;}
 bool changed=CustomKitP349EditorTrace.generation!=CustomKitP349ExternalTrace.generation||CustomKitP349EditorTrace.team!=team||CustomKitP349EditorTrace.position!=pos;
 if(changed){ClearWorkingChoices();ResetInteraction(ProbeResetContext);CustomKitP349EditorTrace.view=0;CustomKitP349EditorTrace.page=0;++CustomKitP349EditorTrace.resets;}
 CustomKitP349EditorTrace.generation=CustomKitP349ExternalTrace.generation;CustomKitP349EditorTrace.team=team;CustomKitP349EditorTrace.position=pos;
 if(changed){copyBytes(Saved,SavedContexts[(team-1)*7+pos],sizeof(Saved));CustomKitP349EditorTrace.savedCount=choiceCount(Saved);for(U slot=1;slot<=8;slot++)nameCopy(CustomKitP349EditorTrace.savedNames[slot],Saved[slot].name);}
 return refreshKitName(team,pos)!=0;
}
static U checkedKit(U team,U position){return refreshKitName(team,position);}
static bool vectorBounds(U temp,U* begin,U* end){*begin=field(temp,0x21c);*end=field(temp,0x220);return (!*begin&&*end==*begin)||(*begin&&*end>=*begin&&(*end-*begin)%4==0);}
static U findLink(U parent,const char* name){U begin,end;if(!vectorBounds(parent,&begin,&end))return 0;for(U at=begin;at<end;at+=4){U link=field(at,0);char child[64];if(link&&copyString((Str*)(link+4),child,64)&&equals(child,name))return link;}return 0;}
static U defaultLink(U root,U slot){U begin,end;if(!vectorBounds(root,&begin,&end))return 0;for(U at=begin;at<end;at+=4){U link=field(at,0);char child[64];if(!link||!copyString((Str*)(link+4),child,64)||!safeName(child))continue;U target=lookupTemplate(child);typedef U (__thiscall* Type)(U);if(target&&templateName(target,child)&&((Type)field(field(target,0),0x10))(target)==*(U*)0x91c250&&field(target,0x270)==slot)return link;}return 0;}
static bool poolAllows(U sourceTeam,U sourcePosition,U destinationTeam,U destinationPosition){
 if(sourceTeam<1||sourceTeam>2||sourcePosition>6||destinationTeam<1||destinationTeam>2||destinationPosition>6)return false;
 if(RuntimeConfig.magic!=0x32434642||RuntimeConfig.version!=RuntimeConfigVersion||RuntimeConfig.customKitIncludeEnemyEquipment>1||RuntimeConfig.customKitRestrictClass>1)return false;
 return (RuntimeConfig.customKitIncludeEnemyEquipment||sourceTeam==destinationTeam)&&(!RuntimeConfig.customKitRestrictClass||sourcePosition==destinationPosition);
}
static bool resolveChoice(Choice* choice,U destinationTeam,U destinationPosition,U* target,U* link){
 if(!choice->name[0]||!safeName(choice->name)||!choice->slot||choice->slot>8||choice->position>6||choice->team<1||choice->team>2||choice->level>64)return false;
 if(!poolAllows(choice->team,choice->position,destinationTeam,destinationPosition))return false;
 U policyTicket=UnlockPolicyTicket();if(!policyTicket||!UnlockPolicyAllows(choice->name,destinationTeam,destinationPosition)||!ProgressionAllows(destinationTeam,destinationPosition,choice->slot,choice->level,choice->name))return false;
 U root=checkedKit(choice->team,choice->position);if(!root)return false;
 U found=lookupTemplate(choice->name);typedef U (__thiscall* Type)(U);
 if(!found||!templateName(found,choice->name)||((Type)field(field(found,0),0x10))(found)!=*(U*)0x91c250||field(found,0x270)!=choice->slot)return false;
 if(!choice->level){*link=findLink(root,choice->name);if(!*link)return false;*target=found;return UnlockPolicyTicketCurrent(policyTicket);}
 U begin,end;if(!vectorBounds(root,&begin,&end))return false;
 for(U at=begin;at<end;at+=4){U outer=field(at,0);char name[64];if(!outer||!copyString((Str*)(outer+4),name,64)||!safeName(name))continue;U container=lookupTemplate(name);
  if(!container||!templateName(container,name)||((Type)field(field(container,0),0x10))(container)!=*(U*)0x91c300||field(container,0x240)!=choice->level)continue;
  if(!(CustomKitOwnsUnlocks()&&ProgressionAllows(destinationTeam,destinationPosition,choice->slot,choice->level,choice->name))&&containerEligibility(root,choice->team,choice->position,choice->level)!=4)continue;
  *link=findLink(container,choice->name);if(*link){*target=found;return UnlockPolicyTicketCurrent(policyTicket);}
 }return false;
}
static bool visibleRow(DirectoryRow* row,U slot){return row&&poolAllows(row->team,row->kit,CustomKitP349EditorTrace.team,CustomKitP349EditorTrace.position)&&row->slot==slot&&row->type==*(U*)0x91c250&&(row->status==0||row->status==2)&&row->level<=64&&safeName(row->name);}
static void rowChoice(DirectoryRow* row,Choice* choice){choice->team=row->team;choice->position=row->kit;choice->slot=row->slot;choice->level=row->level;nameCopy(choice->name,row->name);}
// A saved name can come from multiple kits. Retry only that exact slot/name,
// validating the alternate source under the same static and progression rules.
static bool resolveSaved(Choice* saved,U team,U position,U* target,U* link){
 if(resolveChoice(saved,team,position,target,link))return true;
 if(!saved->name[0]||!UnlockPolicyAllows(saved->name,team,position))return false;
 bool outer=directoryReadLive();DirectoryReadBorrow borrow;if(!outer&&!borrow.live())return false;
 U ticket=UnlockPolicyTicket();if(!ticket)return false;
 for(U i=0;i<CustomKitP349DirectoryTrace.count&&directoryReadLive();++i){
  DirectoryRow* row=&CustomKitP349DirectoryTrace.rows[i];
  if(row->slot!=saved->slot||!equals(row->name,saved->name)||row->type!=*(U*)0x91c250||
     (row->status!=0&&row->status!=2))continue;
  Choice alt={};rowChoice(row,&alt);
  if(resolveChoice(&alt,team,position,target,link))return directoryReadLive()&&UnlockPolicyTicketCurrent(ticket);
 }
 return false;
}
static bool allowedRow(DirectoryRow* row,U slot){
 if(!visibleRow(row,slot))return false;Choice choice={};rowChoice(row,&choice);U target=0,link=0;
 return resolveChoice(&choice,CustomKitP349EditorTrace.team,CustomKitP349EditorTrace.position,&target,&link);
}
static void filterEditorRows(U slot){
 U size=CustomKitP349DirectoryTrace.count;
 if(!size||!reserveFiltered(size))return;
 // One allocation: output indices, admission flags and a half-full name
 // table. Reuse the table for stable merge sorting after deduplication.
 U* allowed=Filtered+size;U* table=allowed+size;U buckets=size*2;
 fillBytes(table,0,buckets*sizeof(U));
 DirectoryRow* rows=CustomKitP349DirectoryTrace.rows;
 U count=0;
 for(U i=0;i<size;++i){
  DirectoryRow* row=&rows[i];if(!visibleRow(row,slot))continue;
  U at=atlasHash(row->name)%buckets;
  while(table[at]&&!equals(rows[Filtered[table[at]-1]].name,row->name)){
   if(++at==buckets)at=0;
  }
  // Keep the first eligible source, or the first locked one if none qualify.
  if(table[at]&&allowed[Filtered[table[at]-1]])continue;
  allowed[i]=allowedRow(row,slot);
  if(!table[at]){Filtered[count]=i;table[at]=++count;}
  else if(allowed[i])Filtered[table[at]-1]=i;
 }
 U* src=Filtered;U* dst=table;
 for(U width=1;width<count;width*=2){
  for(U start=0;start<count;start+=2*width){
   U mid=start+width<count?start+width:count,end=mid+width<count?mid+width:count;
   U left=start,right=mid;
   for(U out=start;out<end;++out){
    bool takeLeft=right==end;
    if(left<mid&&right<end){
     U a=src[left],b=src[right];
     takeLeft=allowed[a]!=allowed[b]?allowed[a]>allowed[b]:compareEquipmentNames(rows[a].name,rows[b].name)<=0;
    }
    dst[out]=takeLeft?src[left++]:src[right++];
   }
  }
  U* swap=src;src=dst;dst=swap;
 }
 if(src!=Filtered)copyBytes(Filtered,src,count*sizeof(U));
 CustomKitP349EditorTrace.filtered=count;
}
static bool HasSavedPrimary(U team){if(team<1||team>2)return false;for(U pos=0;pos<7;pos++)if(SavedContexts[(team-1)*7+pos][3].name[0])return true;return false;}
static void refreshStockIcons(){U registry=*(U*)0x98734c;if(!registry)return;typedef void (__thiscall* Refresh)(U,U);((Refresh)field(field(registry,0),0x88))(registry,CustomKitP349EditorTrace.team);}
#include "catalog_overrides.hpp"
#include "loadout_browser.hpp"
static char VisibleCodes[8][64]={};
static void exportCatalog();
static bool browserCommand(const char*);
static void indexSidebar(){
 fillBytes(SidebarRows,0,sizeof(SidebarRows));
 for(U i=0;i<CustomKitP349DirectoryTrace.count;++i){
  DirectoryRow& row=CustomKitP349DirectoryTrace.rows[i];U slot=row.slot;
  if(!slot||slot>8||row.type!=*(U*)0x91c250)continue;
  const Choice& c=Saved[slot];
  if(SidebarRows[slot]&&(!c.name[0]||row.team!=c.team||row.kit!=c.position||row.level!=c.level))continue;
  bool match=c.name[0]?(equals(row.name,c.name)&&allowedRow(&row,slot)):
   (row.team==CustomKitP349EditorTrace.team&&row.kit==CustomKitP349EditorTrace.position&&!row.level);
  if(match)SidebarRows[slot]=i+1;
 }
}
static void showEditorBody(U direction){
 if(DirectoryBusy||DirectoryBorrowDepth||DirectoryResetPending)return;
 if(!syncEditor()){uiLine("hudBuilder.setActiveObject CKXPPanel CKXPMessageTextNode");uiLine("hudBuilder.setTextNodeString \"Select a team and class in the native spawn menu first\"");RenderUiRules(false);return;}
 if(!CustomKitP349EditorTrace.view)openSlot(3);
 if(!WheelRendering||CustomKitP349DirectoryTrace.generation!=CustomKitP349ExternalTrace.generation)CustomKitP349CollectDirectory();DirectoryReadBorrow borrow;if(!borrow.live())return;exportCatalog();if(!borrow.live())return;CustomKitP349EditorTrace.filtered=0;
 EditorListKey key={CustomKitP349DirectoryTrace.generation,CustomKitP349DirectoryTrace.builds,
  CustomKitP349EditorTrace.team,CustomKitP349EditorTrace.position,CustomKitP349EditorTrace.view,UnlockPolicyTicket()};
 bool reuse=WheelRendering&&key.slot&&key.matches(FilterKey);
 FilterKey.ticket=0;
 if(!reuse)indexSidebar();
 if(reuse)CustomKitP349EditorTrace.filtered=CachedCount;
 else{filterEditorRows(key.slot);refineList(key.slot);}
 U max=CustomKitP349EditorTrace.filtered>8?CustomKitP349EditorTrace.filtered-8:0;
 if(direction==1)EditorOffset+=8;
 if(direction==2)EditorOffset=EditorOffset>8?EditorOffset-8:0;
 if(EditorOffset>max)EditorOffset=max;
 CustomKitP349EditorTrace.page=EditorOffset/8;
 browsing().offset=EditorOffset;browsing().visited=true;
 U renderErrors=CustomKitP349UiLineTrace.errors;VisibleGen=0;VisibleTeam=CustomKitP349EditorTrace.team;VisiblePosition=CustomKitP349EditorTrace.position;CustomKitP349ClickTrace.renderReady=0;
 for(U i=0;i<8;i++){
  DirectoryRow* row=0;TextBuffer caption;bool selectable=false;
  U at=EditorOffset+i;VisibleChoices[i]=Choice();VisibleCodes[i][0]=0;
  if(at<CustomKitP349EditorTrace.filtered){
   row=&CustomKitP349DirectoryTrace.rows[Filtered[at]];
   equipmentDisplayName(&caption,row,36);selectable=allowedRow(row,key.slot);
   nameCopy(VisibleCodes[i],row->name);
   if(selectable)rowChoice(row,&VisibleChoices[i]);
  }else caption.add("-");
  if(!borrow.live())return;
  TextBuffer active;active.add("hudBuilder.setActiveObject CKXPPanel CKXPRow");active.number(i);active.add("TextNode");if(!uiLine(active.b)||!borrow.live())return;
  TextBuffer text;text.add("hudBuilder.setTextNodeString \"");text.add(caption.b);text.add("\"");if(!text.ok||!uiLine(text.b)||!borrow.live())return;ShowRowIcon(i,row);if(!borrow.live())return;if(!renderRowInteraction(i,row,selectable))return;if(!borrow.live())return;
 }
 renderInteraction(!reuse);if(!borrow.live())return;
 CustomKitP349ClickTrace.renderErrors=CustomKitP349UiLineTrace.errors-renderErrors;
 // Publish only a complete render under a stable custom unlock policy.
 if(!CustomKitP349ClickTrace.renderErrors&&key.slot&&CustomKitOwnsUnlocks()&&
    UnlockPolicyTicketCurrent(key.ticket)&&FilteredCapacity>=CustomKitP349DirectoryTrace.count){
  FilterKey=key;CachedCount=CustomKitP349EditorTrace.filtered;
 }
 VisibleGen=CustomKitP349EditorTrace.generation;CustomKitP349ClickTrace.renderReady=1;
}
static const char* currentSlotState(U slot);
static const char* slotState(U slot){
 if(!slot||slot>8||editorContext()>=14)return "";
 const DeploymentStatus& d=Deployments[editorContext()];U bit=1u<<slot;
 if(!Saved[slot].name[0]){
  if(d.receiveFailed&bit)return "Retry default";
  return (d.pending&bit)?"Default next":"Default";
 }
 if(!SidebarRows[slot]){
  U team=CustomKitP349EditorTrace.team,pos=CustomKitP349EditorTrace.position;
  if(!UnlockPolicyTicket())return "Checking";
  if(!UnlockPolicyAllows(Saved[slot].name,team,pos))return "Condition";
  bool locked=false;
  for(U i=0;i<CustomKitP349DirectoryTrace.count;++i){
   DirectoryRow& row=CustomKitP349DirectoryTrace.rows[i];
   if(!visibleRow(&row,slot)||!equals(row.name,Saved[slot].name))continue;
   if(ProgressionAllows(team,pos,slot,row.level,row.name))return "Missing";
   locked=true;
  }
  return locked?"Locked":"Missing";
 }
 if(d.pending&bit)return "Next spawn";
 if(d.creation&bit)return "Create failed";
 if(d.unavailable&bit)return "Rejected";
 if(d.receiveFailed&bit)return "Receive failed";
 if(d.failed&bit)return "Unconfirmed";
 const char* live=currentSlotState(slot);
 return live?live:((d.confirmed&bit)?"Last applied":"Saved");
}
static void showEditor(U direction){showEditorBody(direction);RefreshEditorClip();MouseProbeWrite(ProbeState,ProbeAccepted,0,0,0,0,0,0,0,0,false);}
static bool HandleEditorCommand(const char* text){
 if(!CustomKitP349Enabled)return false;
 if(accessLocked()&&!equals(text,"__ckxp_close")&&!equals(text,"__ckxp_line_ack")){
  // open.con changes stock visibility before sending its command. Undo a
  // stale open even if a round reset raced the launcher click.
  if(equals(text,"__ckxp_open"))uiLine("run /Menu/BF2OECKXP/ui/actions/close.con");
  return unlockPolicyPrefix(text,"__ckxp_");
 }
 if(equals(text,"__ckxp_close")){ResetInteraction(ProbeCloseCommand);++CustomKitP349ExternalTrace.closed;updateToggle();return true;}
 if(DirectoryBusy||DirectoryBorrowDepth||DirectoryResetPending)return false;
 if(browserCommand(text))return true;
 if(equals(text,"__ckxp_toggle")){uiLine(EditorOpen?"run /Menu/BF2OECKXP/ui/actions/close.con":"run /Menu/BF2OECKXP/ui/actions/open.con");return true;}
 if(equals(text,"__ckxp_open")){ResetInteraction(ProbeOpenCommand);++CustomKitP349ExternalTrace.opens;if(!syncEditor()){showEditor(0);return true;}if(HasSavedPrimary(CustomKitP349EditorTrace.team))refreshStockIcons();openSlot(3);showEditor(0);EditorOpen=true;CustomKitP349InteractionTrace.opened=1;updateToggle();RefreshEditorClip();MouseProbeWrite(ProbeState,ProbeOpenCommand,0,0,0,0,0);return true;}
 if(!EditorOpen)return false;
 if(equals(text,"__ckxp_reset")){if(syncEditor()){ClearChoices();refreshStockIcons();showEditor(0);}return true;}
 if(equals(text,"__ckxp_first")||equals(text,"__ckxp_last")){if(syncEditor()){EditorOffset=equals(text,"__ckxp_first")?0:(CustomKitP349EditorTrace.filtered>8?CustomKitP349EditorTrace.filtered-8:0);WheelRemainder=0;showEditor(0);}return true;}
 for(U slot=1;slot<=8;slot++){char command[]="__ckxp_slot1";command[11]=(char)('0'+slot);if(equals(text,command)){if(syncEditor()){openSlot(slot);EditorOpen=true;showEditor(0);}return true;}}
 if(equals(text,"__ckxp_next")){showEditor(1);return true;}if(equals(text,"__ckxp_prev")){showEditor(2);return true;}
 if(equals(text,"__ckxp_back")){if(EditorOpen&&syncEditor()){openSlot(3);showEditor(0);}return true;}
 for(U index=0;index<8;index++){char token[]="__ckxp_pick0";token[11]=(char)('0'+index);if(!equals(text,token))continue;
  U oldGen=VisibleGen,oldTeam=VisibleTeam,oldPos=VisiblePosition;Choice choice=VisibleChoices[index];U view=CustomKitP349EditorTrace.view;
  ++CustomKitP349ClickTrace.attempts;CustomKitP349ClickTrace.lastIndex=index;CustomKitP349ClickTrace.lastView=view;CustomKitP349ClickTrace.visibleGeneration=oldGen;CustomKitP349ClickTrace.currentGeneration=CustomKitP349ExternalTrace.generation;CustomKitP349ClickTrace.lastReason=0;
  if(!syncEditor()||oldGen!=CustomKitP349EditorTrace.generation||oldTeam!=CustomKitP349EditorTrace.team||oldPos!=CustomKitP349EditorTrace.position){++CustomKitP349EditorTrace.rejected;++CustomKitP349ClickTrace.rejected;CustomKitP349ClickTrace.lastReason=1;showEditor(0);return true;}
  if(!EditorOpen||!view)return true;
  SearchEditing=false;
  {U target,link;if(choice.slot==view&&resolveChoice(&choice,CustomKitP349EditorTrace.team,CustomKitP349EditorTrace.position,&target,&link)){Saved[view]=choice;StoreChoices(view);if(!browsing().unpinned)EditorOffset=0;CustomKitP349EditorTrace.savedCount=choiceCount(Saved);++CustomKitP349EditorTrace.saves;nameCopy(CustomKitP349EditorTrace.savedNames[view],choice.name);refreshStockIcons();++CustomKitP349EditorTrace.picks;++CustomKitP349ClickTrace.accepted;}else {++CustomKitP349EditorTrace.rejected;++CustomKitP349ClickTrace.rejected;CustomKitP349ClickTrace.lastReason=choice.slot!=view?2:3;}}
  showEditor(0);return true;
 }return false;
}

struct InventoryWalkNode {U node,previous;};
static U directItem(U kit,U target,U diagnosticSource=0){
 U head=field(kit,0x170);if(!head)return 0;
 const U none=0xffffffffu,limit=0xffffffffu/sizeof(InventoryWalkNode);
 InventoryWalkNode* walk=0;U capacity=0,count=0,stack=none,node=field(head,4),result=0;bool valid=true;
 // Keep the native pointer-key in-order search and first-match behavior. The
 // visited entries also link the traversal stack, so neither has a64-node cap.
 while(node!=head||stack!=none){
  while(node&&node!=head){
   for(U i=0;i<count;++i)if(walk[i].node==node){valid=false;break;}
   if(!valid||*(B*)(node+0x15)){valid=false;break;}
   if(count==capacity){
    if(count>=limit){++CustomKitP349EditorTrace.capacity;valid=false;break;}
    U next=capacity?(capacity>limit/2?count+1:capacity*2):16;
    void* memory=kitReallocate(walk,next*sizeof(InventoryWalkNode));
    if(!memory){++CustomKitP349EditorTrace.capacity;valid=false;break;}walk=(InventoryWalkNode*)memory;capacity=next;
   }
   walk[count].node=node;walk[count].previous=stack;stack=count++;node=field(node,0);
  }
  if(!valid||stack==none)break;
  U entry=stack;node=walk[entry].node;stack=walk[entry].previous;
  U item=field(node,0xc);if(item&&field(node,0x10)==0)ExtraDiagnosticEvent(ExtraDiagnostic::Select,1,kit,head,node,item,target,0,diagnosticSource);if(item&&field(node,0x10)==0&&field(item,0x14)==target){ExtraDiagnosticEvent(ExtraDiagnostic::Select,2,kit,head,node,item,target,0,diagnosticSource);result=item;break;}node=field(node,8);
 }
 kitFree(walk);return result;
}
static bool pruneExtras(U kit){
 pruneDestroyedExtras();
 U id=field(kit,0x10),temp=field(kit,0x14),head=field(kit,0x170);++CustomKitP349LifecycleTrace.checks;
 for(U i=0;i<ExtraCount;){Extra* e=&Extras[i];if(e->kit==kit&&e->retirementUncertain){++CustomKitP349LifecycleTrace.rejected;return false;}if(e->kit!=kit||(e->id==id&&e->temp==temp&&e->head==head)){++i;continue;}
  ++CustomKitP349LifecycleTrace.stale;CustomKitP349LifecycleTrace.lastKit=kit;CustomKitP349LifecycleTrace.lastOldId=e->id;CustomKitP349LifecycleTrace.lastNewId=id;CustomKitP349LifecycleTrace.lastItem=e->item;CustomKitP349LifecycleTrace.lastNode=e->node;bool erased=false;
  if(e->head==head&&e->temp==temp){U node=head?field(head,4):0,steps=0;while(node&&node!=head&&steps++<64&&!*(B*)(node+0x15)){U key=field(node,0xc);if(key==e->item)break;node=field(node,e->item<key?0:8);}if(steps>=64){++CustomKitP349LifecycleTrace.rejected;return false;}
   if(node&&node!=head&&node==e->node&&field(node,0xc)==e->item){if(field(node,0x10)!=0){++CustomKitP349LifecycleTrace.rejected;return false;}U output=0;typedef U (__thiscall* Erase)(U,U*,U);((Erase)0x63ab30)(kit+0x16c,&output,node);erased=true;++CustomKitP349LifecycleTrace.erased;}
  }if(!erased)++CustomKitP349LifecycleTrace.dropped;ExtraDiagnosticEvent(ExtraDiagnostic::Drop,2,e->kit,e->head,e->node,e->item,e->target);eraseExtraRecord(i);
 }return true;
}
static U makeExtra(U kit,U root,U target,U link,U diagnosticSource=0){
 pruneDestroyedExtras();
 U existing=directItem(kit,target,diagnosticSource);if(existing)return existing;
 ExtraReservation reservation;if(!reservation.held){++CustomKitP349EditorTrace.capacity;return 0;}
 ExtraOwnerLease lease;if(!::NativeIdentityCapture(lease.owner,(void*)kit))return 0;
 ExtraDiagnosticEvent(ExtraDiagnostic::Create,1,kit,0,0,0,target,0,diagnosticSource,lease.owner.id,root);
 typedef U (__thiscall* Get)(U);typedef U (__thiscall* Query)(U,U);typedef void (__thiscall* Set)(U,U);
 U transform=((Query)field(field(target,0),0xc))(target,0x985fd2);if(transform)((Set)field(field(transform,0),0x74))(transform,link+0x28);
 if(!ActiveUnlockPolicyTicketCurrent(ActiveUnlockPolicyTicket,kit))return 0;
 U item=((Get)field(field(target,0),0x50))(target);if(!item)return 0;
 U ordinal=(field(root,0x220)-field(root,0x21c))/4;for(U i=0;i<ExtraCount;i++)if(Extras[i].kit==kit&&Extras[i].id==field(kit,0x10)&&Extras[i].head==field(kit,0x170))++ordinal;
 ((Set)field(field(item,0),0x110))(item,ordinal);((Set)field(field(kit,0),0xf0))(kit,item);((Set)field(field(item,0),0xe8))(item,link+0x28);((Get)field(field(item,0),0x1c))(item);
 typedef void (__fastcall* Flags)(U,U,U);((Flags)0x71adb0)(item,0,0x100);
 U entry[2]={item,0};B result[8]={0};typedef U (__thiscall* Insert)(U,void*,void*);((Insert)0x595330)(kit+0x16c,result,entry);
 Extra* e=&Extras[ExtraCount++];e->kit=kit;e->id=field(kit,0x10);e->temp=root;e->head=field(kit,0x170);e->item=item;e->target=target;e->node=*(U*)result;e->generation=CustomKitP349ExternalTrace.generation;e->itemId=field(item,0x10);e->retirementUncertain=0;e->owner=lease.owner;fillBytes(&lease.owner,0,sizeof(lease.owner));++CustomKitP349EditorTrace.extrasMade;ExtraDiagnosticEvent(ExtraDiagnostic::Create,0,kit,e->head,e->node,item,target,0,diagnosticSource);
 return directItem(kit,target,diagnosticSource)==item?item:0;
}
// Provenance survives an editor/resource reset only while the exact native
// owner and live item identity survive; admission still checks current policy.
static bool knownExtra(U kit,U item){for(U i=0;i<ExtraCount;i++){Extra* e=&Extras[i];if(e->kit==kit&&e->item==item&&::NativeIdentityLive(e->owner,(void*)kit)&&e->id==field(kit,0x10)&&e->temp==field(kit,0x14)&&e->head==field(kit,0x170)&&field(item,0x10)==e->itemId&&field(item,0x14)==e->target)return true;}return false;}
enum ExtraRetirementResult {ExtraRetireOkay=0,ExtraRetireInvalidKit=31,ExtraRetireInvalidNode=32,ExtraRetireInvalidChildren=33,ExtraRetireItemChanged=34,ExtraRetireDetachFailed=35,ExtraRetireUncertain=36};
static bool ExtraRetirementBusy=false;
struct ExtraRetirementScope {ExtraRetirementScope(){ExtraRetirementBusy=true;}~ExtraRetirementScope(){ExtraRetirementBusy=false;}};
// B420 BYTE: virtual+EC=6CFB80 reads +30, +2C is next sibling and
// +28 is parent. Never test a historical item pointer for liveness by reading
// that pointer: first find it in the current native-owned child chain.
static bool collectRetirementChildren(U kit,U* children,U* parents,U* count){
 *count=0;U auxiliary=field(kit,0x184),foundAuxiliary=0;
 for(U pass=0;pass<2;++pass){U parent=pass?foundAuxiliary:kit;if(!parent)continue;
  if(field(field(parent,0),0xec)!=0x6cfb80||field(field(parent,0),0xf4)!=0x71da00)return false;
  for(U child=field(parent,0x30);child;child=field(child,0x2c)){
   if(*count>=1024)return false;for(U n=0;n<*count;++n)if(children[n]==child)return false;
   if(field(child,0x28)!=parent)return false;
   children[*count]=child;parents[(*count)++]=parent;if(!pass&&child==auxiliary)foundAuxiliary=child;
  }
 }return true;
}
// Remove only our exact owner-zero records before Kit reset can consume them.
// A live child also needs native detach/retirement; erase alone would leave it
// orphaned when 594360 detaches the remaining inventory during Kit reset.
static U retireRecordedExtras(U kit,U id,U temp,U protectedKit){
 if(ExtraRetirementBusy||!kit||kit==protectedKit||field(kit,0)!=0x8e5fb0||field(kit,0x10)!=id||field(kit,0x14)!=temp||field(kit,0x28)||*(B*)(kit+0x13d))return ExtraRetireInvalidKit;
 ExtraRetirementScope scope;
 U needed=0;for(U i=0;i<ExtraCount;++i)if(Extras[i].kit==kit)++needed;
 if(!needed)return ExtraRetireOkay;
 struct Plan {U item,node,parent,itemId,target;};
 struct Batch {Plan* data;~Batch(){kitFree(data);}} batch={(Plan*)kitReallocate(0,needed*sizeof(Plan))};
 Plan* plans=batch.data;if(!plans){++CustomKitP349EditorTrace.capacity;return ExtraRetireInvalidKit;}
 fillBytes(plans,0,needed*sizeof(Plan));
 static U children[1024],parents[1024];U planCount=0,childCount=0;
 if(!collectRetirementChildren(kit,children,parents,&childCount))return ExtraRetireInvalidChildren;
 U head=field(kit,0x170);if(!head)return ExtraRetireInvalidNode;
 // Validate the whole batch before erasing anything. Current tree membership
 // plus node/key/owner match protects against stale records and node ABA.
 for(U i=0;i<ExtraCount;++i){Extra* e=&Extras[i];if(e->kit!=kit)continue;
  if(e->id!=id||e->temp!=temp||planCount>=needed)return ExtraRetireInvalidKit;
  if(e->retirementUncertain)return ExtraRetireUncertain;
  Plan* plan=&plans[planCount++];plan->item=e->item;plan->itemId=e->itemId;plan->target=e->target;
  for(U n=0;n+1<planCount;++n)if(plans[n].item==e->item)return ExtraRetireInvalidNode;
  U node=field(head,4),steps=0;
  while(node&&node!=head&&!*(B*)(node+0x15)){if(++steps>64)return ExtraRetireInvalidNode;U key=field(node,0xc);if(key==e->item)break;node=field(node,e->item<key?0:8);}
  if(node&&node!=head&&!*(B*)(node+0x15)){
   if(node!=e->node||field(node,0xc)!=e->item||field(node,0x10))return ExtraRetireInvalidNode;plan->node=node;
  }
  // Even an already missing map node can still have an owned live child.
  // Find it in the native child chain before deciding its retirement duty.
  for(U n=0;n<childCount;++n)if(children[n]==e->item){plan->parent=parents[n];break;}
  // A map-only stale key is safe to erase, but never owns the stale item.
  if(!plan->parent)continue;
  if(e->item==protectedKit||field(e->item,0x10)!=e->itemId||field(e->item,0x14)!=e->target||(field(e->item,4)&0x20)||*(B*)(e->item+0x13d))return ExtraRetireItemChanged;
 }
 typedef U (__thiscall* Erase)(U,U*,U);typedef void (__thiscall* Detach)(U,U);typedef B (__stdcall* Retire)(U);
 for(U n=0;n<planCount;++n)if(plans[n].node){U output=0;((Erase)0x63ab30)(kit+0x16c,&output,plans[n].node);++CustomKitP349LifecycleTrace.erased;}
 // Keep each record until its own native retirement succeeds. A failed later
 // item must not orphan the rest of this batch or erase a map node twice.
 for(U n=0;n<planCount;++n){Plan* plan=&plans[n];U record=ExtraCount;
  for(U j=0;j<ExtraCount;++j)if(Extras[j].kit==kit&&Extras[j].id==id&&Extras[j].item==plan->item&&Extras[j].itemId==plan->itemId){record=j;break;}
  if(record==ExtraCount)return ExtraRetireItemChanged;
  if(!plan->parent){eraseExtraRecord(record);continue;}
  if(!collectRetirementChildren(kit,children,parents,&childCount))return ExtraRetireInvalidChildren;
  bool found=false;for(U j=0;j<childCount;++j)if(children[j]==plan->item&&parents[j]==plan->parent){found=true;break;}
  if(!found||field(plan->item,0x10)!=plan->itemId||field(plan->item,0x14)!=plan->target)return ExtraRetireItemChanged;
  ((Detach)0x71da00)(plan->parent,plan->item);if(field(plan->item,0x28))return ExtraRetireDetachFailed;
  // Once detached, a failed native retire has an unknown outcome. Keep its
  // provenance quarantined until the owner's proxy expires; never retry or
  // inspect this unowned historical item on a later call.
  record=ExtraCount;for(U j=0;j<ExtraCount;++j)if(Extras[j].kit==kit&&Extras[j].id==id&&Extras[j].item==plan->item&&Extras[j].itemId==plan->itemId){record=j;break;}
  if(record==ExtraCount)return ExtraRetireItemChanged;
  Extras[record].retirementUncertain=1;
  if(!((Retire)0x4409e0)(plan->item))return ExtraRetireUncertain;
  // Re-find after the native callback rather than trusting a compacted index.
  for(U j=0;j<ExtraCount;++j)if(Extras[j].kit==kit&&Extras[j].id==id&&Extras[j].item==plan->item&&Extras[j].itemId==plan->itemId){eraseExtraRecord(j);break;}
  // Native retirement may synchronously free/cache this item: no more reads.
 }return ExtraRetireOkay;
}
extern "C" __declspec(dllexport) U __cdecl CustomKitP349ChooseEditorEligibility(U kit,U item,U iface,U original){
 if(!CustomKitP349Enabled||!kit||field(kit,0)!=0x8e5fb0||!item)return original;
 bool extra=knownExtra(kit,item);
 if(kit!=ActiveKit||field(kit,0x10)!=ActiveId||field(kit,0x170)!=ActiveHead||field(kit,0x14)!=ActiveTemp||ActiveGeneration!=CustomKitP349ExternalTrace.generation||!iface)return extra?0:original;
 if(!ActiveUnlockPolicyTicketCurrent(ActiveUnlockPolicyTicket,kit))return extra?0:original;
 U policyTicket=ActiveUnlockPolicyTicket,id=ActiveId,head=ActiveHead,temp=ActiveTemp,generation=ActiveGeneration;bool botPolicy=ActiveBotRandomPolicy;
 typedef U (__thiscall* Slot)(U);U slot=((Slot)field(field(iface,0),0x30))(iface);
 if(botPolicy!=ActiveBotRandomPolicy||!ActiveUnlockPolicyTicketCurrent(policyTicket,kit)||policyTicket!=ActiveUnlockPolicyTicket||kit!=ActiveKit||id!=ActiveId||head!=ActiveHead||temp!=ActiveTemp||generation!=ActiveGeneration||generation!=CustomKitP349ExternalTrace.generation||field(kit,0)!=0x8e5fb0||field(kit,0x10)!=id||field(kit,0x170)!=head||field(kit,0x14)!=temp)return extra?0:original;
 if(!slot||slot>8||!SelectedItems[slot])return extra?0:original;
 if(item==SelectedItems[slot]){++CustomKitP349EditorTrace.selectedAdmitted;return 1;}++CustomKitP349EditorTrace.otherDenied;return 0;
}
static void prepareBotReceive(U,U,U,U);
// Only ordinary local deployments populate this receipt. Never retain engine
// pointers beyond the synchronous receive or overwrite the saved selection.
struct LocalDeployment {
 U generation,context,revision,actorId,kitId,requested,itemIds[9],unavailable,creation,defaults;
};
static void finishLocalDeployment(const LocalDeployment& d,U actor,U kit,U result){
 if(!(d.requested|d.defaults)||d.context>=14||d.generation!=SavedContextGeneration||d.generation!=CustomKitP349ExternalTrace.generation||
    d.revision!=Deployments[d.context].revision)return;
 U failed=d.requested;
 bool accepted=(result&255)&&actor&&kit&&(!d.requested||ActiveKit==kit)&&
  field(actor,0x10)==d.actorId&&field(actor,0x1f0)==kit&&field(kit,0x10)==d.kitId;
 if(accepted&&d.requested){
  U begin=field(actor,0x1fc),end=field(actor,0x200);
  if(begin&&end>=begin&&!((end-begin)&3)){
   for(U slot=1;slot<=8&&slot<(end-begin)/4;++slot){
    U item=field(begin,slot*4);
    if(item&&item==SelectedItems[slot]&&field(item,0x10)==d.itemIds[slot])failed&=~(U(1)<<slot);
   }
  }
 }
 DeploymentStatus& status=Deployments[d.context];
 status.pending=accepted?0:d.defaults;
 status.failed=failed;status.unavailable=d.unavailable;status.creation=d.creation;
 status.confirmed=d.requested&~failed;status.receiveFailed=accepted?0:(d.requested|d.defaults);
 FilterKey.ticket=0;
}
static void prepareReceive(U actor,U kit,U caller,U first,LocalDeployment& d){
 CustomKitP349EditorTrace.lastActor=actor;CustomKitP349EditorTrace.lastKit=kit;CustomKitP349EditorTrace.lastReason=1;
 if(!CustomKitP349Enabled||!CustomKitP349ExternalTrace.ready||!kit)return;
 U team,pos,local=0;CustomKitP349EditorTrace.lastReason=2;if(!localContext(&team,&pos,&local)){prepareBotReceive(actor,kit,caller,first);return;}CustomKitP349EditorTrace.lastLocalActor=local;
 CustomKitP349EditorTrace.lastReason=3;if(!actor||local!=actor){prepareBotReceive(actor,kit,caller,first);return;}
 ++CustomKitP349EditorTrace.localReceives;ResetInteraction(ProbeReceive);CustomKitP349EditorTrace.lastReason=4;
 U actorTemp=field(actor,0x14);typedef U (__thiscall* Type)(U);
 if(!actorTemp||((Type)field(field(actorTemp,0),0x10))(actorTemp)!=*(U*)0x91c240||field(actor,0x1f0))return;
 CustomKitP349EditorTrace.lastReason=5;if(field(kit,0)!=0x8e5fb0||field(kit,0x28))return;
 if(!syncEditor()||team!=CustomKitP349EditorTrace.team||pos!=CustomKitP349EditorTrace.position)return;U root=checkedKit(team,pos);CustomKitP349EditorTrace.lastReason=6;if(!root||field(kit,0x14)!=root)return;
 U begin,end;if(!vectorBounds(root,&begin,&end)){CustomKitP349EditorTrace.lastReason=10;return;}
 nameCopy(CustomKitP349EditorTrace.lastKitName,(const char*)CustomKitP349ExternalTrace.kits[(team-1)*7+pos]);
 if(!field(kit,0x170)){CustomKitP349EditorTrace.lastReason=12;return;}
 // A stock-only reset needs its normal receive receipt but never a forced rebuild.
 d.context=editorContext();d.generation=SavedContextGeneration;d.revision=Deployments[d.context].revision;
 d.actorId=field(actor,0x10);d.kitId=field(kit,0x10);
 for(U slot=1;slot<=8;++slot)if(!Saved[slot].name[0])d.defaults|=Deployments[d.context].pending&(1u<<slot);
 bool needed=CustomKitP349EditorTrace.savedCount!=0;for(U i=0;i<ExtraCount;i++)if(Extras[i].kit==kit&&Extras[i].id==field(kit,0x10))needed=true;
 if(!needed){CustomKitP349EditorTrace.lastReason=11;return;}
 ActiveKit=kit;ActiveTemp=root;ActiveId=field(kit,0x10);ActiveHead=field(kit,0x170);ActiveGeneration=CustomKitP349ExternalTrace.generation;fillBytes(SelectedItems,0,sizeof(SelectedItems));
 ActiveBotRandomPolicy=false;ActiveUnlockPolicyTicket=UnlockPolicyTicket();
 for(U slot=1;slot<=8;slot++)if(Saved[slot].name[0]){
  d.requested|=1u<<slot;
  U target,link;if(!resolveSaved(&Saved[slot],team,pos,&target,&link)){d.unavailable|=1u<<slot;++CustomKitP349EditorTrace.rejected;continue;}
  U origin=defaultLink(root,slot);if(origin)link=origin;
  if(!UnlockPolicyTicketCurrent(ActiveUnlockPolicyTicket)){d.unavailable|=1u<<slot;++CustomKitP349EditorTrace.rejected;continue;}
  SelectedItems[slot]=makeExtra(kit,root,target,link,1);if(!SelectedItems[slot]){d.creation|=1u<<slot;++CustomKitP349EditorTrace.originalFallback;}else {d.itemIds[slot]=field(SelectedItems[slot],0x10);nameCopy(CustomKitP349EditorTrace.lastTarget,Saved[slot].name);}
 }
 // Same native inventory rebuild used before carry; selected policy remains
 // scoped to this incoming Kit until the entire original receive returns.
 typedef void (__thiscall* Rebuild)(U);++CustomKitP349EditorTrace.rebuilds;ExtraDiagnosticEvent(ExtraDiagnostic::Rebuild,1,kit,ActiveHead,0,0,0,0,1,ActiveId,ActiveTemp);((Rebuild)0x596080)(kit);++CustomKitP349EditorTrace.prepared;CustomKitP349EditorTrace.lastReason=0;
}
#include "bot_candidate.hpp"
#include "traveler.hpp"
// Reuse the live local-infantry checks. Never retain a game pointer or infer
// the carried item from the last deployment after a pickup or Traveler swap.
static const char* currentSlotState(U slot){
 if(ReceiveBusy||TravelerCommitting)return 0;
 U team=CustomKitP349EditorTrace.team,pos=CustomKitP349EditorTrace.position;
 U root=checkedKit(team,pos),wanted=lookupTemplate(Saved[slot].name);
 TravelerTicket now={};
 if(!root||!wanted||!TravelerCapture(team,&now))return 0;
 if(now.oldTemplate!=root)return "Other kit";
 U item=TravelerItemAt(now.actor,slot);
 if(!item)return TravelerInventoryMatches(now.actor,slot,0)?"Empty now":0;
 if(!TravelerOwned(item,now.player))return 0;
 return field(item,0x14)==wanted?"Carried":"Other item";
}
#include "bot_log.hpp"
#include "catalog_export.hpp"
extern "C" __declspec(naked) void CustomKitP349OriginalReceive(){__asm{
 pushfd
 cmp dword ptr [CustomKitP349ReceiveNext],0
 je NativeReceive
 popfd
 jmp dword ptr [CustomKitP349ReceiveNext]
NativeReceive:
 popfd
 push ebp
 mov ebp,esp
 push esi
 mov esi,ecx
 push 05A9A46h
 ret}}
extern "C" __declspec(dllexport) U __fastcall CustomKitP349ReceiveEditorHook(U actor,U,U first,U kit){
 U caller=(U)_ReturnAddress();LocalDeployment deployment={};
 ++CustomKitP349EditorTrace.receiveCalls;bool outer=!ReceiveBusy;if(outer){ReceiveBusy=true;BotReceivePending=false;
  // Kit recycling is engine-wide. Retire only our recorded owner-zero node
  // before the original receive can rebuild inventory, including bot receives.
  // Never dereference the retired item: its storage may already be reused.
  CustomKitP349LifecycleTrace.lastActor=actor;
  bool retired=!ExtraCount||!kit||field(kit,0)!=0x8e5fb0||pruneExtras(kit);
  if(retired){if(!prepareTravelerReceive(actor,kit,caller,first))prepareReceive(actor,kit,caller,first,deployment);}else CustomKitP349EditorTrace.lastReason=9;
 }else ++CustomKitP349EditorTrace.busy;
 U firstPlayer=outer?TravelerReceivePlayer(actor,kit,caller,first):first;
 // The resident receive boundary runs even with custom loadouts disabled.
 // Classify real Kit acquisition before native selects its first weapon.
 U equipmentReceipt=::EquipmentKitReceiveBegin((void*)actor,(void*)kit);
 typedef U (__thiscall* Receive)(U,U,U);U result=((Receive)CustomKitP349OriginalReceive)(actor,firstPlayer,kit);
 ::EquipmentKitReceiveEnd((void*)actor,(void*)kit,equipmentReceipt,result);
 if(outer){finishLocalDeployment(deployment,actor,kit,result);finishBotReceive(actor,kit,result);ActiveKit=0;ActiveUnlockPolicyTicket=0;ActiveBotRandomPolicy=false;fillBytes(SelectedItems,0,sizeof(SelectedItems));ReceiveBusy=false;}return result;
}
extern "C" __declspec(dllexport,naked) void CustomKitP349EditorAdmissionHook(){__asm{pushad
 movzx eax,byte ptr [ebp-1]
 push eax
 push esi
 push ebx
 push dword ptr [ebp-8]
 call CustomKitP349ChooseEditorEligibility
 add esp,16
 mov byte ptr [ebp-1],al
 popad
 cmp byte ptr [ebp-1],0
 je rejected
 push 0596238h
 ret
 rejected:
 push 05962E1h
 ret}}
static U SavedIconHud(U original,U kitTemp){
 if(!CustomKitP349Enabled||!CustomKitP349ExternalTrace.ready||!SavedContextGeneration||SavedContextGeneration!=CustomKitP349ExternalTrace.generation)return original;
 U team,pos;if(!localContext(&team,&pos,0))return original;
 // The row's Kit determines its team; native UI refresh may run before the
 // player's team switches. Prefer the player's team only for shared Kit roots.
 for(U pass=0;pass<2;pass++){
  U rowTeam=pass?3-team:team;
  for(U position=0;position<7;position++){
   U root=checkedKit(rowTeam,position);if(!root||root!=kitTemp)continue;
   Choice* choice=&SavedContexts[(rowTeam-1)*7+position][3];if(!choice->name[0]||(Deployments[(rowTeam-1)*7+position].failed&(1u<<3)))return original;
   U target,link;if(!resolveSaved(choice,rowTeam,position,&target,&link))return original;
   typedef U (__thiscall* Query)(U,U);U hud=((Query)field(field(target,0),0x58))(target,*(U*)0x892edc);return hud?hud:original;
  }
 }return original;
}
