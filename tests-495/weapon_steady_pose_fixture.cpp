#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <map>
#include <string>
#include <vector>
#include "../work/native/action_core/WeaponProfileParser.h"
#include "../work/native/action_core/WeaponProfilePolicy.h"
typedef unsigned int u32;typedef unsigned char u8;
template<class T> static T& field(void* p,u32 offset){return *reinterpret_cast<T*>((u8*)p+offset);}
#include "../work/native/action_core/UniversalRigidPose.h"
#include "../work/native/action_core/WeaponFirePoseView.h"
struct Record {WeaponProfile::Profile profile;u32 status,generation;void* factory;};
static Record WeaponProfiles[WeaponProfileCount];
struct Debug {u32 index,generation,status,reason,reads,missing,accepted,rejected,resolved,off,lastSlot;};
static Debug WeaponProfileDebug={};
static u32 actorData[256],weaponData[128],acData[8],contextData[32],skeletonData[64],instanceData[32],queueData[7*8];
static void *testActor=actorData,*testWeapon=weaponData,*testContext=contextData,*testSkeleton=skeletonData,*testInstance=instanceData;
static int currentIndex=1;static u32 currentVariant=0;static bool changeOwner=false,sideOwns=false,changeVariantOnBone=false;
static void* local_actor(){return testActor;}static void* inspect_weapon(void*){return testWeapon;}
static int WeaponProfileContextIndex(void* c){return c==testContext?currentIndex:-1;}
static int WeaponProfileBinding(void*,void* c){return WeaponProfileContextIndex(c);}
static int WeaponProfileIndex(void*){return currentIndex;}
static bool WeaponProfileNativeAimSource(int,u32){return false;}
static bool EquipmentAcceptedFirstInstance(void*,void*){return false;}
static std::map<std::string,void*> names;
static void* mcx_named(void* c,const char* name,bool=false){return c==testContext&&name&&names.count(name)?names[name]:0;}
static bool mcx_live(void* c){return c==testContext;}static u32 mcx_variant(void*){return currentVariant;}
struct Display {bool locked;}display_scope={false};
static bool GestureOwnsPresentation(){return false;}static bool RootSkeletonProfile(void* s){return s==testSkeleton;}
static bool DefaultSidePoseActive(){return sideOwns;}
namespace LocalInfantryAccess {static bool aliveAndControlled(void* a){return a==testActor;}}
namespace SlideP1 {enum {Active=1};struct State {int mode;void* actor;void* weapon;}state={};}
static bool DefaultSideMember(void* c,void* i){return c==testContext&&i==testInstance;}
static void* EnginePointer(u32);
template<class T> static T engine(u32 address){return reinterpret_cast<T>(EnginePointer(address));}
static bool __fastcall NotSprinting(void*,void*){return false;}
template<class T> static T method(void*,u32){return reinterpret_cast<T>(&NotSprinting);}
struct Asset {
 u32 header[20];unsigned short ids[6],map[70],words[6][14]={};WeaponFirePose::Track tracks[6]={};PoseMatrix pose[6];float motion;
 u32 zeroSamples=0;
 Asset(float camera,float root,float gun,float speed=0):motion(speed){
  static u32 next=0;std::memset(header,0,sizeof(header));field<u8>(header,0)=1;field<int>(header,0x24)=-1;
  field<float>(header,8)=field<float>(header,12)=1;field<u32>(header,0x28)=4;
  ids[0]=0;ids[1]=1;ids[2]=54;ids[3]=57;
  for(u32 b=0;b<70;b++)map[b]=65535;map[0]=0;map[1]=1;map[54]=2;map[57]=3;
  field<void*>(header,0x2c)=ids;field<void*>(header,0x30)=map;field<u32>(header,0x34)=57;
  field<unsigned short>(header,0x3c)=2;field<u8>(header,0x3f)=14;field<void*>(header,0x40)=tracks;
  field<u32>(header,0x4c)=++next;registry()[next]=this;
  for(u32 n=0;n<6;n++)pose[n]=PoseIdentity();pose[0].a[12]=camera;pose[1].a[13]=root;pose[2].a[14]=gun;
 }
 void addAttachmentSlots(){
  field<u32>(header,0x28)=6;field<u32>(header,0x34)=60;
  ids[4]=59;ids[5]=60;map[59]=4;map[60]=5;
 }
 void emptyRotation(u32 bone){
  u32 index=map[bone];zeroSamples|=1u<<index;
  tracks[index].data=(const unsigned char*)words[index];
  for(u32 c=0;c<7;c++){
   words[index][c*2]=0x0282;words[index][c*2+1]=0;
   if(c<6)tracks[index].offset[c]=(unsigned short)((c+1)*2);
  }
 }
 static std::map<u32,Asset*>& registry(){static std::map<u32,Asset*> r;return r;}
};
struct Bundle {u32 data[20];Asset* asset;Bundle(Asset& a):asset(&a){std::memset(data,0,sizeof(data));field<void*>(data,0)=(void*)0x1234;field<u32>(data,8)=1;field<float>(data,0x1c)=1;field<u8>(data,0x2b)=1;field<void*>(data,4)=head;head[0]=(u32)record;head[1]=(u32)record;record[0]=(u32)head;record[3]=(u32)a.header;}
 u32 head[2]={},record[4]={};};
