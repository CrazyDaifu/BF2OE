// P3 private-pack loadout editor; no existing-resource file writes.
typedef unsigned int U;
typedef unsigned char B;
static void* copyBytes(void* dst,const void* src,U n){for(U i=0;i<n;i++)((volatile B*)dst)[i]=((const volatile B*)src)[i];return dst;}
static void* fillBytes(void* dst,int value,U n){for(U i=0;i<n;i++)((volatile B*)dst)[i]=(B)value;return dst;}
struct Str {U proxy;union{char text[16];const char* data;};U length,capacity;};
static_assert(sizeof(Str)==28,"O150 string ABI");
typedef void (__thiscall* Ctor)(Str*,const char*);
typedef void (__thiscall* Dtor)(Str*);
typedef U (__thiscall* Load)(void*,U,U,U,U,U,U,U,U,U,U);
extern "C" {

struct Stats {U magic,version,loads,hudMain,attempts,missing,badPack,mountResult,reachable,bootstrap,ready,opens,closed,busy,outputLength,originalResult,generation,kitEvents;char lastPath[192],output[192],kits[14][64];};
__declspec(dllexport) volatile Stats CustomKitP349ExternalTrace={0x31505843,1};
struct IconStats {U magic,version,calls,lastHud,lastKit,lastLength;char paths[16][192];};
__declspec(dllexport) volatile IconStats CustomKitP349OriginalIconTrace={0x31494358,1};
struct MountStats {U magic,calls,fs,vptr,mode,attempts,ready,reason;};
__declspec(dllexport) volatile MountStats CustomKitP349MountTrace={0x32504d43};
struct LineStats {U magic,calls,acks,skipped,errors,lastLength;char lastLine[260],lastError[192];};
__declspec(dllexport) volatile LineStats CustomKitP349UiLineTrace={0x32494c43};
}
#include "pack_identity.h"
#include "../owned_resource_path.hpp"
static bool Busy=false;
extern "C" __declspec(dllexport) U __cdecl CustomKitP349ApplyLauncherLayout();
static void BuildDirectory();
static void ShowDirectory(U direction);
static void ResetDirectory();
static void ResetIconResourceCache();
static void ResetEditor();
static void NotifyProgressionUi();
static void BeginUnlockNoticeHud();
static bool HandleUnlockNoticeCommand(const char*);
static void SealUnlockNoticeHud();
static void ResetPanelLayout();
static bool HandleEditorCommand(const char*);
static U SavedIconHud(U,U);
static U field(U p,U n){return *(U*)(p+n);}
static bool copyString(const Str* s,char* dst,U limit){
 if(!s||s->capacity<s->length||s->capacity>1048576||s->length>=limit)return false;
 const char* p=s->capacity<16?s->text:s->data;if(!p)return false;
 for(U i=0;i<s->length;i++)dst[i]=p[i];dst[s->length]=0;return true;
}
#include "EquipmentResource.hpp"
static bool equals(const char* a,const char* b){for(U i=0;i<192;i++){char x=a[i],y=b[i];if(x>='A'&&x<='Z')x+=32;if(y>='A'&&y<='Z')y+=32;if(x!=y)return false;if(!x)return true;}return false;}
#include "UnifiedMcxResource.hpp"
#include "DirectInspectResource.hpp"
#include "ui_rules.hpp"
#include "unlock_policy.hpp"
#include "progression.hpp"
static bool AccessRequired=false;
static long AccessDrawn=-1;
static bool accessLocked(){return AccessRequired&&LoadoutAccessState==0;}
static void renderAccess();
static bool hudMain(const char* p){U n=0;while(p[n]&&n<191)n++;U at=n;while(at&&p[at-1]!='/'&&p[at-1]!='\\')at--;return equals(p+at,"HudSetupMain.con");}
// Editor-pack integrity helpers begin. The original pack keeps its exact identity.
struct PackDigest {U total,read,hash,editorHash;B tail[86];};
static U packWord(const B* p){return (U)p[0]|((U)p[1]<<8)|((U)p[2]<<16)|((U)p[3]<<24);}
static void beginPackDigest(PackDigest& d,U total){d.total=total;d.read=0;d.hash=2166136261u;d.editorHash=2166136261u;}
static bool appendPackDigest(PackDigest& d,const B* bytes,U count){
 if(d.read>d.total||count>d.total-d.read)return false;
 U tailAt=d.total>=86?d.total-86:d.total,checksumAt=d.total>=86?d.total-24:d.total;
 for(U i=0;i<count;i++){
  U at=d.read++;B value=bytes[i];
  if(at==checksumAt)d.editorHash=d.hash;
  d.hash=(d.hash^value)*16777619u;
  // The personalized checksum covers the whole ZIP, with only its own four bytes zeroed.
  if(at>=checksumAt)d.editorHash=(d.editorHash^(at<checksumAt+4?0:value))*16777619u;
  if(at>=tailAt)d.tail[at-tailAt]=value;
 }
 return true;
}
static bool validPackDigest(const PackDigest& d){
 if(d.read!=d.total||d.total>33554432u)return false;
 if(d.total==PackBytes&&d.hash==PackFNV)return true;
 if(d.total<86)return false;
 const B* e=d.tail;const B* footer=e+22;
 // A single-disk ordinary ZIP ends in EOCD plus exactly this 64-byte comment.
 if(packWord(e)!=0x06054b50u||e[4]||e[5]||e[6]||e[7]||e[20]!=64||e[21])return false;
 U entries=(U)e[8]|((U)e[9]<<8);
 if(!entries||e[8]!=e[10]||e[9]!=e[11])return false;
 U directoryBytes=packWord(e+12),directoryAt=packWord(e+16),eocdAt=d.total-86;
 if(directoryAt>eocdAt||directoryBytes!=eocdAt-directoryAt)return false;
 const B magic[16]={'B','F','2','O','E','C','K','E','D','I','T','O','R','1',0,0};
 for(U i=0;i<16;i++)if(footer[i]!=magic[i]||footer[16+i]!=PackIdentity[i])return false;
 if(packWord(footer+32)!=d.total||packWord(footer+36)!=1||packWord(footer+40)!=d.editorHash||packWord(footer+44)!=PackFNV)return false;
 for(U i=48;i<64;i++)if(footer[i])return false;
 return true;
}
// Editor-pack integrity helpers end.
static bool ownPack(OwnedResourcePath::Wide (&path)[OwnedResourcePath::WideCapacity]){
 if(!OwnedResourcePath::gameFile(path,"BF2OE\\resources\\BF2OE.CustomKit.Experimental.zip"))return false;
 typedef U (__stdcall* Size)(void*,U*);typedef int (__stdcall* Read)(void*,void*,U,U*,void*);typedef int (__stdcall* Close)(void*);
 void* f=OwnedResourcePath::openRead(path);
 if(!f){CustomKitP349ExternalTrace.missing++;return false;}
 B bytes[1024];U got=0,high=0,total=(*(Size*)0x87f198)(f,&high),remaining=total;PackDigest digest;beginPackDigest(digest,total);
 bool ok=!high&&total<=33554432u;
 while(ok&&remaining){U want=remaining>1024?1024:remaining;ok=(*(Read*)0x87f0dc)(f,bytes,want,&got,0)&&got==want;if(ok){ok=appendPackDigest(digest,bytes,got);remaining-=got;}}
 (*(Close*)0x87f15c)(f);if(!ok||remaining||!validPackDigest(digest)){CustomKitP349ExternalTrace.badPack++;return false;}return true;
}
static bool reachable(void* fs){
 Str s;(*(Ctor*)0x87f46c)(&s,"Menu/BF2OECKXP/meta/native.identity");
 void* f=((void* (__thiscall*)(void*,Str*,U,U,U))(*(U**)fs)[6])(fs,&s,2,0,0);(*(Dtor*)0x87f228)(&s);if(!f)return false;
 B bytes[16];U got=((U (__thiscall*)(void*,void*,U))(*(U**)f)[4])(f,bytes,16);((void (__thiscall*)(void*))(*(U**)f)[2])(f);
 if(got!=16)return false;for(U i=0;i<16;i++)if(bytes[i]!=PackIdentity[i])return false;return true;
}
extern "C" __declspec(naked) void CustomKitP349OriginalLoad(){__asm{push ebp
 mov ebp,esp
 sub esp,0160h
 push 06A11F9h
 ret}}
