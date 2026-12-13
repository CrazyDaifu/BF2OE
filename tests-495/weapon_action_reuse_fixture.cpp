#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include "../work/native/action_core/WeaponProfileParser.h"
#include "../work/native/action_core/WeaponProfilePolicy.h"
#include "../work/native/action_core/WeaponProfileReferences.h"
#include "../work/native/action_core/WeaponFirePoseView.h"
#include "../work/native/action_core/ReloadTimingPlan.h"

typedef unsigned int u32;
typedef unsigned char u8;
template<class T> static T& field(void* pointer,u32 offset){return *reinterpret_cast<T*>((u8*)pointer+offset);}
struct Record {WeaponProfile::Profile profile;u32 status;void* factory;};
static Record WeaponProfiles[WeaponProfileCount];
struct Debug {u32 index,generation,status,reason,reads,missing,accepted,rejected,resolved,off,lastSlot;};
static Debug WeaponProfileDebug={};
static int currentIndex=0;
static u32 contextState[64]={};
static void* context=contextState;
static int WeaponProfileContextIndex(void* c){return c==context?currentIndex:-1;}
static int WeaponProfileIndex(void*){return currentIndex;}
static int WeaponProfileBinding(void*,void* c){return WeaponProfileContextIndex(c);}
static void* local_actor(){return 0;}
static void* inspect_weapon(void*){return 0;}
static std::map<std::string,void*> resources;
static void* mcx_named(void* c,const char* name,bool=false){return c==context&&name&&resources.count(name)?resources[name]:0;}
static bool WeaponProfileNativeAimSource(int,u32){return false;}
static void* acceptedFirstInstance=0;
static bool EquipmentAcceptedFirstInstance(void* c,void* instance){return c==context&&instance==acceptedFirstInstance;}
static void* RootSingleAnimation(void* bundle){return bundle&&field<u32>(bundle,8)==1?bundle:0;}
static unsigned variantDraws=0;static int nextVariant=0;
static int __cdecl fixtureVariant(){++variantDraws;return nextVariant;}
static auto randomSelector=fixtureVariant;
template<class T> static T engine(u32 address){return address==0x87f5d8?reinterpret_cast<T>(&randomSelector):nullptr;}
#include "../work/native/action_core/WeaponProfileRuntime.h"
#include "../work/native/action_core/WeaponProfileMk47.h"

using namespace WeaponProfile;
static unsigned checks=0;
static void check(bool good){++checks;if(!good){std::fprintf(stderr,"FAIL check %u\n",checks);std::abort();}}
static Profile parse(const std::string& text){Parser parser;Profile p;bool good=parser.Read(text.data(),(Word)text.size(),p);
 if(!good)std::fprintf(stderr,"parse error %u %s %u:%u %s\n",parser.error,ErrorText(parser.error),parser.errorLine,parser.errorColumn,parser.command);
 check(good);return p;}
