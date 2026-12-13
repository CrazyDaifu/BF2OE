#include <windows.h>
#include <cstdio>
#include <cstring>
#include "AmmoProfilePolicy.h"

using u8 = unsigned char;
using u32 = unsigned;

template<class T> static T& field(void* object,int offset){return *reinterpret_cast<T*>((u8*)object+offset);}
template<class T> static T method(void* object,u32 offset){return reinterpret_cast<T>(field<void*>(field<void*>(object,0),offset));}
template<class T> static T engine(u32 address){return reinterpret_cast<T>(address);}
using VoidMethod = void (__thiscall*)(void*);

struct Identity {void* object;};
struct ActionOwnerSession {Identity actor,weapon;void* context;};
static void ActionOwnerClear(ActionOwnerSession& owner){owner={};}
static bool ActionOwnerCapture(ActionOwnerSession& owner,void* actor,void* weapon){
 owner={{actor},{weapon},field<void*>(weapon,0x1a4)};return owner.context!=nullptr;
}
static bool ActionOwnerLive(const ActionOwnerSession& owner,void* actor,void* weapon){
 return actor&&weapon&&owner.actor.object==actor&&owner.weapon.object==weapon&&owner.context==field<void*>(weapon,0x1a4);
}

static u8 actor[8],weapon[0x200],soundComponentStorage[0x60],context[0x60],factory[8];
static void* soundComponent=soundComponentStorage+4;
static char startup,otherTrigger,arbitraryBundle,instance;
static const char weaponName[]="fixture_weapon";
static bool selected=true,hasMember=true,canClaimFirst=true,firstSpent=false;
static bool creationFails=false,badSample=false,backendReady=true,triggerDuringCreation=false;
static int profileIndex=-1;
static u32 now=100,created=0,nativePlays=0,customPlays=0,stopped=0,released=0;
static char lastSound[96];
static u8* mockAudio;

static struct MockRegisteredProfile {WeaponProfile::Profile profile;u32 status,generation,issued;void* factory;} WeaponProfiles[1];
static void* local_actor(){return actor;}
static void* inspect_weapon(void*){return selected?weapon:nullptr;}
namespace LocalInfantryAccess {static bool aliveAndControlled(void* p){return p==actor;}}
static u32 clock_ms(){return now;}
static u32 DisplayPoseThread(){return 1;}
static u32 image_base(){return 0x400000;}
static int WeaponProfileIndex(void*){return profileIndex;}
static const char* WeaponProfileTemplateName(void*,u32& length){length=sizeof(weaponName)-1;return weaponName;}
static void* RootNamedTrigger(void*,const char* name){return std::strcmp(name,"startup")?nullptr:&startup;}
static bool RootPlayedMember(void*,void*,void* member,void*& trigger){trigger=&startup;return hasMember&&member==&instance;}
static bool EquipmentClaimNativeFirstDraw(void*,void*){
 if(!canClaimFirst||firstSpent)return false;
 firstSpent=true;return true;
}

static void __fastcall NativePlay(void*,void*){++nativePlays;}
static void __fastcall Stop(void*,void*){++stopped;}
static void __fastcall Release(void*,void*){++released;}
static void __fastcall Provider(void*,void*,void*){}
static bool __fastcall PlaySample(void*,void*,int sample,int loops){
 if(badSample||sample!=0||loops!=1)return false;
 ++customPlays;return true;
}
static u8 nativeSound[12],customSound[24],definition[0x84],nativeTable[0x18];
static void* ReloadSoundBackendModule(){return backendReady?mockAudio:nullptr;}
static void* NativeSoundExplicit(void* owner,const char* name){
 if(owner!=weapon)return nullptr;
 ++created;std::strcpy(lastSound,name);
 if(triggerDuringCreation)AmmoProfile::Reject("test.ini");
 return creationFails?nullptr:customSound;
}

#define BF2OE_DEPLOY_SOUND_FIXTURE
#include "EquipmentDeploySound.h"

template<class T> static void SetEntry(u32 slot,u32 target,T function){
 field<void*>(mockAudio,0x3b128+slot)=mockAudio+target;
 mockAudio[target]=0xe9;
 field<u32>(mockAudio,target+1)=u32(function)-u32(mockAudio+target+5);
}

static bool SetProfile(const char* lines,const char* source="test.ini"){
 WeaponProfile::Profile profile;
 WeaponProfile::Parser parser;
 if(!parser.Read(lines,unsigned(std::strlen(lines)),profile))return false;
 std::strcpy(profile.weapon,weaponName);
 return AmmoProfile::StoreProfile(source,profile);
}

static void Request(){EquipmentDeploySoundDispatch(soundComponent,nullptr,8);}
static void Accept(u32 choice=3){EquipmentDeploySoundAccepted(context,&startup,&arbitraryBundle,&instance,choice);}