static bool mountPack(void* fs){
 ResetIconResourceCache();
 CustomKitP349MountTrace.fs=(U)fs;CustomKitP349MountTrace.vptr=fs?*(U*)fs:0;
 if(!fs||*(U*)fs!=0x910950){CustomKitP349MountTrace.reason=1;return false;}
 if(!*((B*)fs+0x6d)){CustomKitP349MountTrace.reason=2;return false;}
 ++CustomKitP349MountTrace.attempts;
 OwnedResourcePath::Wide wide[OwnedResourcePath::WideCapacity];
 if(!ownPack(wide)){CustomKitP349MountTrace.reason=3;return false;}
 if(!reachable(fs)){
  char path[OwnedResourcePath::Utf8Capacity];
  if(!OwnedResourcePath::utf8(wide,path)){CustomKitP349MountTrace.reason=3;return false;}
  Str zip,prefix;(*(Ctor*)0x87f46c)(&zip,path);(*(Ctor*)0x87f46c)(&prefix,"Menu");
  CustomKitP349ExternalTrace.mountResult=((U (__thiscall*)(void*,Str*,Str*,U))0x69c300)(fs,&zip,&prefix,1);
  (*(Dtor*)0x87f228)(&prefix);(*(Dtor*)0x87f228)(&zip);
 }
 if(!reachable(fs)){CustomKitP349MountTrace.reason=4;return false;}
 ++CustomKitP349MountTrace.ready;CustomKitP349MountTrace.reason=0;return true;
}
extern "C" __declspec(dllexport) void __cdecl CustomKitP349ObserveMount(void* fs,U mode){
 ++CustomKitP349MountTrace.calls;CustomKitP349MountTrace.mode=mode;
 if(CustomKitP349Enabled&&(mode&255)&&!Busy){Busy=true;mountPack(fs);Busy=false;}
}
static void bootstrap(void* console){
 ResetIconResourceCache();
 AccessRequired=false;AccessDrawn=-1;
 BeginUiRulesHud();
 BeginUnlockPolicyHud();
 BeginProgressionHud();
 BeginUnlockNoticeHud();
 ++CustomKitP349ExternalTrace.attempts;
 void* fs=*(void**)0x9ffca8;
 // Never force the mounting flag after HUD setup. Only read already mounted data.
 if(!fs||*(U*)fs!=0x910950){EndUiRulesHud();EndUnlockPolicyHud();return;}
 if(!reachable(fs)&&!mountPack(fs)){EndUiRulesHud();EndUnlockPolicyHud();return;}++CustomKitP349ExternalTrace.reachable;
 Str filename,args[8],output;(*(Ctor*)0x87f46c)(&filename,"/Menu/BF2OECKXP/ui/init.con");
 for(U i=0;i<8;i++)(*(Ctor*)0x87f46c)(&args[i],"");(*(Ctor*)0x87f46c)(&output,"");
 ++CustomKitP349ExternalTrace.bootstrap;
 ((Load)CustomKitP349OriginalLoad)(console,(U)&filename,(U)&args[0],(U)&args[1],(U)&args[2],(U)&args[3],(U)&args[4],(U)&args[5],(U)&args[6],(U)&args[7],(U)&output);
 CustomKitP349ExternalTrace.outputLength=output.length;char text[192];if(copyString(&output,text,192))for(U i=0;i<192;i++){CustomKitP349ExternalTrace.output[i]=text[i];if(!text[i])break;}
 (*(Dtor*)0x87f228)(&output);for(U i=0;i<8;i++)(*(Dtor*)0x87f228)(&args[i]);(*(Dtor*)0x87f228)(&filename);
 EndUiRulesHud();
 EndUnlockPolicyHud();
 CustomKitP349ApplyLauncherLayout();renderAccess();
}
extern "C" __declspec(dllexport) U __fastcall CustomKitP349LoadHook(void* console,void*,U a,U b,U c,U d,U e,U f,U g,U h,U i,U j){
 char path[192];bool hasPath=copyString((Str*)a,path,192),matched=hasPath&&hudMain(path);
 bool mcx=hasPath&&UnifiedMcxResourceGraphPath(path);
 bool mk47=hasPath&&WeaponProfileGraphIndex(path)==WeaponProfileIdMk47&&WeaponProfileRegistrations[WeaponProfileIdMk47].adapter==WeaponProfileAdapterMk47Native;
 if(hasPath&&!mcx&&!mk47)AmmoProfileObserve(path);
 if(!Busy){++CustomKitP349ExternalTrace.loads;if(hasPath)for(U k=0;k<192;k++){CustomKitP349ExternalTrace.lastPath[k]=path[k];if(!path[k])break;}}
 // Keep the mod-owned script path. Generic lifecycle uses only optional
 // markers in its loaded animation tree; never inject a weapon demo here.
 U result;
 if(mcx){
  ++UnifiedMcxResourceDebug.matched;::UnifiedMcxResourceIssued=0;::WeaponProfileInvalidate(WeaponProfileIdMcx);
  U generation=::WeaponProfiles[WeaponProfileIdMcx].generation;void* profileFactory=::WeaponProfileLoadingFactory();
  bool ready=WeaponProfileLoad(WeaponProfileIdMcx);
  result=((Load)CustomKitP349OriginalLoad)(console,a,b,c,d,e,f,g,h,i,j);
  if(::WeaponProfiles[WeaponProfileIdMcx].generation==generation){
   if(ready&&::WeaponProfileComplete(WeaponProfileIdMcx,generation,profileFactory,result)){
    ::UnifiedMcxResourceIssued=1;++UnifiedMcxResourceDebug.loaded;
    UnifiedMcxResourceDebug.reason=McxResourceReady;
   }else{
    ++UnifiedMcxResourceDebug.missing;
    UnifiedMcxResourceDebug.reason=ready?McxNativeBindingFailed:McxProfileUnavailable;
   }
  }
 }else if(mk47){
  ::WeaponProfileInvalidate(WeaponProfileIdMk47);U generation=::WeaponProfiles[WeaponProfileIdMk47].generation;void* profileFactory=::WeaponProfileLoadingFactory();bool ready=WeaponProfileLoad(WeaponProfileIdMk47);
  // MK47's uploaded graph and resources remain native; no replacement script.
  result=((Load)CustomKitP349OriginalLoad)(console,a,b,c,d,e,f,g,h,i,j);
  if(ready)::WeaponProfileComplete(WeaponProfileIdMk47,generation,profileFactory,result);
 }else result=((Load)CustomKitP349OriginalLoad)(console,a,b,c,d,e,f,g,h,i,j);
 if(matched){++CustomKitP349ExternalTrace.hudMain;CustomKitP349ExternalTrace.originalResult=result;if(CustomKitP349Enabled&&!Busy){Busy=true;bootstrap(console);Busy=false;}else if(!CustomKitP349Enabled)++CustomKitP349ExternalTrace.closed;else ++CustomKitP349ExternalTrace.busy;}
 return result;
}
extern "C" U __cdecl CustomKitP349PrivateCommand(U cmd){
 if(!CustomKitP349Enabled||!cmd||field(cmd,0)!=0x90e218)return 0;
 if(field(cmd,0x20)!=1){if(UnlockPolicyBuilding)UnlockPolicyFailed=true;return 0;}
 char text[192];if(!copyString((Str*)field(cmd,0x24),text,192)){if(UnlockPolicyBuilding)UnlockPolicyFailed=true;return 0;}
 if(equals(text,"__ckxp_ready")){SealUiRulesHud();SealProgressionHud();SealUnlockNoticeHud();SealUnlockPolicyHud();++CustomKitP349ExternalTrace.ready;ResetPanelLayout();}
 else if(equals(text,"__ckxp_access")){if(UnlockPolicyBuilding)AccessRequired=true;}
 else if(HandleProgressionCommand(text)){}
 else if(HandleUnlockNoticeCommand(text)){}
 else if(HandleUnlockPolicyCommand(text)){}
 else if(HandleUiRuleCommand(text)){}
 else if(HandleEditorCommand(text)){}
 else if(equals(text,"__ckxp_open")){++CustomKitP349ExternalTrace.opens;ShowDirectory(0);}
 else if(equals(text,"__ckxp_close"))++CustomKitP349ExternalTrace.closed;
 else if(equals(text,"__ckxp_line_ack"))++CustomKitP349UiLineTrace.acks;
 else if(equals(text,"__ckxp_next"))ShowDirectory(1);
 else if(equals(text,"__ckxp_prev"))ShowDirectory(2);
 else return 0;
 typedef void (__thiscall* Assign)(U,const char*);(*(Assign*)0x87f404)(cmd+0xa4,"External pack P1 diagnostic observed.");*(B*)(cmd+0xa0)=1;return cmd+0xa4;
}
extern "C" __declspec(dllexport,naked) void CustomKitP349CommandHook(){__asm{pushad
 push ecx
 call CustomKitP349PrivateCommand
 add esp,4
 test eax,eax
 jz original
 mov [esp+28],eax
 popad
 ret
 original:
 popad
 push ebp
 mov ebp,esp
 sub esp,0FCh
 push 069174Dh
 ret}}

