#include <windows.h>
#include <cstdio>
#include <cstring>
#include "AmmoProfilePolicy.h"

using u8=unsigned char;
using u32=unsigned;
template<class T> static T& field(void* object,u32 offset){return *(T*)((u8*)object+offset);}
template<class T> static T engine(u32 address){return reinterpret_cast<T>(address);}

alignas(4) static u8 actorData[0x300],weapon[0x1d0],context[0x50],factory[0xc];
alignas(4) static u8 bundles[2][0x30],records[2][0x10],clips[2][0x50];
static unsigned short bone=55,boneMap[70];
static unsigned now,plays,stops;
static const char* played;
static bool aimReady=true,blocked=false;

struct ActionOwnerSession {struct{void* object;} weapon;void* actor;void* context;};
static void ActionOwnerClear(ActionOwnerSession& owner){owner={};}
static bool ActionOwnerCapture(ActionOwnerSession& owner,void* actor,void* object){
 owner={{object},actor,context};return true;
}
static bool ActionOwnerLive(const ActionOwnerSession& owner,void* actor,void* object){
 return owner.actor==actor&&owner.weapon.object==object;
}
static void* local_actor(){return actorData;}
namespace LocalInfantryAccess {static bool aliveAndControlled(void* actor){return actor==local_actor();}}
static void* inspect_weapon(void*){return weapon;}
static bool AuthoredAimCurrent(void* object,void* animation){return aimReady&&object==weapon&&animation==context;}
static const char* WeaponProfileTemplateName(void*,u32& length){length=6;return "family";}
struct AimModeMemorySlot{u32 variant;};
static AimModeMemorySlot memory={};
static AimModeMemorySlot* aim_memory_find(void*){return &memory;}
static AimModeMemorySlot* aim_memory_store_slot(void*){return &memory;}
static void* aim_mode_named_object(void* map,const char* name){
 if(map!=bundles)return nullptr;
 if(!std::strcmp(name,"Open"))return bundles[0];
 if(!std::strcmp(name,"Close"))return bundles[1];
 return nullptr;
}
static bool WeaponProfileAimBundleReady(void* bundle,unsigned){return bundle!=nullptr;}
static void* McxSharedClipRecord(void* bundle){return bundle==bundles[0]?records[0]:records[1];}
static bool WeaponFireAsset(void* clip){return clip==clips[0]||clip==clips[1];}
static bool infantry_map(void*){return true;}
static u32 clock_ms(){return now;}
static bool aim_mode_input_allowed(void*,void*,void*){return true;}
static bool EquipmentReloadBlockedFor(void*,void*){return blocked;}
static bool aim_mode_deferred_conflict(void*){return false;}
static bool quick_movement_active(void*){return false;}
static struct{bool pending;} aim_mode_deferred={};
static u32 aim_mode_entry_barrier(){return 0;}
static void StopLocalActionSound(void*& active){if(active)++stops;active=nullptr;}
static void StartLocalActionSound(const WeaponProfile::SoundReference& cue,void*& active){
 StopLocalActionSound(active);
 if(cue.mode!=WeaponProfile::Explicit)return;
 played=cue.name;++plays;
 if(std::strcmp(played,"Missing"))active=&plays;
}
#include "AuthoredOpticInput.h"

alignas(4) static u8 skeleton[0xc],component[8],pose[70*72];
static struct {void* skeleton;} display_scope={skeleton};
static void* RootHierarchyReturnAddress=nullptr;
static bool DisplayPoseCanEvaluate(){return true;}
static bool RootSkeletonProfile(void* object){return object==skeleton;}
struct PoseMatrix {float a[16];};
static bool PoseRigid(const PoseMatrix&){return true;}
static PoseMatrix RootArmInterpolate(const PoseMatrix& from,const PoseMatrix& to,float weight){
 PoseMatrix result=from;
 result.a[12]+=weight*(to.a[12]-from.a[12]);
 return result;
}
static PoseMatrix PoseMul(PoseMatrix optic,const PoseMatrix& gun){optic.a[12]+=gun.a[12];return optic;}
static bool RootReadAssetFrame(void* animation,u32 track,u32 frame,PoseMatrix* output){
 if(!WeaponFireAsset(animation)||track!=bone||frame>=4)return false;
 static const float positions[2][4]={{10,7,3,0},{2,6,9,12}};
 *output={};
 output->a[12]=positions[animation==clips[1]][frame];
 return true;
}
static float displayed;
static bool DisplayOpticPublish(void*,void*,void*,u32,const PoseMatrix&,const PoseMatrix& rendered){
 displayed=rendered.a[12];
 return true;
}
#include "AuthoredOpticRender.h"

