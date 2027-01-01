// Source-extracted pure checks for FB-01/FB-03. The Python test replaces the
// @@...@@ markers with the current production function/state text; nothing
// here links or runs the game.
#include <windows.h>
#include <cstdio>
#include <cstring>

typedef unsigned int u32;
struct RuntimeConfigStub {u32 aimMode;} RuntimeConfig;
static void* localActor=0;
static void* localPlayer=0;
static void* actorKit=0;

static void* local_actor(){return localActor;}
namespace LocalInfantryAccess {static void* currentLocalPlayer(){return localPlayer;}}
template<class T> static T& field(void* p,unsigned offset){return *reinterpret_cast<T*>(static_cast<unsigned char*>(p)+offset);}
static bool bolt_template(void* z){return z&&*reinterpret_cast<unsigned char*>(z)!=0;}
static void* DefaultSideZoomComponent(void* weapon){return weapon?field<void*>(weapon,0x18c):0;}
namespace WeaponProfile {static const u32 SideZoomFovInherit=0xffffffffu;static const u32 SideZoomFovUnconfigured=0xfffffffeu;}

// ---- production text (replaced by test_weapon_multi_zoom_side.py) ----
@@ROOT_AIM_LEVEL@@
@@SIDE_LEVEL@@
@@SIDE_FOV_POLICY@@
@@SIDE_MAIN_STATE@@
// ---------------------------------------------------------------------

struct Checks {
 unsigned count=0;
 const char* failure=nullptr;
 void Verify(bool result,const char* name){if(result)++count;else if(!failure)failure=name;}
};

