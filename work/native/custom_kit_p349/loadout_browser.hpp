// All browser state belongs to the current map. Only scalar indices and
// equipment codes survive a redraw. Directory pointers never leave the borrow.
struct SlotBrowse {
 U offset,category;
 bool visited,available,favorites,unpinned;
 char query[32];
};
static SlotBrowse BrowseSlots[14][9]={};
static U BrowseGeneration=0,FavoriteCount=0;
static char FavoriteCodes[128][64]={};
static SlotBrowse& browsing(){return BrowseSlots[editorContext()][CustomKitP349EditorTrace.view];}
static void openSlot(U slot){
 if(BrowseGeneration!=SavedContextGeneration){
  fillBytes(BrowseSlots,0,sizeof(BrowseSlots));FavoriteCount=0;BrowseGeneration=SavedContextGeneration;
 }
 SearchEditing=false;FilterKey.ticket=0;WheelRemainder=0;
 CustomKitP349EditorTrace.view=slot;CustomKitP349EditorTrace.page=0;
 EditorOffset=browsing().offset;
}
static U favoriteIndex(const char* name){
 for(U i=0;i<FavoriteCount;++i)if(equals(name,FavoriteCodes[i]))return i;
 return FavoriteCount;
}
static bool matchesCode(const char* name,const char* query){
 if(!query[0])return true;
 for(;*name;++name){
  U i=0;while(query[i]&&name[i]&&unlockPolicyLower(name[i])==unlockPolicyLower(query[i]))++i;
  if(!query[i])return true;
 }
 return false;
}
static const char* categoryLabel(U i){
 const char* names[]={"All","Rifle","SMG","Sniper","MG","Shotgun","Pistol","Launcher","Other"};
 return names[i];
}
static U category(const char* name){
 if(matchesCode(name,"sni")||matchesCode(name,"dmr"))return 3;
 if(matchesCode(name,"smg")||matchesCode(name,"pdw"))return 2;
 if(matchesCode(name,"lmg")||matchesCode(name,"hmg")||matchesCode(name,"mg_"))return 4;
 if(matchesCode(name,"shotgun")||matchesCode(name,"shg"))return 5;
 if(matchesCode(name,"pist")||matchesCode(name,"pis_"))return 6;
 if(matchesCode(name,"rpg")||matchesCode(name,"launcher")||matchesCode(name,"at_"))return 7;
 if(matchesCode(name,"rif")||matchesCode(name,"carbine"))return 1;
 return 8;
}
static void refineList(U slot){
 SlotBrowse& b=browsing();U count=CustomKitP349EditorTrace.filtered;
 if(!count)return;
 // Reuse merge workspace. Stable groups: selected, favorites, other, locked.
 U size=CustomKitP349DirectoryTrace.count,*allowed=Filtered+size,*rank=allowed+size,*out=rank+size;
 U starts[4]={};DirectoryRow* rows=CustomKitP349DirectoryTrace.rows;
 for(U i=0;i<count;++i){
  U index=Filtered[i];DirectoryRow& row=rows[index];rank[i]=4;
  if(!allowed[index]&&b.available)continue;
  const CatalogEntry* entry=(b.category||b.query[0])?catalogEntry(row.name):0;
  if(b.category&&(entry&&entry->category?entry->category:category(row.name))!=b.category)continue;
  bool star=favoriteIndex(row.name)<FavoriteCount;if(b.favorites&&!star)continue;
  if(!matchesCode(row.name,b.query)&&!(entry&&matchesCode(entry->key,b.query))){
   if(!RuntimeConfig.customKitNameMode)continue;
   TextBuffer hud;equipmentDisplayName(&hud,&row,63);if(!matchesCode(hud.b,b.query))continue;
  }
  rank[i]=!allowed[index]?3:(!b.unpinned&&equals(row.name,Saved[slot].name)?0:(star?1:2));
  ++starts[rank[i]];
 }
 U total=0;
 for(U n=0;n<4;++n){U length=starts[n];starts[n]=total;total+=length;}
 for(U i=0;i<count;++i)if(rank[i]<4){
  U at=starts[rank[i]]++;out[at]=Filtered[i];
  if(!b.visited&&equals(rows[out[at]].name,Saved[slot].name))EditorOffset=at;
 }
 copyBytes(Filtered,out,total*sizeof(U));CustomKitP349EditorTrace.filtered=total;
}