static std::map<void*,Asset*> assets;
static void add(const char* name,Bundle& b){names[name]=b.data;assets[b.data]=b.asset;}
static void* DefaultSideNativeAnimation(void* bundle){return bundle&&field<u32>(bundle,8)==1&&assets.count(bundle)?assets[bundle]->header:0;}
static void* DefaultSideAnimation(void* bundle){return DefaultSideNativeAnimation(bundle);}
static void* RootSingleAnimation(void* bundle){return DefaultSideNativeAnimation(bundle);}
static bool DefaultSideQueueCount(void* skeleton,u32& count){u8* b=field<u8*>(skeleton,0x3c);u8* e=field<u8*>(skeleton,0x40);if(!b||e<b||(e-b)%28)return false;count=(e-b)/28;return count<=8;}
static u32 calls=0;static bool replaceQueueTime=false;
static void __fastcall MockBone(void* header,void*,u32 bone,float time,void* q,void* position,float){
 Asset* a=Asset::registry()[field<u32>(header,0x4c)];u32 n=a->map[bone];
 PoseMatrix m=a->pose[n];m.a[12]+=a->motion*time;
 // Native track stores the conjugate of the skeleton rotation.
 PoseQuat unit=PoseFromMatrix(m);*(PoseQuat*)q={-unit.x,-unit.y,-unit.z,unit.w};
 if(a->zeroSamples&(1u<<n))*(PoseQuat*)q=PoseQuat{};
 for(u32 j=0;j<3;j++)((float*)position)[j]=m.a[12+j];
 if(replaceQueueTime){replaceQueueTime=false;field<float>(queueData,8)=.77f;}
 if(changeVariantOnBone){changeVariantOnBone=false;++currentVariant;}
}
static void __fastcall MockNative(void* instance,void*,void* skeleton){
 ++calls;void* bundle=field<void*>(instance,8);u8* q=field<u8*>(skeleton,0x40);std::memset(q,0,28);
 field<float>(q,0)=.625f;field<void*>(q,4)=DefaultSideAnimation(bundle);field<float>(q,8)=field<float>(instance,0x10);
 field<float>(q,0xc)=.75f;field<float>(q,0x10)=1;field<u8*>(skeleton,0x40)=q+28;
 if(changeOwner)++WeaponProfiles[currentIndex].generation;
}
static u32 weaponInterface[1],weaponInterfaceTable[0x164/4],rendererTable[0x60/4],renderer[0x288/4],mesh[0x124/4];
static bool haveWeaponInterface=false;
static void* activeGeometry=0;
static void* __fastcall MockWeaponInterface(void* weapon,void*){return haveWeaponInterface&&weapon==testWeapon?weaponInterface:0;}
static void* __fastcall MockWeaponGeometry(void*,void*){return activeGeometry;}
static void* EnginePointer(u32 address){
 if(address==0x7fcd10)return reinterpret_cast<void*>(&MockBone);
 if(address==0x7fe200)return reinterpret_cast<void*>(&MockNative);
 if(address==0x4db070)return reinterpret_cast<void*>(&MockWeaponInterface);
 return (void*)address;
}
#include "../work/native/action_core/WeaponProfileRuntime.h"
#include "../work/native/action_core/WeaponProfileMk47.h"
#include "../work/native/action_core/DefaultSideGraph.h"
static struct WeaponDedicatedFireRoutes {void *hip,*main,*side;} testFireRoutes;
static bool WeaponDedicatedFireMessages(void* context,WeaponDedicatedFireRoutes& routes){routes=testFireRoutes;return context==testContext&&routes.hip&&routes.main&&routes.side;}
static bool WeaponDedicatedFireSharesClip(const WeaponDedicatedFireRoutes& routes){
 void* hip=DefaultSideNativeAnimation(WeaponNativeSingleFireBundle(routes.hip));
 return hip&&hip==DefaultSideNativeAnimation(WeaponNativeSingleFireBundle(routes.side));
}
#include "../work/native/action_core/WeaponFirePresentation.h"
#include "../work/native/action_core/WeaponSteadyPresentation.h"
static unsigned checks=0;
static void check(bool okay){++checks;if(!okay){std::fprintf(stderr,"FAIL steady check %u reason=%u\n",checks,WeaponSteadyDebug.lastReason);std::abort();}}
static void close(float a,float b){check(std::fabs(a-b)<.0002f);}
static WeaponProfile::Profile parse(const char* text){std::string bytes=std::string("rem steady-pose fixture\n")+text;WeaponProfile::Profile p;WeaponProfile::Parser parser;check(parser.Read(bytes.data(),(u32)bytes.size(),p));return p;}
static void reset(Bundle& native){
 WeaponFirePose::Retire(testSkeleton);calls=0;changeOwner=false;sideOwns=false;changeVariantOnBone=false;display_scope.locked=false;
 std::memset(instanceData,0,sizeof(instanceData));field<void*>(testInstance,8)=native.data;field<float>(testInstance,0x10)=.25f;
 field<u8*>(testSkeleton,0x3c)=(u8*)queueData;field<u8*>(testSkeleton,0x40)=(u8*)queueData;field<u8*>(testSkeleton,0x44)=(u8*)(queueData+56);
}
static PoseMatrix decoded(u32 bone){
 void* viewAsset=field<void*>((u8*)queueData,4);check(viewAsset!=0);
 unsigned short* map=field<unsigned short*>(viewAsset,0x30);u32 track=map[bone];check(track<6);
 WeaponFirePose::View* view=0;for(u32 i=0;i<WeaponFirePose::Capacity;i++)if(WeaponFirePose::views[i].asset==viewAsset)view=&WeaponFirePose::views[i];check(view!=0);
 float values[7];for(u32 c=0;c<7;c++)values[c]=(short)view->samples[track][c*2+1]/(float)(c<4?32767u:((1u<<field<u8>(viewAsset,0x3f))-1u));
 PoseQuat q={-values[0],-values[1],-values[2],values[3]};PoseMatrix m=PoseFromQuat(PoseUnit(q));for(u32 j=0;j<3;j++)m.a[12+j]=values[j+4];return m;
}
int main(){
 check(sizeof(void*)==4);
 field<void*>(testActor,0x288)=testSkeleton;field<void*>(testWeapon,0x1a4)=acData;field<u8>(testWeapon,0x1cc)=1;
 field<void*>(acData,0)=engine<void*>(0x8f6ca0);field<void*>(acData,4)=testContext;
 Asset hip(.1f,.2f,.3f),main(.4f,.5f,.6f),side(-.2f,.3f,.7f),move(.1f,.2f,.3f,.08f),
  mainMove(.4f,.5f,.6f,.24f),altSide(.3f,.2f,.4f);
 Bundle bh(hip),bm(main),bs(side),br(move),bmr(mainMove),bsr(side),bas(altSide);
 add("still",bh);add("run",br);add("zoom_normal_still",bm);add("zoom_normal_run",bmr);add("zoom_still",bs);add("zoom_run",bsr);
 add("ac_MCXSE_zoom_stand_side_base",bs);add("ac_MCXSE_zoom_stand_side_alt",bas);
 // HIP and MAIN keep native movement. An outgoing MAIN item keeps its
 // original contribution even after the mode bit flips to SIDE.
 WeaponProfiles[1].profile=parse("");
 for(u32 state: {0u,16u}){
  field<u32>(testContext,8)=state;
  reset(br);check(!WeaponSteadyApplyOwned(testInstance,testSkeleton));check(calls==0);
  reset(bmr);check(!WeaponSteadyApplyOwned(testInstance,testSkeleton));check(calls==0);
 }
 // SIDE samples actual native MAIN movement on the SIDE pose basis.
 {
  reset(bsr);
  u32 before[32];std::memcpy(before,instanceData,sizeof(before));u32 flags=field<u32>(testContext,8);
  check(WeaponSteadyApplyOwned(testInstance,testSkeleton));check(calls==1);check(WeaponSteadyDebug.lastReason==0);
  check(std::memcmp(before,instanceData,sizeof(before))==0&&field<u32>(testContext,8)==flags);
  close(field<float>((u8*)queueData,0),.625f);close(field<float>((u8*)queueData,0xc),.75f);close(field<float>((u8*)queueData,0x10),1);
  PoseMatrix camera=decoded(0),root=decoded(1),gun=decoded(54);
  close(camera.a[12],side.pose[0].a[12]+.06f);close(root.a[13],side.pose[1].a[13]);close(gun.a[14],side.pose[2].a[14]);
  close(root.a[12],.06f);close(gun.a[12],.06f);
 }
 check(WeaponFireIdle(testContext,WeaponProfile::IdleSide,0,"zoom_still")==bs.data);
 check(WeaponFireIdle(testContext,WeaponProfile::IdleMain,0,"zoom_normal_still")==bm.data);

 // Mirror basis comes from native local matrices, while the sampled source
 // and the queued result cross the BAF boundary in opposite directions.
 {
  reset(bsr);
  auto* view=WeaponFirePose::Acquire(testSkeleton);check(view!=0);
  const PoseMatrix saved=move.pose[3];
  move.pose[3]=PoseFromQuat(PoseUnit({.7f,-.1f,.4f,.2f}));move.pose[3].a[13]=.25f;
  PoseMatrix basis=PoseFromQuat(PoseUnit({.1f,.3f,0,.9f}));basis.a[14]=-.125f;
  check(WeaponFireBuildView(*view,move.header,hip.header,side.header,0,true,&basis));
  field<void*>(queueData,4)=view->asset;
  const PoseMatrix expected=PoseMul(move.pose[3],basis),actual=decoded(57);
  for(u32 j=0;j<16;j++)close(actual.a[j],expected.a[j]);
  // Mirror slot is mandatory for flip, but not for an ordinary sparse fire.
  field<u32>(move.header,0x28)=3;move.map[57]=65535;
  check(!WeaponFireBuildView(*view,move.header,hip.header,side.header,0,true,&basis));
  check(WeaponFireBuildView(*view,move.header,hip.header,side.header,0));
  check(view->map[57]==65535&&view->asset[0x28/4]==3);
  field<u32>(move.header,0x28)=4;move.map[57]=3;
  move.pose[3]=saved;WeaponFirePose::Cancel(view);
 }
 // Preserve authored offsets relative to the parent rest frame.
 // Recover the same parent-axis swing even with noncommuting rest frames.
 {
  PoseMatrix rest=PoseFromQuat(PoseUnit({.2f,.6f,.1f,.7f}));
  PoseMatrix swing=PoseFromQuat(PoseUnit({.8f,.1f,.3f,-.2f}));
  PoseMatrix target=PoseFromQuat(PoseUnit({0,.3f,.4f,.6f}));
  PoseMatrix raw=PoseMul(rest,swing),expected=PoseMul(target,swing);
  rest.a[12]=.03f;target.a[12]=-.02f;raw.a[12]=.03f;expected.a[12]=-.02f;
  const PoseMatrix result=WeaponFireLocalDelta(raw,rest,target);
  for(u32 j=0;j<16;j++)close(result.a[j],expected.a[j]);
  rest=PoseIdentity();rest.a[12]=.1f;raw=rest;raw.a[12]+=.25f;
  target=PoseFromQuat(PoseUnit({0,0,1,1}));target.a[13]=-.5f;
  const PoseMatrix part=WeaponFireLocalDelta(raw,rest,target);
  close(part.a[12],0);close(part.a[13],-.75f);close(part.a[14],0);
 }
 // Sparse views may omit an arm, but never transport between distinct wrist scales.
 {
  Asset shot(0,0,0),from(0,0,0),to(0,0,0);
  for(auto* a:{&shot,&from,&to}){
   a->ids[3]=7;a->map[7]=3;a->map[57]=65535;a->pose[3].a[13]=.29f;
  }
  static WeaponFirePose::View checked;
  check(WeaponFireBuildView(checked,shot.header,from.header,to.header,0));
  to.pose[3].a[13]=.114f;
  check(!WeaponFireBuildView(checked,shot.header,from.header,to.header,0));
  shot.pose[3].a[13]=.114f;
  check(!WeaponFireBuildView(checked,shot.header,from.header,to.header,0));
 }
 // Noncommuting target rotations: a zero source delta must exactly recover
 // each independently authored target, including camera-relative root space.
 PoseMatrix saved[3];for(u32 n=0;n<3;n++)saved[n]=side.pose[n];
 const PoseQuat rotations[3]={{0,0,.70710678f,.70710678f},{0,.38268343f,0,.92387953f},{.5f,0,0,.86602540f}};
 for(u32 n=0;n<3;n++){side.pose[n]=PoseFromQuat(rotations[n]);for(u32 j=0;j<3;j++)side.pose[n].a[12+j]=saved[n].a[12+j];}
 reset(bsr);field<float>(testInstance,0x10)=0;
 check(WeaponSteadyApplyOwned(testInstance,testSkeleton));
 for(u32 n=0;n<3;n++){PoseMatrix actual=decoded(n==2?54:n);for(u32 j=0;j<16;j++)close(actual.a[j],side.pose[n].a[j]);side.pose[n]=saved[n];}
 // The existing fire path must also keep SIDE's native basis when common
 // idle sampling is enabled; it cannot borrow that shared source as target.
 Asset fireHip(.1f,.2f,.3f,.08f),fireMain(.4f,.5f,.6f,.08f),fireAlternate(.1f,.2f,.3f,.16f);
 Bundle bfh(fireHip),bfm(fireMain),bfs(fireHip),bfa(fireAlternate);
 field<u8>(bfh.data,0x2b)=field<u8>(bfm.data,0x2b)=field<u8>(bfs.data,0x2b)=field<u8>(bfa.data,0x2b)=0;
 add("fire",bfh);add("zoom_normal_fire",bfm);add("zoom_fire",bfs);
 add("nativeVariant",bfa);
 u32 hipTrigger[16]={},mainTrigger[16]={},sideTrigger[16]={},randomTrigger[16]={};
 void* hipFire[]={bfh.data},*mainFire[]={bfm.data},*sideFire[]={bfs.data};
 for(auto& trigger:{std::make_pair(hipTrigger,hipFire),std::make_pair(mainTrigger,mainFire),std::make_pair(sideTrigger,sideFire)}){
  field<void**>(trigger.first,8)=trigger.second;field<void**>(trigger.first,0xc)=trigger.second+1;
 }
 testFireRoutes={hipTrigger,mainTrigger,sideTrigger};
 reset(bfs);field<void*>(testInstance,0xc)=sideTrigger;
 u32 fireBefore[32];std::memcpy(fireBefore,instanceData,sizeof(fireBefore));
 check(WeaponFireApplyOwned(testInstance,testSkeleton));check(calls==1);
 close(decoded(0).a[12],side.pose[0].a[12]+.02f);close(decoded(1).a[13],side.pose[1].a[13]);
 check(std::memcmp(fireBefore,instanceData,sizeof(fireBefore))==0);
 // A sparse fire-only component may have no idle channel at all.
 // Preserve the native clip's position and clock. A declared but damaged
 // idle channel must not get this same missing-track exemption.
 {
  fireHip.addAttachmentSlots();
  fireHip.pose[4].a[12]=.23f;fireHip.pose[5].a[13]=-.13f;
  auto fireSide=[&](){
   reset(bfs);field<void*>(testInstance,0xc)=sideTrigger;
   check(WeaponFireApplyOwned(testInstance,testSkeleton));check(calls==1);
  };
  fireSide();close(decoded(59).a[12],.25f);close(decoded(60).a[13],-.13f);
  auto unchanged=[&](){
   fireSide();check(field<void*>(queueData,4)==fireHip.header);
   close(field<float>(queueData,8),.25f);close(field<float>(queueData,0),.625f);
  };
  hip.map[57]=65535;unchanged();hip.map[57]=3;
  hip.zeroSamples=8;unchanged();hip.zeroSamples=0;
  fireHip.map[57]=2;unchanged();fireHip.map[57]=3;
  fireHip.map[0]=2;unchanged();fireHip.map[0]=0;
  replaceQueueTime=true;fireSide();check(field<void*>(queueData,4)==fireHip.header);
  close(field<float>(queueData,8),.77f);
  field<u32>(fireHip.header,0x28)=4;field<u32>(fireHip.header,0x34)=57;
  fireHip.map[59]=fireHip.map[60]=65535;
 }
 // Native HIP RandomTrigger picked a different asset. Reuse its actual
 // instance and queue time, preserving the SIDE baseline and replay state.
 void* children[]={randomTrigger},*choices[]={bfh.data,bfa.data};
 field<void**>(hipTrigger,0x18)=children;field<void**>(hipTrigger,0x1c)=children+1;
 field<void**>(randomTrigger,8)=choices;field<void**>(randomTrigger,0xc)=choices+2;
 field<u32>(testContext,8)=20;reset(bfa);field<void*>(testInstance,0xc)=randomTrigger;
 std::memcpy(fireBefore,instanceData,sizeof(fireBefore));
 check(WeaponFireApplyOwned(testInstance,testSkeleton));check(calls==1);
 close(decoded(0).a[12],side.pose[0].a[12]+.04f);
 check(std::memcmp(fireBefore,instanceData,sizeof(fireBefore))==0);
 field<u32>(testContext,8)=0;reset(bfa);field<void*>(testInstance,0xc)=randomTrigger;
 check(!WeaponFireApplyOwned(testInstance,testSkeleton)&&calls==0);
 field<u32>(testContext,8)=4;reset(bfm);field<void*>(testInstance,0xc)=mainTrigger;
 check(!WeaponFireApplyOwned(testInstance,testSkeleton)&&calls==0);
 // Outside SIDE the caller retains the unmodified native contribution.
 field<u32>(testContext,8)=0;reset(bsr);
 check(!WeaponSteadyApplyOwned(testInstance,testSkeleton));check(calls==0);MockNative(testInstance,0,testSkeleton);check(calls==1);check(field<void*>((u8*)queueData,4)==side.header);
 // Sparse or ambiguous inputs fail closed, retaining the already native queue.
 field<u32>(testContext,8)=16;reset(bsr);field<u32>(bsr.data,8)=2;check(!WeaponSteadyApplyOwned(testInstance,testSkeleton));check(calls==0);field<u32>(bsr.data,8)=1;
 reset(bsr);side.map[54]=65535;check(WeaponSteadyApplyOwned(testInstance,testSkeleton));check(calls==1&&WeaponSteadyDebug.lastReason==6);check(field<void*>((u8*)queueData,4)==side.header);side.map[54]=2;
 reset(bsr);changeOwner=true;check(WeaponSteadyApplyOwned(testInstance,testSkeleton));check(calls==1&&WeaponSteadyDebug.lastReason==4);check(field<void*>((u8*)queueData,4)==side.header);
 reset(bsr);sideOwns=true;check(!WeaponSteadyApplyOwned(testInstance,testSkeleton));check(calls==0);
 // The current SIDE motion may contain a different component than MAIN,
 // even at equal counts. Use a separate native carrier to isolate coverage
 // from validation of the selected idle reference.
 {
  Asset carrier(.25f,.3f,.4f,.25f);
  assets[bsr.data]=&carrier;
  auto keepNative=[&](){
   reset(bsr);check(WeaponSteadyApplyOwned(testInstance,testSkeleton));
   check(calls==1&&field<void*>(queueData,4)==carrier.header);
   close(field<float>(queueData,8),.25f);close(field<float>(queueData,0),.625f);
  };
  carrier.ids[3]=56;carrier.map[56]=3;carrier.map[57]=65535;keepNative();
  carrier.ids[3]=57;carrier.map[56]=65535;carrier.map[57]=3;
  field<u32>(carrier.header,0x28)=3;carrier.map[57]=65535;keepNative();
  field<u32>(carrier.header,0x28)=4;carrier.map[57]=3;
  carrier.map[0]=65535;keepNative();carrier.map[0]=0;
  std::swap(carrier.ids[2],carrier.ids[3]);std::swap(carrier.map[54],carrier.map[57]);
  reset(bsr);check(WeaponSteadyApplyOwned(testInstance,testSkeleton)&&calls==1);
  check(WeaponSteadyDebug.lastReason==0);close(decoded(54).a[14],side.pose[2].a[14]);
  mainMove.map[0]=65535;keepNative();mainMove.map[0]=0;
  replaceQueueTime=true;reset(bsr);check(WeaponSteadyApplyOwned(testInstance,testSkeleton));
  check(calls==1&&field<void*>(queueData,4)==carrier.header);close(field<float>(queueData,8),.77f);
  assets[bsr.data]=&side;
 }
 // Default idle reuses the native MAIN movement only, with SIDE's pose.
 main.motion=.12f;side.motion=.44f;
 WeaponProfiles[1].profile=parse("Action.idle.sidezoom\n");field<u32>(testContext,8)=0;
 reset(bh);check(!WeaponSteadyApplyOwned(testInstance,testSkeleton));check(calls==0);
 reset(bm);check(!WeaponSteadyApplyOwned(testInstance,testSkeleton));check(calls==0);
 reset(bs);check(!WeaponSteadyApplyOwned(testInstance,testSkeleton));check(calls==0);
 field<u32>(testContext,8)=16;
 reset(bs);check(WeaponSteadyApplyOwned(testInstance,testSkeleton));check(calls==1);
 close(decoded(0).a[12],side.pose[0].a[12]+.03f);
 close(decoded(1).a[13],side.pose[1].a[13]);close(decoded(54).a[14],side.pose[2].a[14]);
 check(WeaponProfileMk47Map(testContext,bs.data,1.0f)==bs.data);
 Asset named(.71f,.83f,.23f,.24f);Bundle custom(named);add("CustomIdle",custom);
 WeaponProfiles[1].profile=parse("Action.idle.sidezoom CustomIdle\n");
 check(WeaponProfileMk47Map(testContext,bs.data,1.0f)==custom.data);
 reset(custom);check(!WeaponSteadyApplyOwned(testInstance,testSkeleton));check(calls==0);
 reset(bsr);check(WeaponSteadyApplyOwned(testInstance,testSkeleton));check(calls==1);
 close(decoded(0).a[12],named.pose[0].a[12]+.06f); // Movement keeps the selected SIDE idle basis.

 // Each MCX optic takes its native MAIN source and preserves the correct SIDE
 // reference for camera, root and optics. Outgoing MAIN contributions stay MAIN.
 currentIndex=0;names["zoom_still"]=bm.data;names["zoom_run"]=bmr.data;
 add("ac_MCXSE_zoom_stand_side",bs);add("ac_MCXSE_zoom_run_side",bsr);
 Asset altMain(.15f,.65f,.74f,.28f),altMainMove(.15f,.65f,.74f,.36f);
 Bundle bam(altMain),bamr(altMainMove);add("ac_MCXSE_zoom_stand_alt",bam);add("ac_MCXSE_zoom_run_alt",bamr);
 side.pose[3].a[14]=.05f;altSide.pose[3].a[14]=-.1f;
 WeaponProfiles[0].profile=parse("Action.idle.sidezoom\n");
 for(currentVariant=0;currentVariant<2;currentVariant++){
  reset(currentVariant?bam:bm);check(!WeaponSteadyApplyOwned(testInstance,testSkeleton));check(calls==0);
  reset(bs);check(WeaponSteadyApplyOwned(testInstance,testSkeleton));check(calls==1);
  const Asset& target=currentVariant?altSide:side;
  close(decoded(0).a[12],target.pose[0].a[12]+(currentVariant?.07f:.03f));
  close(decoded(1).a[13],target.pose[1].a[13]);
  close(decoded(54).a[14],target.pose[2].a[14]);
  close(decoded(57).a[14],target.pose[3].a[14]);
  reset(bsr);check(WeaponSteadyApplyOwned(testInstance,testSkeleton));check(calls==1);
  close(decoded(0).a[12],target.pose[0].a[12]+(currentVariant?.09f:.06f));
  close(decoded(1).a[13],target.pose[1].a[13]);
 }
 currentVariant=0;reset(bs);changeVariantOnBone=true;
 check(WeaponSteadyApplyOwned(testInstance,testSkeleton));check(calls==1&&WeaponSteadyDebug.lastReason==7);
 check(field<void*>((u8*)queueData,4)==side.header);
 currentVariant=0;reset(bs);names.erase("zoom_still");
 check(!WeaponSteadyApplyOwned(testInstance,testSkeleton));check(calls==0);
 names["zoom_still"]=bm.data;
 reset(bs);field<u32>(main.header,0x28)=3;
 check(!WeaponSteadyApplyOwned(testInstance,testSkeleton));check(calls==0);field<u32>(main.header,0x28)=4;
 reset(bs);field<u8>(bm.data,0x2b)=0;
 check(!WeaponSteadyApplyOwned(testInstance,testSkeleton));check(calls==0);field<u8>(bm.data,0x2b)=1;
 reset(bs);field<u32>(bm.data,8)=2;
 check(!WeaponSteadyApplyOwned(testInstance,testSkeleton));check(calls==0);field<u32>(bm.data,8)=1;
 reset(bs);field<float>(bm.record,8)=.1f;
 check(!WeaponSteadyApplyOwned(testInstance,testSkeleton));check(calls==0);field<float>(bm.record,8)=0;
 reset(bs);field<float>(bm.data,0x1c)=0;
 check(WeaponSteadyApplyOwned(testInstance,testSkeleton));check(calls==1&&WeaponSteadyDebug.lastReason==4);
 check(field<void*>((u8*)queueData,4)==side.header);field<float>(bm.data,0x1c)=1;
 reset(bs);side.map[57]=65535;
 check(WeaponSteadyApplyOwned(testInstance,testSkeleton));check(calls==1&&WeaponSteadyDebug.lastReason==6);
 check(field<void*>((u8*)queueData,4)==side.header);side.map[57]=3;
 // Mesh6/7 may be empty placeholders. Only the selected display object's
 // loaded template proves whether those leaf slots are unused at every LOD.
 static const u8 setPart[]={0x55,0x8b,0xec,0x56,0x8b,0xf1,0x8b,0x86,0x58,0x02,0,0,
  0x80,0x78,0x4c,0,0x74,0x1e,0x57,0x8b,0x7d,0x0c,0x3b,0xb8,0x20,0x01,0,0,0x7d,0x11,0xe8};
 static const u8 getParts[]={0x8b,0x81,0x84,0x02,0,0,0x85,0xc0,0x75,0x01,0xc3,0x8b,0,0xc3};
 haveWeaponInterface=true;field<void*>(weaponInterface,0)=weaponInterfaceTable;
 field<void*>(weaponInterfaceTable,0x160)=(void*)&MockWeaponGeometry;
 field<void*>(renderer,0)=rendererTable;field<void*>(renderer,0x258)=mesh;
 field<const u8*>(rendererTable,0x4c)=setPart;field<const u8*>(rendererTable,0x5c)=getParts;
 field<u8>(mesh,0x4c)=1;field<u32>(mesh,0x120)=5;
 u32 currentLodParts=5;field<void*>(renderer,0x284)=&currentLodParts;
 main.addAttachmentSlots();side.addAttachmentSlots();mainMove.addAttachmentSlots();
 mainMove.emptyRotation(59);mainMove.emptyRotation(60);
 side.pose[4].a[13]=-1.35f;side.pose[5].a[13]=-1.34f;
 activeGeometry=renderer;
 reset(bsr);check(WeaponSteadyApplyOwned(testInstance,testSkeleton));check(calls==1&&WeaponSteadyDebug.lastReason==0);
 close(decoded(54).a[12],side.pose[2].a[12]+.06f);
 close(decoded(59).a[13],-1.35f);close(decoded(60).a[13],-1.34f);
 auto retainsNativeMove=[&](){
  reset(bsr);check(WeaponSteadyApplyOwned(testInstance,testSkeleton));
  check(calls==1&&WeaponSteadyDebug.lastReason==6&&field<void*>((u8*)queueData,4)==side.header);
 };
 field<u32>(mesh,0x120)=6;retainsNativeMove(); // part 5 is used even if the current LOD only draws five parts
 mainMove.zeroSamples=1u<<5;
 reset(bsr);check(WeaponSteadyApplyOwned(testInstance,testSkeleton));check(calls==1&&WeaponSteadyDebug.lastReason==0);
 close(decoded(60).a[13],-1.34f);
 field<u32>(mesh,0x120)=7;retainsNativeMove();
 field<u32>(mesh,0x120)=5;mainMove.zeroSamples=(1u<<4)|(1u<<5);
 haveWeaponInterface=false;retainsNativeMove();haveWeaponInterface=true;
 field<void*>(testWeapon,0x38)=renderer;activeGeometry=0;retainsNativeMove();activeGeometry=renderer;
 field<u8>(mesh,0x4c)=0;retainsNativeMove();field<u8>(mesh,0x4c)=1;
 field<const u8*>(rendererTable,0x4c)=getParts;retainsNativeMove();field<const u8*>(rendererTable,0x4c)=setPart;
 unsigned short mixed[]={0x0302,0,3,0x0282,0,0x0282,0,0x0282,0};
 mainMove.tracks[4].data=(const unsigned char*)mixed;
 for(u32 c=0;c<4;c++)mainMove.tracks[4].offset[c]=(unsigned short)(3+c*2);
 retainsNativeMove(); // a sampled zero cannot stand for the whole source track
 mainMove.emptyRotation(59);mainMove.words[4][0]=0x0281;retainsNativeMove(); // truncated frame coverage
 mainMove.emptyRotation(59);side.zeroSamples=1u<<4;retainsNativeMove();side.zeroSamples=0;
 mainMove.emptyRotation(54);retainsNativeMove(); // the primary weapon bone is always required
 mainMove.zeroSamples=(1u<<4)|(1u<<5);
 currentIndex=-1;reset(bs);check(!WeaponSteadyApplyOwned(testInstance,testSkeleton));check(calls==0);
 // Loop phase derives only from native sample time, never another clock.
 float t=0;check(WeaponSteadyTime(2.25f,1,2,t));close(t,.5f);check(!WeaponSteadyTime(-1,1,1,t));check(!WeaponSteadyTime(0,0,1,t));
 WeaponFirePose::Retire(testSkeleton);for(u32 i=0;i<WeaponFirePose::Capacity;i++)check(!WeaponFirePose::views[i].used);
 std::printf("PASS %u checks: production steady pose sampling, independent camera/root/gun baselines, variants/off, native clocks/queue/instances, failure fallback and view retirement\n",checks);
 return 0;
}