static void rejects(const std::string& text,Word why,const char* command){Parser parser;Profile p;check(!parser.Read(text.data(),(Word)text.size(),p));check(parser.error==why);check(Equal(parser.command,command));}
struct Bundle {
 u32 bytes[16];
 Bundle(){std::memset(bytes,0,sizeof(bytes));field<void*>(bytes,0)=(void*)0x1234;field<u32>(bytes,8)=1;field<float>(bytes,0x1c)=1;}
};
struct Lookup {std::string bad,badTrigger;bool operator()(bool trigger,const char* name){return name&&(trigger?badTrigger!=name:bad!=name);}};
int main(){
 check(sizeof(void*)==4); // Production mapping is x86; no pointer truncation mocks.
 // Side idle is the single authored idle slot; its optional two names are
 // BASE and ALT on MCX. Movement and the other idle slots remain native.
 Profile p=parse("Action.idle.sidezoom B A\n");
 Word slot=0,variant=0;
 check(Supported(WeaponProfileIdMcx,p,slot));
 check(!Supported(WeaponProfileIdMk47,p,slot)&&slot==IdleSide);
 check(Equal(Select(p,IdleSide,0),"B")&&Equal(Select(p,IdleSide,1),"A"));
 for(Word native:{Word(IdleHip),Word(IdleMain),Word(MoveHip),Word(MoveMain),Word(MoveSide)})check(p.actions[native].mode==Base);
 rejects("Action.move run\n",UnknownField,"Action.move");
 rejects("Action.idle still\n",UnknownField,"Action.idle");
 rejects("Action.idle.side still\n",UnknownField,"Action.idle.side");
 rejects("Action.reload.empty reload\n",UnknownField,"Action.reload.empty");
 rejects("Reload.fast.timeMs 800\n",UnknownField,"Reload.fast.timeMs");

 // A dedicated fast source or off remains independent of each nonempty candidate.
 const std::string ordinary="Candidate.reload.normal.1 N0 N1\n";
 Profile reload=parse(ordinary);
 check(Equal(Select(reload,ReloadNormal,0),"N0")&&Equal(Select(reload,ReloadNormal,1),"N1"));
 check(reload.actions[ReloadFast].mode==Base&&reload.actions[ReloadEmpty].mode==Base);
 for(Word order=0;order<2;order++){
  const std::string dedicated="Candidate.reload.fast.1 fast-body\n";
  Profile explicitFast=parse(order?dedicated+ordinary:ordinary+dedicated);
  check(Equal(Select(explicitFast,ReloadFast,0),"fast-body")&&Equal(Select(explicitFast,ReloadFast,1),"fast-body"));
  const std::string off="Candidate.reload.fast.1 off\n";
  Profile explicitOff=parse(order?off+ordinary:ordinary+off);
  check(explicitOff.actions[ReloadFast].mode==Off&&Select(explicitOff,ReloadFast,0)==0);
 }
 ReloadTiming::Plan fastPlan={0};
 check(ReloadTiming::Build(1.2f,true,1.5f,30,1.2f,12,fastPlan));
 check(fastPlan.seconds>.799f&&fastPlan.seconds<.801f&&fastPlan.ticks==20&&fastPlan.commit==8);
 check(ReloadTiming::Build(.9f,false,1.5f,105,3.5f,73,fastPlan));
 check(fastPlan.seconds==.9f&&fastPlan.rate==1&&fastPlan.ticks==27&&fastPlan.commit==19);
 Lookup sourceGraph;const std::string defaults="rem native defaults\n";
 sourceGraph.badTrigger="startup";check(References(parse(defaults),sourceGraph,slot,variant));
 sourceGraph.badTrigger="first-special";check(!References(parse("Action.deploy.first first-special\n"),sourceGraph,slot,variant)&&slot==FirstDeploy&&variant==0);
 Lookup lookup;lookup.bad="side-idle";check(!References(parse("Action.idle.sidezoom side-idle\n"),lookup,slot,variant)&&slot==IdleSide&&variant==0);
 // Actual production selection and MK47 Play routing; engine access is mocked.
 Bundle hip,main,side,b,a;resources["run"]=hip.bytes;resources["zoom_normal_run"]=main.bytes;resources["zoom_run"]=side.bytes;resources["B"]=b.bytes;resources["A"]=a.bytes;
 // Production typed first-deploy routing: startup stays the native Trigger.
 // The ordinary Deploy selection remains independent of FirstDeploy.
 Bundle nativeDeploy,deployBase,deployAlt;int startupTrigger=0,explicitTrigger=0;
 resources["startup"]=&startupTrigger;resources["first-special"]=&explicitTrigger;
 resources["deploy"]=nativeDeploy.bytes;resources["deploy-base"]=deployBase.bytes;resources["deploy-alt"]=deployAlt.bytes;
 currentIndex=WeaponProfileIdMcx;
 WeaponProfiles[currentIndex].profile=parse("Candidate.deploy.1 deploy-base deploy-alt\n");
 check(Equal(McxProfileTriggerName(context,FirstDeploy,"startup"),"startup"));
 check(WeaponProfileBundle(context,Deploy,0,"deploy")==deployBase.bytes);
 check(WeaponProfileBundle(context,Deploy,1,"deploy")==deployAlt.bytes);
 u8 firstInstance[16]={};field<void*>(firstInstance,0xc)=&startupTrigger;
 check(WeaponProfileLifecycleInstance(context,firstInstance));
 const std::string normal="Candidate.deploy.1 deploy-base\n";
 const std::string first="Action.deploy.first first-special\n";
 for(Word order=0;order<2;order++){
  WeaponProfiles[currentIndex].profile=parse(order?first+normal:normal+first);
  check(Equal(McxProfileTriggerName(context,FirstDeploy,"startup"),"first-special"));
  check(WeaponProfileBundle(context,Deploy,0,"deploy")==deployBase.bytes);
  field<void*>(firstInstance,0xc)=&explicitTrigger;
  check(WeaponProfileLifecycleInstance(context,firstInstance));
 }
 rejects("Candidate.deploy.first.2 first-special\n",UnknownField,"Candidate.deploy.first.2");
 WeaponProfiles[currentIndex].profile=parse("Candidate.deploy.1 off\n");
 check(Equal(McxProfileTriggerName(context,FirstDeploy,"startup"),"startup"));
 check(WeaponProfileBundle(context,Deploy,0,"deploy")==nullptr);
 currentIndex=WeaponProfileIdMk47;
 WeaponProfiles[currentIndex].profile=parse(normal);
 check(Equal(McxProfileTriggerName(context,FirstDeploy,"startup"),"startup"));
 check(WeaponProfileBundle(context,Deploy,0,"deploy")==deployBase.bytes);
 WeaponProfiles[currentIndex].profile=parse(normal+"Candidate.deploy.2 deploy-alt\n");
 u32 listHead[4]={},node[4]={},drawInstance[19]={};
 field<void*>(context,0x60)=listHead;field<void*>(listHead,0)=listHead;
 nextVariant=1;check(WeaponProfileMk47Map(context,nativeDeploy.bytes,1,&startupTrigger,19)==deployAlt.bytes&&variantDraws==1);
 field<void*>(listHead,0)=node;field<void*>(node,0)=listHead;field<void*>(node,8)=drawInstance;field<u32>(context,0x64)=1;
 field<void*>(drawInstance,8)=deployAlt.bytes;field<void*>(drawInstance,0xc)=&startupTrigger;field<u32>(drawInstance,0x3c)=19;
 nextVariant=0;check(WeaponProfileMk47Map(context,nativeDeploy.bytes,1,&startupTrigger,19)==deployAlt.bytes&&variantDraws==1);
 check(WeaponProfileMk47Map(context,nativeDeploy.bytes,1,&startupTrigger,10000)==deployBase.bytes&&variantDraws==2);
 field<float>(deployAlt.bytes,0x1c)=2;
 check(WeaponProfileMk47Map(context,nativeDeploy.bytes,1,&startupTrigger,19)==deployBase.bytes&&variantDraws==2);
 field<float>(deployAlt.bytes,0x1c)=1;
 WeaponProfiles[currentIndex].profile=parse("Candidate.deploy.2 deploy-alt\n");
 check(WeaponProfileMk47Map(context,nativeDeploy.bytes,1,&startupTrigger,19)==deployAlt.bytes&&variantDraws==2);
 WeaponProfiles[currentIndex].profile=parse("Candidate.deploy.1 off\nCandidate.deploy.2 deploy-alt\n");
 check(WeaponProfileMk47Map(context,nativeDeploy.bytes,1,&startupTrigger,19)==nativeDeploy.bytes&&variantDraws==2);

 u32 drawSound=3;
 WeaponProfiles[currentIndex].profile=parse("Sound.deploy.1 one\n");
 check(WeaponProfileMk47Map(context,nativeDeploy.bytes,1,&startupTrigger,19,&drawSound)==nativeDeploy.bytes&&drawSound==0);
 WeaponProfiles[currentIndex].profile=parse(normal+"Sound.deploy.1 one\n");
 check(WeaponProfileMk47Map(context,nativeDeploy.bytes,1,&startupTrigger,19,&drawSound)==deployBase.bytes&&drawSound==0);
 field<float>(deployBase.bytes,0x1c)=0;
 check(WeaponProfileMk47Map(context,nativeDeploy.bytes,1,&startupTrigger,19,&drawSound)==nativeDeploy.bytes&&drawSound==3);
 WeaponProfiles[currentIndex].profile=parse("Candidate.deploy.1 off\nSound.deploy.1 one\nCandidate.deploy.2 deploy-alt\n");
 check(WeaponProfileMk47Map(context,nativeDeploy.bytes,1,&startupTrigger,19,&drawSound)==nativeDeploy.bytes&&drawSound==3);
 WeaponProfiles[currentIndex].profile=parse(normal+"Sound.deploy.1 one\nCandidate.deploy.2 deploy-alt\nSound.deploy.2 two\n");
 check(WeaponProfileMk47Map(context,nativeDeploy.bytes,1,&startupTrigger,19,&drawSound)==deployAlt.bytes&&drawSound==1);
 field<float>(deployBase.bytes,0x1c)=1;

 Bundle idleHip,idleMain,idleSide;
 resources["still"]=idleHip.bytes;resources["zoom_normal_still"]=idleMain.bytes;resources["zoom_still"]=idleSide.bytes;
 WeaponProfiles[currentIndex].profile=parse(defaults);
 check(WeaponProfileMk47Map(context,side.bytes,1)==side.bytes);
 check(WeaponProfileMk47Map(context,main.bytes,1)==main.bytes);
 check(WeaponProfileMk47Map(context,idleMain.bytes,1)==idleMain.bytes);
 check(WeaponProfileMk47Map(context,idleSide.bytes,1)==idleSide.bytes);
 WeaponProfiles[currentIndex].profile=parse("Action.idle.sidezoom B\n");
 check(WeaponProfileMk47Map(context,idleHip.bytes,1)==idleHip.bytes);
 check(WeaponProfileMk47Map(context,idleMain.bytes,1)==idleMain.bytes);
 check(WeaponProfileMk47Map(context,idleSide.bytes,1)==b.bytes);
 // Retain the completed two-fire selector for every movement flag combination.
 for(u32 flags=0;flags<32;flags++)check(WeaponFirePose::Choose((flags&1)!=0,(flags&2)!=0,(flags&4)!=0,(flags&8)!=0,(flags&16)!=0)==(flags==1?1u:0u));
 std::printf("PASS %u checks: current authoring, strict slots, policy/references, production x86 draw/idle mapping, fire selector\n",checks);
 return 0;
}