static void RunChecks(const char*& failure,unsigned& checks){
#define VERIFY(condition) do {++checks;if(!(condition)){failure=#condition;return;}}while(false)
 mockAudio=(u8*)VirtualAlloc(nullptr,0x3b200,MEM_RESERVE|MEM_COMMIT,PAGE_EXECUTE_READWRITE);
 VERIFY(mockAudio!=nullptr);
 SetEntry(4,0x16b30,&Release);SetEntry(0x20,0x171e0,&PlaySample);
 SetEntry(0x34,0x160d0,&Stop);SetEntry(0x3c,0x158f0,&Provider);
 FlushInstructionCache(GetCurrentProcess(),mockAudio,0x3b200);
 field<void*>(nativeSound,0)=nativeTable;
 field<void*>(nativeTable,0x14)=reinterpret_cast<void*>(&NativePlay);
 field<void*>(customSound,0)=mockAudio+0x3b128;
 field<void*>(customSound,0xc)=definition;
 field<void*>(definition,0)=mockAudio+0x3b1a0;
 field<u32>(definition,8)=1;
 field<u32>(definition,0x7c)=100;
 field<u32>(definition,0x80)=104;
 field<void*>(weapon,0x190)=soundComponent;
 field<void*>(weapon,0x1a4)=context;
 field<void*>(soundComponent,-4)=weapon;
 field<void*>(soundComponent,0)=engine<void*>(0x8f5f30);
 field<void*>(soundComponent,0x30)=nativeSound;
 field<u8>(soundComponent,0x49)=1;
 field<void*>(context,0x48)=factory;
 field<void*>(factory,0)=engine<void*>(0x940c74);

 VERIFY(SetProfile("Sound.deploy.1 S_Ordinary\nSound.deploy.first S_First\n"));
 Request();VERIFY(equipment_deploy_pending.component&&nativePlays==0);
 EquipmentDeploySoundAccepted(context,&otherTrigger,&arbitraryBundle,&instance,3);VERIFY(customPlays==0);
 hasMember=false;Accept();VERIFY(customPlays==0&&!firstSpent);hasMember=true;
 Accept();VERIFY(customPlays==1&&firstSpent&&std::strcmp(lastSound,"S_First")==0);
 Accept();VERIFY(customPlays==1&&nativePlays==0);
 Request();Accept();VERIFY(customPlays==2&&std::strcmp(lastSound,"S_Ordinary")==0&&stopped==1&&released==1);
 creationFails=true;Request();Accept();VERIFY(customPlays==2&&nativePlays==1);creationFails=false;
 badSample=true;Request();Accept();VERIFY(customPlays==2&&nativePlays==2);badSample=false;
 Request();now+=151;EquipmentDeploySoundTick();VERIFY(customPlays==2&&nativePlays==3);
 Request();selected=false;Accept();VERIFY(customPlays==2&&nativePlays==3);selected=true;

 Request();VERIFY(SetProfile("Sound.deploy.1 S_Changed\n"));
 Accept();VERIFY(customPlays==2&&nativePlays==4);
 Request();VERIFY(SetProfile("Sound.deploy.1 S_Duplicate\n","other.ini"));
 Accept();VERIFY(customPlays==2&&nativePlays==5);
 Request();VERIFY(nativePlays==6&&!equipment_deploy_pending.component);
 AmmoProfile::Remove("other.ini");
 triggerDuringCreation=true;Request();Accept();triggerDuringCreation=false;
 VERIFY(customPlays==2&&nativePlays==7);

 VERIFY(SetProfile("Action.deploy.first explicit_trigger\nSound.deploy.first S_CustomFirst\n"));
 firstSpent=false;Request();Accept();VERIFY(nativePlays==8&&customPlays==2&&!firstSpent);
 Request();Accept(2);VERIFY(nativePlays==8&&customPlays==3&&std::strcmp(lastSound,"S_CustomFirst")==0);
 VERIFY(SetProfile("Candidate.deploy.1 unresolved_bundle\nSound.deploy.1 S_Unmatched\nSound.deploy.2 S_Unmatched2\n"));
 Request();VERIFY(nativePlays==9&&!equipment_deploy_pending.component);
 VERIFY(SetProfile("Sound.deploy.1 off\nSound.deploy.first off\n"));
 Request();VERIFY(nativePlays==10&&!equipment_deploy_pending.component);
 VERIFY(SetProfile("Sound.deploy.1 S_Ordinary\n"));
 backendReady=false;Request();VERIFY(nativePlays==11&&!equipment_deploy_pending.component);backendReady=true;
 firstSpent=false;Request();Accept();VERIFY(firstSpent&&customPlays==3&&nativePlays==12);

 profileIndex=0;
 WeaponProfiles[0].status=WeaponProfiles[0].issued=1;
 WeaponProfiles[0].generation=10;
 WeaponProfiles[0].factory=factory;
 WeaponProfiles[0].profile.deploySounds[1].mode=WeaponProfile::Explicit;
 std::strcpy(WeaponProfiles[0].profile.deploySounds[1].name,"S_RegisteredAlternative");
 Request();Accept();VERIFY(customPlays==3&&equipment_deploy_pending.component);
 Accept(1);VERIFY(customPlays==4&&std::strcmp(lastSound,"S_RegisteredAlternative")==0);
 EquipmentDeploySoundCancel(soundComponent);VERIFY(!equipment_deploy_active.sound&&stopped==4&&released==6);
 VERIFY(created==7);
#undef VERIFY
}

extern "C" void CALLBACK Run(HWND,HINSTANCE,LPSTR,int){
 const char* failure="";unsigned checks=0;
 RunChecks(failure,checks);
 std::FILE* result=nullptr;
 if(!fopen_s(&result,"deploy-sound-fixture.txt","w")){
  std::fprintf(result,"%u\n%s\n",checks,failure);std::fclose(result);
 }
 if(mockAudio)VirtualFree(mockAudio,0,MEM_RELEASE);
}