extern "C" void CALLBACK Run(HWND,HINSTANCE,LPSTR,int){
 Checks checks;
 // Root ADS reload level policy: level 0/1 keeps every mode/template; level>1
 // opens only for click/hold aim and non-bolt templates.
 unsigned char z0[0x10]={0},z1[0x10]={0},z2[0x10]={0},z3[0x10]={0},z7[0x10]={0};
 field<u32>(z0,0xc)=0;field<u32>(z1,0xc)=1;field<u32>(z2,0xc)=2;field<u32>(z3,0xc)=3;field<u32>(z7,0xc)=7;
 for(unsigned aim=0;aim<=3;++aim){
  RuntimeConfig.aimMode=aim;
 checks.Verify(RootAimLevelAllowed(z0)&&RootAimLevelAllowed(z1),"root: hip and first ADS level always allowed");
 checks.Verify(RootAimLevelAllowed(z2)==(aim<=1),"root: higher level opens only for click/hold aim");
 }
 RuntimeConfig.aimMode=1;
 checks.Verify(RootAimLevelAllowed(z3)&&RootAimLevelAllowed(z7),"root: higher non-bolt levels allowed in hold aim");
 z3[0]=1;z7[0]=1;
 checks.Verify(!RootAimLevelAllowed(z3)&&!RootAimLevelAllowed(z7),"root: bolt templates stay level-1-only");
 z0[0]=1;z1[0]=1;
 checks.Verify(RootAimLevelAllowed(z0)&&RootAimLevelAllowed(z1),"root: bolt hip/first ADS still allowed");
 RuntimeConfig.aimMode=2;z3[0]=0;z7[0]=0;
 checks.Verify(!RootAimLevelAllowed(z3)&&!RootAimLevelAllowed(z7),"root: hybrid higher level remains native");

 // SIDE level policy: level 0/1 unchanged; higher only with allowHigherLevels
 // and click/hold aim.
 for(unsigned aim=0;aim<=3;++aim){
  checks.Verify(DefaultSideLevelEligible(0,aim,false)&&DefaultSideLevelEligible(1,aim,false),"side: level 0/1 allowed strictly");
  checks.Verify(DefaultSideLevelEligible(0,aim,true)&&DefaultSideLevelEligible(1,aim,true),"side: level 0/1 allowed with temporary mode");
  checks.Verify(!DefaultSideLevelEligible(2,aim,false)&&!DefaultSideLevelEligible(7,aim,false),"side: strict capability rejects higher levels");
  checks.Verify(DefaultSideLevelEligible(2,aim,true)==(aim<=1)&&DefaultSideLevelEligible(7,aim,true)==(aim<=1),"side: temporary higher level only in click/hold aim");
 }

 // Generic SIDE FOV: multi-level main without explicit side FOV uses 1x.
 checks.Verify(!DefaultSideMultiLevelHipFov(WeaponProfile::SideZoomFovInherit,0),"fov: count 0 keeps old path");
 checks.Verify(!DefaultSideMultiLevelHipFov(WeaponProfile::SideZoomFovInherit,1),"fov: count 1 keeps old path");
 checks.Verify(!DefaultSideMultiLevelHipFov(WeaponProfile::SideZoomFovInherit,2),"fov: single ADS level keeps main FOV");
 checks.Verify(DefaultSideMultiLevelHipFov(WeaponProfile::SideZoomFovInherit,3),"fov: inherited side FOV on multi-level uses hip");
 checks.Verify(DefaultSideMultiLevelHipFov(WeaponProfile::SideZoomFovInherit,7),"fov: wf_axmc inherited side FOV uses hip");
 checks.Verify(DefaultSideMultiLevelHipFov(WeaponProfile::SideZoomFovUnconfigured,7),"fov: unconfigured multi-level side FOV uses hip");
 checks.Verify(!DefaultSideMultiLevelHipFov(WeaponProfile::SideZoomFovUnconfigured,2),"fov: unconfigured single level keeps ratio fallback");
 checks.Verify(!DefaultSideMultiLevelHipFov(0,7)&&!DefaultSideMultiLevelHipFov(500,7)&&!DefaultSideMultiLevelHipFov(3000,7),"fov: explicit values are never replaced");

 // Temporary main-level memory identity/lifecycle (source-extracted production
 // block; synthetic actor/weapon only).
 unsigned char actor[0x210]={0},weapon[0x1a0]={0},other[0x1a0]={0},zoom[0x20]={0};
 unsigned char player[8]={0};
 localActor=actor;localPlayer=player;
 field<void*>(actor,0x1f0)=actorKit=actor+0x100;
 field<u32>(weapon,0x10)=0x1234;field<u32>(other,0x10)=0x1234;
 checks.Verify(DefaultSideMainSync(actor,weapon),"memory: sync captures the live identity");
 field<void*>(weapon,0x18c)=zoom;field<u32>(zoom,0xc)=1;
 default_side_main.mainLevel=3;default_side_main.pendingEntry=true;
 u32 level=0;
 checks.Verify(DefaultSideSavedMainLevel(weapon,level)&&level==3,"memory: saved main level is readable");
 checks.Verify(DefaultSideTemporaryMainActive(),"memory: pending temporary main is active");
 checks.Verify(DefaultSideEntryPending(actor,weapon),"bridge: downgraded pending entry is visible at level 1");
 field<u32>(zoom,0xc)=2;
 checks.Verify(!DefaultSideEntryPending(actor,weapon),"bridge: pending entry is not reported at a higher level");
 field<u32>(zoom,0xc)=1;
 checks.Verify(!DefaultSideSavedMainLevel(other,level)&&level==0,"memory: another weapon sees no saved level");
 localPlayer=player+1;
 checks.Verify(!DefaultSideSavedMainLevel(weapon,level)&&!DefaultSideTemporaryMainActive(),"memory: player change invalidates saved level");
 localPlayer=player;
 checks.Verify(DefaultSideSavedMainLevel(weapon,level),"memory: restored player identity works again");
 localActor=actor+0x80;
 checks.Verify(!DefaultSideSavedMainLevel(weapon,level),"memory: actor change invalidates saved level");
 localActor=actor;
 field<void*>(actor,0x1f0)=static_cast<unsigned char*>(actorKit)+0x10;
 checks.Verify(!DefaultSideSavedMainLevel(weapon,level),"memory: kit change invalidates saved level");
 field<void*>(actor,0x1f0)=actorKit;
 checks.Verify(DefaultSideSavedMainLevel(weapon,level),"memory: same identity readable after kit restore");
 DefaultSideMainClear();
 checks.Verify(!DefaultSideTemporaryMainActive()&&!DefaultSideSavedMainLevel(weapon,level),"memory: clear drops saved level");

 FILE* report=std::fopen("weapon-multi-zoom-side-fixture.txt","wb");
 if(!report)ExitProcess(2);
 std::fprintf(report,"%u\n%s\n",checks.count,checks.failure?checks.failure:"");
 std::fclose(report);
 if(checks.failure)ExitProcess(1);
}
