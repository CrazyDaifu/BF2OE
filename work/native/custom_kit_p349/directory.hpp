// P2 directory: current direct refs and native-player-qualified container refs.
struct DirectoryRow {U team,kit,slot,status,type,level;char name[64],icon[192];};
struct DirectoryStats {U magic,version,generation,builds,count,missing,invalid,containers,overflow,page,uiCalls,uiErrors;DirectoryRow* rows;U capacity;};
static_assert(sizeof(DirectoryRow)==280&&sizeof(DirectoryStats)==56,"Directory capture ABI");
extern "C" {__declspec(dllexport) DirectoryStats CustomKitP349DirectoryTrace={0x32444943,2};}
struct EligibilityStats {U magic,checks,allowed,locked,unavailable,badChildren,iconChecks,iconReady,iconMissing,iconRejected;};
static_assert(sizeof(EligibilityStats)==40,"Eligibility capture ABI");
extern "C" {__declspec(dllexport) EligibilityStats CustomKitP349EligibilityTrace={0x324c4543};}
static bool DirectoryBusy=false;

static bool DirectoryResetPending=false;
static U DirectoryBorrowDepth=0,DirectoryReadGeneration=0;
static void ResetDirectoryFilter();
static void ResetAtlasIcons();
static void* kitReallocate(void* memory,U bytes){typedef void* (__cdecl* Resize)(void*,U);return (*(Resize*)0x87f56c)(memory,bytes);}
static void kitFree(void* memory){if(memory){typedef void (__cdecl* Free)(void*);(*(Free*)0x87f478)(memory);}}
static bool reserveDirectory(U required){
 if(required<=CustomKitP349DirectoryTrace.capacity)return true;
 const U limit=0xffffffffu/sizeof(DirectoryRow);if(required>limit){++CustomKitP349DirectoryTrace.overflow;return false;}
 U capacity=CustomKitP349DirectoryTrace.capacity?CustomKitP349DirectoryTrace.capacity:64;
 while(capacity<required){if(capacity>limit/2){capacity=required;break;}capacity*=2;}
 void* memory=kitReallocate(CustomKitP349DirectoryTrace.rows,capacity*sizeof(DirectoryRow));
 if(!memory){++CustomKitP349DirectoryTrace.overflow;return false;}
 CustomKitP349DirectoryTrace.rows=(DirectoryRow*)memory;CustomKitP349DirectoryTrace.capacity=capacity;return true;
}
static void ResetDirectory(){
 ResetIconResourceCache();
 ResetAtlasIcons();
 CustomKitP349DirectoryTrace.count=0;CustomKitP349DirectoryTrace.page=0;CustomKitP349DirectoryTrace.generation=0;
 // Native/UI lookup may re-enter setKit while collection or rendering owns a
 // row pointer. Release after the outer collector or read borrow has returned.
 if(DirectoryBusy||DirectoryBorrowDepth){DirectoryResetPending=true;return;}
 DirectoryResetPending=false;kitFree(CustomKitP349DirectoryTrace.rows);CustomKitP349DirectoryTrace.rows=0;CustomKitP349DirectoryTrace.capacity=0;ResetDirectoryFilter();
}
static void finishDirectory(U generation){
 bool reset=DirectoryResetPending||generation!=CustomKitP349ExternalTrace.generation;DirectoryBusy=false;if(reset)ResetDirectory();
}
static bool directoryReadLive(){return DirectoryBorrowDepth&&!DirectoryResetPending&&DirectoryReadGeneration==CustomKitP349ExternalTrace.generation&&CustomKitP349DirectoryTrace.generation==DirectoryReadGeneration;}
struct DirectoryReadBorrow {
 bool entered;
 DirectoryReadBorrow():entered(!DirectoryBusy&&!DirectoryBorrowDepth&&!DirectoryResetPending){if(entered){++DirectoryBorrowDepth;DirectoryReadGeneration=CustomKitP349ExternalTrace.generation;}}
 ~DirectoryReadBorrow(){if(entered){--DirectoryBorrowDepth;if(!DirectoryBorrowDepth&&DirectoryResetPending&&!DirectoryBusy)ResetDirectory();}}
 bool live()const{return entered&&directoryReadLive();}
};
static bool safeName(const char* name){
 for(U i=0;i<64;i++){char c=name[i];if(!c)return i>0;
  if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'))return false;
 }return false;
}
static U lookupTemplate(const char* name){
 U manager=*(U*)0xa08f5c;if(!manager)return 0;
 Str s;(*(Ctor*)0x87f46c)(&s,name);
 U value=((U (__thiscall*)(U,Str*))field(field(manager,0),0x34))(manager,&s);
 (*(Dtor*)0x87f228)(&s);return value;
}
static bool templateName(U value,const char* wanted){
 if(!value)return false;
 U text=((U (__thiscall*)(U))field(field(value,0),0x28))(value);
 char actual[64];return copyString((Str*)text,actual,64)&&equals(actual,wanted);
}
// Stock 4685B1..4685DC and 502870: args are class position, team, level.
// Validate the actual gameLogic Kit before invoking a function that dereferences it.
static U containerEligibility(U kit,U team,U position,U level){
 ++CustomKitP349EligibilityTrace.checks;
 U logic=*(U*)0x99ef80,manager=*(U*)0xa08f60;
 if(!logic||!manager||!level||level>64)return ++CustomKitP349EligibilityTrace.unavailable,1;
 U vt=field(logic,0);if((vt!=0x8aad20&&vt!=0x8aa9e8)||field(vt,0x144)!=0x4f1090)return ++CustomKitP349EligibilityTrace.unavailable,1;
 typedef U (__thiscall* KitGet)(U,U,U);
 if(((KitGet)0x4f1090)(logic,team,position)!=kit)return ++CustomKitP349EligibilityTrace.unavailable,1;
 typedef U (__thiscall* Get)(U);
 U player=((Get)field(field(manager,0),0x30))(manager);
 if(!player||field(player,0)!=0x8ac530||field(0x8ac530,0x250)!=0x502870)return ++CustomKitP349EligibilityTrace.unavailable,1;
 typedef B (__thiscall* Allowed)(U,U,U,U);
 bool allowed=((Allowed)0x502870)(player,position,team,level)!=0;
 if(allowed){++CustomKitP349EligibilityTrace.allowed;return 4;}++CustomKitP349EligibilityTrace.locked;return 3;
}
static void appendRow(U k,const char* child,U target,U type,U level,U status){
 if(DirectoryResetPending)return;
 bool weapon=type==*(U*)0x91c250;
 U slot=weapon?field(target,0x270):0;
 if(weapon&&(!slot||slot>9)){++CustomKitP349DirectoryTrace.invalid;return;}
 for(U j=0;j<CustomKitP349DirectoryTrace.count;j++){
  DirectoryRow* row=&CustomKitP349DirectoryTrace.rows[j];if(row->team==k/7+1&&row->kit==k%7&&equals(row->name,child)&&row->level==level)return;
 }
 if(!reserveDirectory(CustomKitP349DirectoryTrace.count+1))return;
 DirectoryRow* row=&CustomKitP349DirectoryTrace.rows[CustomKitP349DirectoryTrace.count++];
 row->team=k/7+1;row->kit=k%7;row->slot=slot;row->type=type;row->level=level;row->status=status;
 for(U i=0;i<64;i++){row->name[i]=child[i];if(!child[i])break;}row->icon[0]=0;
 if(weapon&&CustomKitP349QueryEquipmentIcon(target,CustomKitP349ExternalTrace.generation,row->icon,192))row->status=2;
}
static void expandContainer(U k,U container,U level){
 U begin=field(container,0x21c),end=field(container,0x220);
 if(!begin&&begin==end)return;
 if(!begin||end<begin||(end-begin)%4){++CustomKitP349EligibilityTrace.badChildren;++CustomKitP349DirectoryTrace.invalid;return;}
 for(U at=begin;at<end&&!DirectoryResetPending;at+=4){
  U link=field(at,0);char child[64]={0};
  if(!link||!copyString((Str*)(link+4),child,64)||!safeName(child)){++CustomKitP349DirectoryTrace.invalid;continue;}
  U target=lookupTemplate(child);if(!target||!templateName(target,child)){++CustomKitP349DirectoryTrace.missing;continue;}
  typedef U (__thiscall* Type)(U);U type=((Type)field(field(target,0),0x10))(target);
  // Never recursively expand unknown containers/cycles; direct Weapon child only.
  if(type!=*(U*)0x91c250){++CustomKitP349DirectoryTrace.invalid;++CustomKitP349EligibilityTrace.badChildren;continue;}
  appendRow(k,child,target,type,level,0);
 }
}
extern "C" __declspec(dllexport) void __cdecl CustomKitP349CollectDirectory(){
 if(DirectoryBusy||DirectoryBorrowDepth||DirectoryResetPending)return;DirectoryBusy=true;
 U gen=CustomKitP349ExternalTrace.generation;CustomKitP349DirectoryTrace.count=0;CustomKitP349DirectoryTrace.generation=gen;++CustomKitP349DirectoryTrace.builds;
 CustomKitP349DirectoryTrace.missing=0;CustomKitP349DirectoryTrace.invalid=0;CustomKitP349DirectoryTrace.containers=0;CustomKitP349DirectoryTrace.overflow=0;
 if(!CustomKitP349Enabled||!gen){finishDirectory(gen);return;}
 for(U k=0;k<14&&!DirectoryResetPending&&gen==CustomKitP349ExternalTrace.generation;k++){
  U kit=refreshKitName(k/7+1,k%7);if(!kit){++CustomKitP349DirectoryTrace.missing;continue;}
  typedef U (__thiscall* Type)(U);
  if(((Type)field(field(kit,0),0x10))(kit)!=*(U*)0x91c244){++CustomKitP349DirectoryTrace.invalid;continue;}
  U begin=field(kit,0x21c),end=field(kit,0x220);
  if(!begin&&begin==end)continue;
  if(!begin||end<begin||(end-begin)%4){++CustomKitP349DirectoryTrace.invalid;continue;}
  for(U at=begin;at<end&&!DirectoryResetPending;at+=4){
   U link=field(at,0);char child[64]={0};
   if(!link||!copyString((Str*)(link+4),child,64)||!safeName(child)){++CustomKitP349DirectoryTrace.invalid;continue;}
   U target=lookupTemplate(child);if(!target||!templateName(target,child)){++CustomKitP349DirectoryTrace.missing;continue;}
   U type=((Type)field(field(target,0),0x10))(target);
   bool weapon=type==*(U*)0x91c250,container=type==*(U*)0x91c300;
   if(!weapon&&!container){++CustomKitP349DirectoryTrace.invalid;continue;}
   U level=container?field(target,0x240):0;
   U status=container?containerEligibility(kit,k/7+1,k%7,level):0;
   appendRow(k,child,target,type,level,status);
   // Directory membership is presentation, not an admission receipt. Keep
   // ordinary locked levels visible; resolveChoice rechecks native unlocks,
   // Python progress and static policy when rendering/selecting each item.
   if(container){++CustomKitP349DirectoryTrace.containers;if(level>=1&&level<=64)expandContainer(k,target,level);}
  }
 }
 finishDirectory(gen);
}
static void BuildDirectory(){CustomKitP349CollectDirectory();}
// Native Console line signature copied from 6A1812..6A1830; callee RET28.
static bool uiLine(const char* line){
 U console=*(U*)0x978f14;if(!console)return false;
 // Stock getline tests EOF before interpreting even a nonempty final line.
 // Preserve a real line boundary; a bare string is silently skipped.
 char framed[258];U n=0;while(n<256&&line[n]){framed[n]=line[n];++n;}
 if(!n||n==256)return false;if(framed[n-1]!='\n')framed[n++]='\n';framed[n]=0;
 Str text,output;(*(Ctor*)0x87f46c)(&text,framed);(*(Ctor*)0x87f46c)(&output,"");
 typedef U (__thiscall* Line)(U,Str*,Str*,U,U,U,U,U);
 ++CustomKitP349UiLineTrace.calls;CustomKitP349UiLineTrace.lastLength=n;
 for(U i=0;i<=n;i++)CustomKitP349UiLineTrace.lastLine[i]=framed[i];
 ((Line)0x6a0d50)(console,&text,&output,0,0,0,0,1);
 // HUD setters return their boolean result as "1"; nonempty is not an error.
 char response[192];bool copied=copyString(&output,response,192);
 bool ok=copied&&(!response[0]||equals(response,"1"));
 ++CustomKitP349DirectoryTrace.uiCalls;if(!ok)++CustomKitP349DirectoryTrace.uiErrors;
 // Keep the last failure across successful setters for a read-only capture.
 if(!ok){++CustomKitP349UiLineTrace.errors;char error[192];if(copyString(&output,error,192))for(U i=0;i<192;i++){CustomKitP349UiLineTrace.lastError[i]=error[i];if(!error[i])break;}}
 (*(Dtor*)0x87f228)(&output);(*(Dtor*)0x87f228)(&text);
 U before=CustomKitP349UiLineTrace.acks;
 (*(Ctor*)0x87f46c)(&text,"Console.run __ckxp_line_ack\n");(*(Ctor*)0x87f46c)(&output,"");
 ((Line)0x6a0d50)(console,&text,&output,0,0,0,0,1);
 (*(Dtor*)0x87f228)(&output);(*(Dtor*)0x87f228)(&text);
 if(CustomKitP349UiLineTrace.acks==before){++CustomKitP349UiLineTrace.skipped;++CustomKitP349DirectoryTrace.uiErrors;return false;}return ok;
}
struct TextBuffer {
 char b[256];U n;bool ok;
 TextBuffer():n(0),ok(true){b[0]=0;}
 void add(const char* s){while(*s){if(n>=255){ok=false;break;}b[n++]=*s++;}b[n]=0;}
 void number(U x){char d[10];U count=0;do{d[count++]=(char)('0'+x%10);x/=10;}while(x);while(count){char s[2]={d[--count],0};add(s);}}
};
#include "atlas_icons.hpp"
#include "icon_resource.hpp"
struct IconResourceReader {
 U file,index,count;B bytes[1024];IconResourceReader(U value):file(value),index(0),count(0){}
 // Buffer small RLE packet checks; do not call native Read for every byte.
 U Read(B* target,U size){
  U done=0;while(done<size){
   if(index==count){count=atlasRead(file,bytes,sizeof(bytes));index=0;if(count>sizeof(bytes))return size+1;if(!count)break;}
   U take=count-index;if(take>size-done)take=size-done;
   for(U i=0;i<take;++i)target[done+i]=bytes[index+i];index+=take;done+=take;
  }return done;
 }
};
struct IconResourceSource {
 U fs;IconResourceSource(U value):fs(value){}
 U Check(const char* relative){
  TextBuffer name;name.add("Menu/HUD/Texture/");name.add(relative);if(!name.ok)return 2;
  U file=atlasOpen(fs,name.b);if(!file)return 0;
  IconResourceReader input(file);bool valid=IconResource::supported(input);atlasClose(file);return valid?1:2;
 }
 bool Alias(const char* relative){return AtlasIconAvailable(relative);}
};
static U ResolveIconResource(const char* path,char* resolved,U capacity,bool fallbacks,bool aliases){
 ++CustomKitP349EligibilityTrace.iconChecks;
 char relative[192];U length,stem;if(!resolved||!capacity||!IconResource::path(path,relative,length,stem))return ++CustomKitP349EligibilityTrace.iconRejected,1;
 U fs=*(U*)0x9ffca8;if(!fs||field(fs,0)!=0x910950)return ++CustomKitP349EligibilityTrace.iconMissing,2;
 IconResourceSource source(fs);U status=IconResource::resolve(source,relative,resolved,capacity,fallbacks,aliases);
 if(!status)++CustomKitP349EligibilityTrace.iconReady;
 else if(status==2)++CustomKitP349EligibilityTrace.iconMissing;
 else ++CustomKitP349EligibilityTrace.iconRejected;
 return status;
}
extern "C" __declspec(dllexport) U __cdecl CustomKitP349ValidateIconResource(const char* path){
 char resolved[192];return ResolveIconResource(path,resolved,sizeof(resolved),true,true);
}
static void ShowRowIcon(U slot,DirectoryRow* row){
 if(!directoryReadLive())return;
 TextBuffer select;select.add("hudBuilder.setActiveObject CKXPPanel CKXPIcon");select.number(slot);
 if(!uiLine(select.b)||!uiLine("hudBuilder.setNodeShowVariable DemoRecInterfaceShow")||!directoryReadLive())return;
 if(!row||row->type!=*(U*)0x91c250||row->status==2||CustomKitP349DirectoryTrace.generation!=CustomKitP349ExternalTrace.generation)return;
 U target=lookupTemplate(row->name);typedef U (__thiscall* Type)(U);
 if(!target||!templateName(target,row->name)||((Type)field(field(target,0),0x10))(target)!=row->type||field(target,0x270)!=row->slot)return;
 char available[192];if(CustomKitP349QueryAvailableEquipmentIcon(target,CustomKitP349DirectoryTrace.generation,available,192)||!directoryReadLive())return;
 for(U i=0;i<192;i++){row->icon[i]=available[i];if(!available[i])break;}
 select.add("PictureNode");if(!uiLine(select.b)||!directoryReadLive())return;
 TextBuffer texture;texture.add("hudBuilder.setPictureNodeTexture \"");texture.add(row->icon);texture.add("\"");
 if(!texture.ok||!uiLine(texture.b))return;
 TextBuffer parent;parent.add("hudBuilder.setActiveObject CKXPPanel CKXPIcon");parent.number(slot);
 if(uiLine(parent.b))uiLine("hudBuilder.setNodeShowVariable SpawnShow");
}
static void ShowDirectory(U direction){
 if(DirectoryBusy||DirectoryBorrowDepth||DirectoryResetPending)return;
 U old=CustomKitP349DirectoryTrace.generation;BuildDirectory();DirectoryReadBorrow borrow;if(!borrow.live())return;if(old!=CustomKitP349DirectoryTrace.generation||!direction)CustomKitP349DirectoryTrace.page=0;
 U pages=(CustomKitP349DirectoryTrace.count+7)/8;if(!pages)pages=1;
 if(direction==1&&CustomKitP349DirectoryTrace.page+1<pages)++CustomKitP349DirectoryTrace.page;
 if(direction==2&&CustomKitP349DirectoryTrace.page)--CustomKitP349DirectoryTrace.page;
 if(CustomKitP349DirectoryTrace.page>=pages)CustomKitP349DirectoryTrace.page=pages-1;
 for(U i=0;i<8;i++){
  TextBuffer select;select.add("hudBuilder.setActiveObject CKXPPanel CKXPRow");select.number(i);select.add("TextNode");if(!uiLine(select.b)||!borrow.live())return;
  TextBuffer text;text.add("hudBuilder.setTextNodeString \"");U index=CustomKitP349DirectoryTrace.page*8+i;
  if(index<CustomKitP349DirectoryTrace.count){DirectoryRow* row=&CustomKitP349DirectoryTrace.rows[index];text.add("T");text.number(row->team);text.add(" K");text.number(row->kit);text.add(" S");text.number(row->slot);text.add(" / ");text.add(row->name);if(row->status==1)text.add(" [unlock pending]");else if(row->status==2)text.add(" [no icon]");else if(row->status==3)text.add(" [locked]");else if(row->status==4)text.add(" [unlock allowed]");else if(row->level){text.add(" [L");text.number(row->level);text.add("]");}}
  else text.add("-");text.add("\"");if(!text.ok||!uiLine(text.b)||!borrow.live())return;
  ShowRowIcon(i,index<CustomKitP349DirectoryTrace.count?&CustomKitP349DirectoryTrace.rows[index]:0);if(!borrow.live())return;
 }
 if(!uiLine("hudBuilder.setActiveObject CKXPPanel CKXPMessageTextNode")||!borrow.live())return;
 TextBuffer heading;heading.add("hudBuilder.setTextNodeString \"P2.2 refs ");heading.number(CustomKitP349DirectoryTrace.count);heading.add(" / page ");heading.number(CustomKitP349DirectoryTrace.page+1);heading.add("/");heading.number(pages);heading.add(" / deployment unchanged\"");uiLine(heading.b);
}