// Current gameLogic mapping is authoritative; observed setKit commands may be
// issued in either team order, including before the team1/slot0 map reset.
static bool safeName(const char* name);
static U refreshKitName(U team,U position){
 if(team<1||team>2||position>6)return 0;
 U k=(team-1)*7+position,logic=*(U*)0x99ef80;
 if(!logic){CustomKitP349ExternalTrace.kits[k][0]=0;return 0;}
 U vt=field(logic,0);
 if((vt!=0x8aad20&&vt!=0x8aa9e8)||field(vt,0x144)!=0x4f1090){CustomKitP349ExternalTrace.kits[k][0]=0;return 0;}
 typedef U (__thiscall* KitGet)(U,U,U);U kit=((KitGet)0x4f1090)(logic,team,position);
 if(!kit){CustomKitP349ExternalTrace.kits[k][0]=0;return 0;}
 typedef U (__thiscall* Get)(U);U table=field(kit,0);char name[64];
 if(!table||!field(table,0x10)||!field(table,0x28)||((Get)field(table,0x10))(kit)!=*(U*)0x91c244||
    !copyString((Str*)((Get)field(table,0x28))(kit),name,64)||!safeName(name)){
  CustomKitP349ExternalTrace.kits[k][0]=0;return 0;
 }
 for(U i=0;i<64;++i){CustomKitP349ExternalTrace.kits[k][i]=name[i];if(!name[i])break;}return kit;
}
extern "C" void __cdecl CustomKitP349ObserveKit(U cmd){
 if(!CustomKitP349Enabled||!cmd||field(cmd,0)!=0x895020||field(cmd,0x20)!=4||!field(cmd,0x24)||!field(cmd,0x28))return;
 U team=field(field(cmd,0x24),0),slot=field(field(cmd,0x28),0);if(team<1||team>2||slot>6)return;
 if(team==1&&slot==0){ResetProgressionRound();NotifyProgressionUi();++CustomKitP349ExternalTrace.generation;ResetDirectory();ResetEditor();for(U k=0;k<14;k++)CustomKitP349ExternalTrace.kits[k][0]=0;}
 char name[64];if(copyString((Str*)field(cmd,0x2c),name,64)){U k=(team-1)*7+slot;for(U i=0;i<64;i++){CustomKitP349ExternalTrace.kits[k][i]=name[i];if(!name[i])break;}++CustomKitP349ExternalTrace.kitEvents;bool complete=true;for(U n=0;n<14;n++)if(!CustomKitP349ExternalTrace.kits[n][0])complete=false;if(complete)NotifyProgressionUi();}
}
extern "C" __declspec(dllexport,naked) void CustomKitP349SetKitHook(){__asm{pushfd
 pushad
 push ecx
 call CustomKitP349ObserveKit
 add esp,4
 popad
 popfd
 push ebp
 mov ebp,esp
 sub esp,038h
 push 043A0C8h
 ret}}

