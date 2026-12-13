// Read only owned, current directory metadata. Never infer a delayed kill's
// source from the player's currently selected/held weapon.
// Defined by editor.hpp after this catalog in RuntimeBody.hpp.
static bool poolAllows(U,U,U,U);
static bool ProgressionRowInPool(const DirectoryRow& row,U team,U position){
 return row.slot>=1&&row.slot<=8&&row.level<=64&&row.type==*(U*)0x91c250&&
        (row.status==0||row.status==2)&&safeName(row.name)&&
        poolAllows(row.team,row.kit,team,position)&&UnlockPolicyAllows(row.name,team,position);
}
// A higher duplicate of equipment already available in the same slot is not
// another unlock step. Each advertised positive level must add a new item.
static bool ProgressionIntroducesEquipment(const DirectoryRow& row,U team,U position){
 if(!ProgressionRowInPool(row,team,position))return false;
 for(U i=0;i<CustomKitP349DirectoryTrace.count;i++){
  const DirectoryRow& earlier=CustomKitP349DirectoryTrace.rows[i];
  if(earlier.slot==row.slot&&earlier.level<row.level&&equals(earlier.name,row.name)&&ProgressionRowInPool(earlier,team,position))return false;
 }return true;
}
static bool IsProgressionLevel(U team,U position,U slot,U level){
 if(team<1||team>2||position>6||slot<1||slot>8||level>64||!ProgressionConfiguredEnabled)return false;
 if(!level)return true;
 DirectoryReadBorrow borrow;if(!borrow.live())return false;
 for(U i=0;i<CustomKitP349DirectoryTrace.count;i++){
  const DirectoryRow& row=CustomKitP349DirectoryTrace.rows[i];
  if(row.slot==slot&&row.level==level&&ProgressionIntroducesEquipment(row,team,position))return borrow.live();
 }return false;
}
static void ProgressionSlotLevels(U team,U position,U slot,bool* present){
 present[0]=true;bool borrowed=directoryReadLive();DirectoryReadBorrow borrow;if(!borrowed&&!borrow.live())return;
 for(U i=0;i<CustomKitP349DirectoryTrace.count;i++){
  const DirectoryRow& row=CustomKitP349DirectoryTrace.rows[i];
  if(row.slot==slot&&ProgressionIntroducesEquipment(row,team,position))present[row.level]=true;
 }
 if(!directoryReadLive())for(U level=1;level<=64;level++)present[level]=false;
}
static bool ProgressionLevelStep(U team,U position,U slot,U level,U* step){
 if(!step||level>64)return false;bool present[65]={};ProgressionSlotLevels(team,position,slot,present);
 if(!present[level])return false;*step=0;for(U n=0;n<level;n++)if(present[n])++*step;return true;
}
static U ProgressionLevelAtStep(U team,U position,U slot,U step){
 bool present[65]={};ProgressionSlotLevels(team,position,slot,present);U result=0,index=0;
 for(U level=0;level<=64;level++)if(present[level]){result=level;if(index++>=step)break;}return result;
}
static bool MatchProgressionDefinition(U epoch,U team,const char* kit,const char* weapon,U* position,U* slot,U* levels,U* levelCount){
 if(!position||!slot||!levels||!levelCount||team<1||team>2||!ProgressionConfiguredEnabled||epoch!=Progression.epoch)return false;
 if(!ObserveProgressionTeam(epoch,team)||!safeName(kit)||!safeName(weapon))return false;
 DirectoryReadBorrow borrow;if(!borrow.live())return false;
 U category=7;for(U k=0;k<7;k++)if(equals(kit,(const char*)CustomKitP349ExternalTrace.kits[(team-1)*7+k])){if(category!=7)return false;category=k;}
 if(category==7)return false;
 U sourceSlot=0;
 for(U i=0;i<CustomKitP349DirectoryTrace.count;i++){
  const DirectoryRow& row=CustomKitP349DirectoryTrace.rows[i];
  if(!ProgressionRowInPool(row,team,category)||!equals(row.name,weapon))continue;
  // A duplicate template in several Kits is fine only if its slot agrees.
  if(sourceSlot&&sourceSlot!=row.slot)return false;sourceSlot=row.slot;
 }
 if(!sourceSlot)return false;
 bool present[65]={};present[0]=true;
 for(U i=0;i<CustomKitP349DirectoryTrace.count;i++){
  const DirectoryRow& row=CustomKitP349DirectoryTrace.rows[i];
  if(row.slot==sourceSlot&&ProgressionIntroducesEquipment(row,team,category))present[row.level]=true;
 }
 if(!borrow.live()||epoch!=Progression.epoch)return false;
 *position=category;*slot=sourceSlot;*levelCount=0;for(U level=0;level<=64;level++)if(present[level])levels[(*levelCount)++]=level;return true;
}