static bool bind(){return AuthoredOpticBind(local_actor(),weapon,context,false);}
static bool tick(u32 ms,bool held,bool pressed=false){now=ms;return AuthoredOpticMeleeEdge(local_actor(),weapon,context,held,pressed);}
static bool draw(u32 ms,float expected){
 now=ms;
 displayed=10000.0f;
 AuthoredOpticApply(skeleton,local_actor(),0);
 const float error=displayed-expected;
 return error>-.0001f&&error<.0001f;
}
static bool storeIni(const char* ini){
 WeaponProfile::Profile profile;
 WeaponProfile::Parser parser;
 if(!parser.Read(ini,(unsigned)std::strlen(ini),profile))return false;
 AmmoProfile::Copy(profile.weapon,"family");
 return AmmoProfile::StoreProfile("Objects/Weapons/Handheld/family/BF2OE/family.ini",profile);
}
static bool store(const char* suffix){
 char ini[320];
 std::snprintf(ini,sizeof(ini),"Action.optic.hip.toBase Open\nAction.optic.hip.toAlt Close\n%s",suffix);
 return storeIni(ini);
}

extern "C" void CALLBACK Run(HWND,HINSTANCE,LPSTR,int){
 unsigned checks=0;
 const char* failure="";
 const auto check=[&](bool okay,const char* message){++checks;if(!okay&&!*failure)failure=message;};
 field<void*>(actorData,0x288)=skeleton;
 field<void*>(skeleton,4)=pose;
 field<void*>(skeleton,8)=factory;
 field<void*>(weapon,0x1a4)=component;
 field<void*>(component,0)=engine<void*>(0x8f6ca0);
 field<void*>(component,4)=context;
 field<u8>(weapon,0x1cc)=1;
 field<void*>(context,0x48)=factory;
 field<void*>(factory,0)=engine<void*>(0x940c74);
 field<void*>(factory,8)=bundles;
 for(u32 i=0;i<2;++i){
  field<float>(bundles[i],0x1c)=.2f;
  field<unsigned short>(clips[i],0x3c)=4;
  field<void*>(records[i],0xc)=clips[i];
  field<u32>(clips[i],0x28)=1;
  field<unsigned short*>(clips[i],0x2c)=&bone;
  field<unsigned short*>(clips[i],0x30)=boneMap;
  field<u32>(clips[i],0x34)=bone;
 }
 check(store("Sound.optic.hip.toBase OpenSound\nSound.optic.hip.toAlt CloseSound\n"),"store both configured names");
 check(bind(),"bind both native attachment clips");
 check(!tick(10,true,true),"short press armed");
 check(tick(50,false),"short press retains side edge");
 check(!plays,"side edge stays silent");
 blocked=true;
 tick(60,true,true);tick(500,true);tick(510,false);
 blocked=false;
 check(!plays,"blocked hold stays silent");
 tick(520,true,true);tick(920,true);
 check(plays==1&&!std::strcmp(played,"CloseSound"),"close picks toAlt");
 AuthoredOpticFrame frame;
 check(AuthoredOpticGetFrame(local_actor(),weapon,context,frame)&&frame.animation==clips[1]&&frame.phase==0,"close motion still starts on its own clip");
 check(draw(920,2.0f),"omitted fades preserve the existing direct sample");
 tick(930,true);
 check(plays==1&&!stops,"held input does not repeat the cue");
 tick(1120,false);
 check(stops==1&&memory.variant==1,"retire close cue and commit ALT");
 tick(1130,true,true);tick(1530,true);
 check(plays==2&&!std::strcmp(played,"OpenSound"),"open picks toBase");
 now=1630;
 check(AuthoredOpticGetFrame(local_actor(),weapon,context,frame)&&frame.animation==clips[0]&&frame.phase==.5f,"open motion still samples its own clip");
 aimReady=false;
 check(!bind()&&stops==2&&!authored_optic.sound,"unbind stops the old owner's cue");
 aimReady=true;
 check(bind(),"rebind the live weapon");
 const auto revision=AmmoProfile::authoredOpticRevision;
 check(store("Sound.optic.hip.toBase Missing\nSound.optic.hip.toAlt off\n"),"replace only sound names");
 check(AmmoProfile::authoredOpticRevision!=revision&&bind(),"sound-only update invalidates cached binding");
 tick(1640,true,true);tick(2040,true);
 check(plays==3&&!std::strcmp(played,"Missing")&&!authored_optic.sound&&authored_optic.moving,"missing cue does not block optic motion");
 tick(2240,false);
 tick(2250,true,true);tick(2650,true);
 check(plays==3&&!authored_optic.sound&&authored_optic.moving,"off suppresses only the cue");
 tick(2850,false);
 check(store("Sound.optic.hip.toBase OpenSound\n"),"merge configured open with inherited close");
 check(bind(),"bind optional close sound");
 tick(2860,true,true);tick(3260,true);
 check(plays==4&&authored_optic.sound,"play explicit open cue after profile change");
 AuthoredOpticCancelGesture(true);
 check(stops==3&&!authored_optic.sound&&authored_optic.moving,"cancel gesture stops cue without rewriting optic pose");
 tick(3460,false);
 tick(3470,true,true);tick(3870,true);
 check(plays==4&&!authored_optic.sound&&authored_optic.moving,"blank close starts motion without cue");

 tick(4070,false);
 memory.variant=0;
 const auto beforeFades=AmmoProfile::authoredOpticRevision;
 check(storeIni("Action.optic.hip.toBase Open\n"
                "animationBundle.fadeInTime 0\nanimationBundle.fadeOutTime 0.35\n"
                "Sound.optic.hip.toBase OpenSound\n"
                "Action.optic.hip.toAlt Close\n"
                "animationBundle.fadeInTime 0.08\nanimationBundle.fadeOutTime 0.04\n"),"store direction-specific fades");
 check(AmmoProfile::authoredOpticRevision!=beforeFades&&bind(),"fade-only edit invalidates the binding");
 tick(4080,true,true);tick(4480,true);
 check(draw(4480,0.0f),"fade-in starts at the previous stable endpoint");
 check(draw(4520,2.2f),"fade-in mixes the previous endpoint with the moving pose");
 check(draw(4580,7.5f),"only the moving clip contributes away from its edges");
 check(draw(4660,11.55f),"fade-out settles toward the destination endpoint");
 tick(4680,false);
 check(memory.variant==1&&draw(4680,12.0f),"clip timing and final ALT pose are retained");
 tick(4690,true,true);tick(5090,true);
 check(draw(5090,10.0f),"explicit zero uses the authored start of the reverse action");
 check(draw(5190,2.5f)&&authored_optic.moving,"oversized fade settles within the existing clip duration");
 tick(5290,false);
 check(memory.variant==0&&draw(5290,0.0f),"opening blend retains the BASE endpoint and timing");
 check(storeIni("Action.optic.hip.toBase Open\nAction.optic.hip.toAlt Close\n"
                "animationBundle.fadeInTime 0.15\nanimationBundle.fadeOutTime 0.15\n")&&bind(),"bind overlapping fade spans");
 tick(5300,true,true);tick(5700,true);
 check(draw(5800,7.333333f),"overlapping spans blend from the old pose and toward the new endpoint");
 tick(5900,false);
 check(draw(5900,12.0f)&&memory.variant==1,"overlap still commits and settles at the original end time");

 const char* open="Action.optic.hip.toBase Open\n";
 const char* close="Action.optic.hip.toAlt Close\n";
 const char* openSound="Sound.optic.hip.toBase OpenSound\n";
 const char* closeSettings="animationBundle.fadeInTime 0.08\nSound.optic.hip.toAlt CloseSound\n";
 char ini[512];
 std::snprintf(ini,sizeof(ini),"%s%s%s%s",open,openSound,close,closeSettings);
 memory.variant=0;
 check(storeIni(ini)&&bind(),"restore the baseline before editing only duration");
 check(authored_optic.duration[0]==200&&authored_optic.duration[1]==200,
       "omitted lengths use the two source clip durations");
 const auto beforeLength=AmmoProfile::authoredOpticRevision;
 std::snprintf(ini,sizeof(ini),"%sanimationManager.length 0.12\n%s%sanimationManager.length 0.4\n%s",
               open,openSound,close,closeSettings);
 check(storeIni(ini)&&AmmoProfile::authoredOpticRevision!=beforeLength&&bind(),
       "length-only edit invalidates the old binding");
 check(authored_optic.duration[0]==120&&authored_optic.duration[1]==400,
       "opening and closing can use separate wall-clock durations");
 const unsigned beforePlays=plays,beforeStops=stops;
 tick(5910,true,true);tick(6310,true);
 check(plays==beforePlays+1&&!std::strcmp(played,"CloseSound"),"closing cue fires once at the new clip start");
 check(draw(6350,1.6f),"the 80 ms fade is halfway at 40 ms of the retimed clip");
 check(draw(6410,5.0f),"closing samples one quarter of the clip at 100 ms of 400 ms");
 tick(6709,true);
 check(authored_optic.moving&&memory.variant==0,"closing keeps its source state before the configured end");
 tick(6710,false);
 check(!authored_optic.moving&&memory.variant==1&&stops==beforeStops+1&&draw(6710,12.0f),
       "closing commits, retires sound and presents the endpoint on the configured end");
 tick(6720,true,true);tick(7120,true);
 check(plays==beforePlays+2&&!std::strcmp(played,"OpenSound"),"opening cue follows its own retimed clip");
 check(draw(7180,5.0f),"opening reaches half phase 60 ms into its shorter 120 ms duration");
 tick(7240,false);
 check(!authored_optic.moving&&memory.variant==0&&stops==beforeStops+2&&draw(7240,0.0f),
       "opening hands back to the stable BASE pose at its own endpoint");

 std::snprintf(ini,sizeof(ini),"%sanimationManager.length\n%s%sanimationManager.length 0.001\n%s",
               open,openSound,close,closeSettings);
 check(storeIni(ini)&&bind()&&authored_optic.duration[0]==200&&authored_optic.duration[1]==1,
       "a blank direction inherits while the other can be a one-millisecond clip");
 tick(7250,true,true);tick(7650,true);
 check(draw(7666,12.0f),"a render step crossing the whole clip samples the destination");
 tick(7666,false);
 check(!authored_optic.moving&&memory.variant==1&&plays==beforePlays+3&&stops==beforeStops+3,
       "a skipped interval still commits once and stops the same cue");

 FILE* report=std::fopen("authored-optic-sound-fixture.txt","w");
 if(report){std::fprintf(report,"%u\n%s\n",checks,failure);std::fclose(report);}
}