// Caller supplies an already admitted current-round equipment template.
// This helper never grants equipment permission or retains engine pointers.
// 0=path, 1=stale/disabled, 2=no template, 3=no HUD, 4=empty/invalid path.
extern "C" __declspec(dllexport) U __cdecl CustomKitP349ValidateIconResource(const char* path);
static bool NormalizedIcon(char*,U);
static U ResolveAvailableIcon(char*,U);
static U ResolveIconResource(const char*,char*,U,bool,bool);
static U queryEquipmentIcon(U equipment,U generation,char* path,U capacity,bool requireResource){
 if(!path||!capacity)return 4;path[0]=0;
 if(!CustomKitP349Enabled||!generation||generation!=CustomKitP349ExternalTrace.generation)return 1;
 if(!equipment)return 2;
 typedef U (__thiscall* Query)(U,U);
 U hud=((Query)field(field(equipment,0),0x58))(equipment,*(U*)0x892edc);
 if(!hud)return 3;
 typedef U (__thiscall* Getter)(U,Str*);
 // Both declarations belong to the same WeaponHud component and use the same loader.
 // 5882DD proves weaponIcon +58; 5885E9 proves selectIcon +70.
 // Selection art identifies the item; some mods deliberately reuse an unrelated
 // weaponIcon (e.g. Claymore -> M249). Fall back only when selection art is absent.
 const U getters[2]={0x70,0x58};
 for(U i=0;i<2;i++){
  Str output;(*(Ctor*)0x87f46c)(&output,"");
  U result=((Getter)field(field(hud,0),getters[i]))(hud,&output);
  bool ok=result&&copyString((Str*)result,path,capacity)&&path[0];
  (*(Dtor*)0x87f228)(&output);
  // A nonempty declaration may name a missing asset. Both declarations use
  // the same mounted-file validation, regardless of equipment category.
  if(ok&&!requireResource)return 0;
  // Carry the actual winning filename to every HUD consumer. Normalization
  // may replace only that resolved stream, never run a second suffix search.
  if(ok&&ResolveAvailableIcon(path,capacity)==0)return 0;
 }path[0]=0;return 4;
}
extern "C" __declspec(dllexport) U __cdecl CustomKitP349QueryEquipmentIcon(U equipment,U generation,char* path,U capacity){return queryEquipmentIcon(equipment,generation,path,capacity,false);}
extern "C" __declspec(dllexport) U __cdecl CustomKitP349QueryAvailableEquipmentIcon(U equipment,U generation,char* path,U capacity){return queryEquipmentIcon(equipment,generation,path,capacity,true);}
// weaponHud.hudName getter: B420 5875AB dispatches vtable +44 with Str* output.
// Copy the declaration while its native string is alive; keep no HUD pointers.
extern "C" __declspec(dllexport) U __cdecl CustomKitP349ReadEquipmentHudName(U equipment,U generation,char* name,U capacity){
 if(!name||!capacity)return 4;name[0]=0;
 if(!CustomKitP349Enabled||!generation||generation!=CustomKitP349ExternalTrace.generation)return 1;
 if(!equipment)return 2;
 typedef U (__thiscall* Query)(U,U);U hud=((Query)field(field(equipment,0),0x58))(equipment,*(U*)0x892edc);
 if(!hud)return 3;
 Str output;(*(Ctor*)0x87f46c)(&output,"");typedef U (__thiscall* Getter)(U,Str*);
 U result=((Getter)field(field(hud,0),0x44))(hud,&output);
 bool ok=result&&copyString((Str*)result,name,capacity)&&name[0];
 (*(Dtor*)0x87f228)(&output);if(!ok){name[0]=0;return 4;}return 0;
}
#include "directory.hpp"
#include "progression_catalog.hpp"
#include "icon_cache.hpp"
#include "mouse_input_probe.hpp"
#include "interaction_state.hpp"
#include "editor.hpp"
#include "interaction.hpp"
// Observe exactly the original getter result; no second texture creation or substitution.
extern "C" __declspec(dllexport) U __cdecl CustomKitP349NativeIcon(U hud,void* output,U kit){
 typedef U (__thiscall* Getter)(U,void*);
 hud=SavedIconHud(hud,kit);
 U result=((Getter)field(field(hud,0),0x58))(hud,output);
 if(CustomKitP349Enabled&&result){
  U row=CustomKitP349OriginalIconTrace.calls%16;char path[192];
  if(copyString((Str*)result,path,192)){
   for(U i=0;i<192;i++){CustomKitP349OriginalIconTrace.paths[row][i]=path[i];if(!path[i])break;}
   CustomKitP349OriginalIconTrace.lastLength=((Str*)result)->length;
   CustomKitP349OriginalIconTrace.lastHud=hud;CustomKitP349OriginalIconTrace.lastKit=kit;++CustomKitP349OriginalIconTrace.calls;
  }
 }
 return result;
}
extern "C" __declspec(dllexport,naked) void CustomKitP349IconUnlockHook(){__asm{pushad
 push [ebp-01Ch]
 push ecx
 push esi
 call CustomKitP349NativeIcon
 add esp,12
 mov [esp+28],eax
 popad
 push 04687D4h
 ret}}
extern "C" __declspec(dllexport,naked) void CustomKitP349IconDefaultHook(){__asm{pushad
 push [ebp-01Ch]
 push eax
 push esi
 call CustomKitP349NativeIcon
 add esp,12
 mov [esp+28],eax
 popad
 push 0468A46h
 ret}}

#include "python_bridge.hpp"
#include "python_bootstrap.hpp"
