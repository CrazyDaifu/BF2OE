#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <intrin.h>
#include <cmath>
#include <cstdio>
#include <cstring>
using u32=unsigned;
using u8=unsigned char;
#include "UniversalRigidPose.h"
template<class T>static T& field(void* p,u32 off){return *(T*)((u8*)p+off);}
template<class T>static T engine(u32){static auto f=&GetCurrentThreadId;return (T)&f;}
static u32 RootBytesHash(const u8*,u32){return 1;}
static void SideZoomLodPresent(void*,float,bool){}
static void GestureRestore(void*){}
static void RootLocalRestoreOwned(void*){}
#include "UnifiedDisplayScope.h"
#include "GripSpace.h"
static u8 sk[64],defs[70*36],pose[70*72],clip[96]={1},weapon[512],zoom[64],bundle[64],instance[80];
static PoseMatrix idle[59],recorded[3][59];
static bool realIdle;
static u8 hipClip[96],aimClip[96];
static PoseMatrix entry[3],hipSample[3],mid[2][3];
static PoseMatrix arm[6],endpoint[3];
static bool replay;
static u32 reads,endpointReads;
static PoseMatrix later[2][4];
static int missing=-1;
static PoseMatrix* idleEnd;
static bool RootReadAssetFrame(void* asset,u32 i,u32 frame,PoseMatrix* out){
 ++reads;
 if(realIdle&&asset==clip&&i<59&&frame<3){*out=recorded[frame][i];return PoseRigid(*out);}
 if(asset==hipClip||asset==aimClip){
  if(replay&&asset==hipClip&&i>=28&&i<=33){*out=arm[i-28];return PoseRigid(*out);}
  if(i>1&&i!=54)return false;
  if(asset==aimClip&&frame==3)++endpointReads;
  const u32 k=i==54?2:i;
  *out=asset==hipClip?hipSample[k]:replay&&frame==3?endpoint[k]:frame==0?entry[k]:mid[frame==1?0:1][k];
  return PoseRigid(*out);
 }
 if(asset!=clip||i>=59||i==(u32)missing)return false;
 if(frame){
  if(idleEnd&&frame==1){*out=idleEnd[i];return PoseRigid(*out);}
  if(i<55||frame>=field<unsigned short>(clip,0x3c))return false;
  *out=later[frame+1==field<unsigned short>(clip,0x3c)][i-55];return PoseRigid(*out);
 }
 *out=idle[i];return PoseRigid(*out);
}
static bool RootReadAssetPose(void* a,u32 i,PoseMatrix* out){return RootReadAssetFrame(a,i,0,out);}
#include "ParkedAds.h"
static float RootSmooth(float x){return x<0?0:x>1?1:x*x*(3-2*x);}
#include "PresentationClock.h"
namespace OriginFixture {
static float phase;
static struct {
 struct {void *context,*idle,*hipAnimation,*animation;u32 endpointReference;}contract;
 u32 generation;void* actor;
}default_side={{defs,clip,hipClip,aimClip,0},1};
static bool DefaultSideGraphCurrent(){return true;}
static bool DefaultSideVisualZoomReady(){return true;}
static bool DefaultSidePresentationAdvance(){return true;}
static bool DefaultSidePresentationOwns(){return true;}
static bool DefaultSidePresentationKeepsScope(){return false;}
static float DefaultSidePresentationPhase(){return phase;}
static float DefaultSideDuration(){return .2f;}
static u32 clock_ms(){return 0;}
static void* DefaultSideNativeAnimation(void* b){return b;}
static PoseMatrix RootArmInterpolate(const PoseMatrix& a,const PoseMatrix& b,float t){
 PoseMatrix m=PoseFromQuat(PoseSlerp(PoseFromMatrix(a),PoseFromMatrix(b),t));
 for(int i=12;i<15;i++)m.a[i]=a.a[i]+t*(b.a[i]-a.a[i]);
 return m;
}
#include "origin.inc"
}
using OriginFixture::SideOrigin;

namespace MovementMath {static float clamp01(float x){return x<0?0:x>1?1:x;}}
namespace bf2oe_ads_sight {enum {MissingIdle,InvalidPose,Published,PublishFailed,Ordinary};}
struct Action {void *weapon,*context,*instance,*bundle;u32 start,sightProof,sightStatus,segmented;struct{float begin,end;}cycle;};
static Action root_reload={weapon,defs,instance,bundle};
static struct {void *weapon,*actor,*context,*skeleton,*pose,*definition,*sightIdle,*parkedIdle;bool valid;u32 parkedLast,parkedMask;GripSpace::Layout parkedStorage;bool parkedHands;PoseMatrix relative;}
 root_cache={weapon,sk,defs,sk,pose,defs,clip,clip,true,58,15};
static int root_cache_owner;
static bool RootMechanicalOwnerReady(void*,void*,void*){return true;}
static bool RootMechanicalContributes(void*){return true;}
static bool ActionOwnerLive(int,void*,void*){return true;}
static bool RootSkeletonProfile(void*){return true;}
static bool BoltAimNeedsNativeGrip(void*){return true;}
static void* mainIdle(void*){return clip;}
static void* DefaultSideZoomComponent(void*){return zoom;}
static bool modelReady=true;
static bool SideZoomLodNativeMainPoseCompatible(void*){return modelReady;}
struct BoltTest {
 void *actor,*weapon,*skeleton,*pose,*context,*instance;
 bool armsChecked,hiddenHands;u32 armsStance;int owner,sightStatus;
};
static bool verify(Action&,u32&){return false;}
namespace Scope {
#include "scope.inc"
}
static bool detect(){
 auto base=PoseMul(idle[1],PoseInv(idle[0]));
 return ParkedAds::assess(clip,PoseMul(idle[54],base),base,nullptr,true,54).last==58;
}
static int test(unsigned& checks){
#define CHECK(x) do{++checks;if(!(x))return __LINE__;}while(0)
 for(auto& m:idle)m=PoseIdentity();
 CHECK(!detect());idle[54].a[13]=1;CHECK(detect());
 idle[58].a[12]=.2f;CHECK(!detect());idle[58].a[12]=0;
 missing=55;CHECK(!detect());missing=-1;
 idle[54].a[13]=.55f;CHECK(!detect());idle[54].a[13]=1;
 field<unsigned short>(aimClip,0x3c)=4;
 for(auto& m:entry)m=PoseIdentity();
 for(auto& pair:mid)for(auto& m:pair)m=PoseIdentity();
 entry[2].a[14]=.21f;
 auto hip=PoseIdentity();hip.a[14]=.38f;
 SideOrigin origin={};
 origin.measure(clip,hip);CHECK(std::fabs(origin.delta[2]-.17f)<.00001f);
 const auto cam=PoseFromQuat(PoseUnit({.2f,.3f,.1f,.8f}));
 for(int j=0;j<=40;j++){
  auto root=cam;origin.apply(root,cam,j/40.f);
  const auto shown=PoseMul(root,PoseInv(cam));
  CHECK(std::fabs(shown.a[14]-.17f*RootSmooth(2-j/20.f))<.00001f);
  CHECK(std::fabs(shown.a[12])+std::fabs(shown.a[13])<.00001f);
 }
 missing=55;origin.measure(clip,hip);CHECK(!origin.delta[2]);missing=-1;
 origin.measure(clip,entry[2]);CHECK(!origin.delta[2]);
 {
  namespace o=OriginFixture;
  hipSample[0]=hipSample[1]=PoseIdentity();hipSample[2]=hip;
  mid[0][2].a[14]=mid[1][2].a[14]=.123f;
  o::phase=.5f;PoseMatrix side;
  CHECK(o::DefaultSideReference(defs,&side)&&std::fabs(side.a[14]-.293f)<.0001f);
  o::default_side.contract.idle=nullptr;
  CHECK(o::DefaultSideReference(defs,&side)&&std::fabs(side.a[14]-.123f)<.0001f);
  o::default_side.contract.idle=clip;
  CHECK(o::DefaultSideReference(defs,&side)&&std::fabs(side.a[14]-.293f)<.0001f);
  o::phase=1;
  CHECK(o::DefaultSideReference(defs,&side)&&std::fabs(side.a[14]-.123f)<.0001f);
 }
 idle[54].a[13]=0;origin.measure(clip,hip);CHECK(!origin.delta[2]);idle[54].a[13]=1;
 field<void*>(sk,4)=pose;field<void*>(sk,8)=defs;field<u32>(sk,0x14)=70;
 field<void*>(weapon,0x18c)=zoom;field<u32>(zoom,12)=1;
 field<float>(bundle,0x1c)=1;field<float>(instance,0x28)=1;
 for(u32 j=0;j<70;j++)field<PoseMatrix>(pose,j*72)=PoseIdentity();
 {
  PoseMatrix saved[59];memcpy(saved,idle,sizeof(idle));
  for(auto& m:idle)m=PoseIdentity();
  idle[54].a[14]=.736f;idle[33].a[14]=-.285f;idle[7].a[14]=-.058f;
  idle[57].a[13]=-2.8f;
  field<unsigned short>(clip,0x3c)=2;
  PoseMatrix end[59];memcpy(end,idle,sizeof(end));idleEnd=end;
  missing=56;
  for(u32 k=0;k<70;k++)field<unsigned short>(defs,k*36+6)=(unsigned short)ArmChainPolicy::Parents[k];
  auto hidden=[](){return AdsArmVisibility::hidden(clip,AdsArmVisibility::fixed(defs));};
  CHECK(hidden());end[33].a[14]=.1f;CHECK(!hidden());end[33]=idle[33];
  end[54].a[14]=.1f;CHECK(!hidden());end[54]=idle[54];
  CHECK(hidden());idle[7].a[14]=.05f;CHECK(!hidden());idle[7].a[14]=-.058f;
  idle[33].a[14]=.15f;CHECK(!hidden());idle[33].a[14]=-.285f;
  missing=31;CHECK(!hidden());missing=56;
  root_cache.parkedStorage=GripSpace::layout(clip);root_cache.parkedHands=true;
  field<PoseMatrix>(pose,56*72).a[12]=.123f;
  u8 raw[sizeof(pose)];memcpy(raw,pose,sizeof(pose));
  DisplayPoseBegin(sk);root_reload.start++;CHECK(Scope::publish(sk,sk,true));
  CHECK(!memcmp(pose+56*72,raw+56*72,72));
  const u32 held[]={7,33,54,57};for(u32 k:held)CHECK(!memcmp(&idle[k],pose+k*72,64));
  DisplayPoseEnd(sk);CHECK(!memcmp(raw,pose,sizeof(pose)));
  // Both a short forearm and a mapped chain can prove the same view.
  field<unsigned short>(defs,33*36+6)=30;missing=31;CHECK(hidden());
  field<unsigned short>(defs,33*36+6)=32;missing=56;
  struct Layout {u32 count;AdsArmVisibility::Path arms[2];} rig={70};
  rig.arms[0]=AdsArmVisibility::fixed(defs).arm[0];rig.arms[1]=AdsArmVisibility::fixed(defs).arm[1];
  unsigned short ids[59],map[59];for(u32 j=0;j<59;j++)ids[j]=map[j]=(unsigned short)j;
  field<unsigned short*>(clip,0x2c)=ids;field<unsigned short*>(clip,0x30)=map;
  field<u32>(clip,0x28)=59;field<u32>(clip,0x34)=58;
  CHECK(AdsArmVisibility::hidden(clip,AdsArmVisibility::mapped(clip,rig)));
  ids[33]=7;CHECK(!AdsArmVisibility::hidden(clip,AdsArmVisibility::mapped(clip,rig)));
  field<unsigned short*>(clip,0x2c)=field<unsigned short*>(clip,0x30)=nullptr;
  field<u32>(clip,0x28)=field<u32>(clip,0x34)=0;
  // A closer weapon origin no longer vetoes a hidden view.
  idle[54].a[14]=end[54].a[14]=.197f;CHECK(hidden());
  root_cache.relative=idle[54];root_reload.start++;
  u8 context[16]={};field<u32>(context,8)=4;
  BoltTest bolt={sk,weapon,sk,pose,context,instance};
  for(u32 j=0;j<5;j++){
   field<u32>(zoom,12)=j==1?0:1;modelReady=j!=2;
   field<u32>(context,8)=j==3?20:4;
   DisplayPoseBegin(sk);
   CHECK(Scope::hiddenBolt(bolt,defs,instance,77,.5f,1.f)==(j==0||j==4));
   if(j==0||j==4)CHECK(field<PoseMatrix>(pose,33*72).a[14]<-.28f);
   DisplayPoseEnd(sk);CHECK(!memcmp(raw,pose,sizeof(pose)));
  }
  for(u32 k=1;k<=54;k++)field<PoseMatrix>(pose,k*72)=idle[k];
  DisplayPoseBegin(sk);
  CHECK(Scope::hiddenBolt(bolt,defs,instance,77,.5f,1.f)&&!side_temporary.active);
  CHECK(!Scope::publish(sk,sk,true)&&!side_temporary.active);
  DisplayPoseEnd(sk);
  bolt.instance=nullptr;DisplayPoseBegin(sk);
  CHECK(Scope::hiddenBolt(bolt,defs,instance,77,.5f,1.f)&&side_temporary.active);
  DisplayPoseEnd(sk);memcpy(pose,raw,sizeof(pose));
  Scope::output[0].a[14]=.40f;CHECK(!AdsArmVisibility::safe(Scope::reference.paths,Scope::output,PoseIdentity()));
  CHECK(Scope::protectedOutput(PoseIdentity()));
  field<unsigned short>(defs,33*36+6)=30;missing=31;root_reload.start++;
  DisplayPoseBegin(sk);CHECK(Scope::publish(sk,sk,true));DisplayPoseEnd(sk);
  field<unsigned short>(defs,33*36+6)=32;
  missing=7;root_reload.start++;DisplayPoseBegin(sk);CHECK(!Scope::publish(sk,sk,true));DisplayPoseEnd(sk);
  idleEnd=nullptr;missing=-1;root_cache.parkedHands=false;field<unsigned short>(clip,0x3c)=0;
  root_cache.parkedStorage=GripSpace::layout(clip);memcpy(idle,saved,sizeof(idle));
 }
 FILE* corpus=nullptr;fopen_s(&corpus,"arms.dat","rb");
 if(corpus){
  FILE* hits=nullptr;fopen_s(&hits,"arms.txt","w");CHECK(hits);
  realIdle=true;field<unsigned short>(clip,0x3c)=3;
  unsigned row=0;
  while(fread(recorded,sizeof(recorded),1,corpus)==1){
   ++row;const u32 first=reads;
   const bool match=AdsArmVisibility::hidden(clip,AdsArmVisibility::fixed(defs));
   fprintf(hits,"%u %u %u\n",row,match?1:0,reads-first);
   if(!match)continue;
   root_cache.relative=PoseMul(PoseMul(recorded[0][54],recorded[0][1]),PoseInv(recorded[0][0]));
   root_cache.parkedStorage=GripSpace::layout(clip);root_cache.parkedHands=true;root_reload.start++;
   u8 raw[sizeof(pose)];memcpy(raw,pose,sizeof(pose));
   for(u32 j=0;j<=40;j++){
    field<float>(instance,0x10)=j/40.f;
    DisplayPoseBegin(sk);CHECK(Scope::publish(sk,sk,true));
    CHECK(AdsArmVisibility::safe(Scope::reference.paths,Scope::output,PoseIdentity()));
    for(u32 k=55;k<=58;k++)if(!PoseRigid(recorded[0][k]))CHECK(!memcmp(raw+k*72,pose+k*72,72));
    DisplayPoseEnd(sk);CHECK(!memcmp(raw,pose,sizeof(pose)));
   }
  }
  fclose(hits);fclose(corpus);realIdle=false;
  root_cache.parkedHands=false;field<unsigned short>(clip,0x3c)=0;
  root_cache.parkedStorage=GripSpace::layout(clip);
 }
 FILE* f=nullptr;fopen_s(&f,"samples.dat","rb");
 int passes=0;
 do{
  if(f&&fread(idle,sizeof(idle),1,f)!=1)break;
  ++passes;root_reload.start++;CHECK(detect());
  CHECK(!RootReadAssetPose(clip,59,&idle[0]));
  for(unsigned j=0;j<=40;j++){
   field<float>(instance,0x10)=j/40.f;
   field<PoseMatrix>(pose,54*72).a[14]=.4f;
   u8 raw[sizeof(pose)];memcpy(raw,pose,sizeof(pose));
   DisplayPoseBegin(sk);CHECK(Scope::publish(sk,sk,true));
   CHECK(side_temporary.boneCount==58);
   CHECK(!memcmp(raw,pose,72)&&!memcmp(raw+59*72,pose+59*72,11*72));
   for(unsigned k=2;k<=58;k++)CHECK(!memcmp(&idle[k],pose+k*72,64));
   auto root=field<PoseMatrix>(pose,72),base=PoseMul(idle[1],PoseInv(idle[0]));
   for(int k=0;k<16;k++)CHECK(std::fabs(root.a[k]-base.a[k])<.003f);
   DisplayPoseEnd(sk);CHECK(!memcmp(raw,pose,sizeof(pose)));
  }
 }while(f);
 if(f){fclose(f);CHECK(passes>=3);}
 DisplayPoseBegin(sk);
 field<u32>(zoom,12)=0;CHECK(!Scope::publish(sk,sk,true));
 field<u32>(zoom,12)=1;missing=7;root_reload.start++;CHECK(!Scope::publish(sk,sk,true));
 missing=-1;root_reload.start++;CHECK(!Scope::publish(sk,sk,false));
 CHECK(!side_temporary.active);DisplayPoseEnd(sk);
 // Last-writer checks never alter native matrices or an explicitly parked
 // idle. Invalid optional limbs fall back to the live grip at the SAME target.
 {
  static PoseMatrix out[69];
  const PoseMatrix id=PoseIdentity();
  for(auto& m:out)m=id;
  auto& nativeGun=field<PoseMatrix>(pose,54*72);
  const PoseMatrix saved=nativeGun;
  nativeGun=id;nativeGun.a[14]=.32f;
  auto& elbow=field<PoseMatrix>(pose,4*72);elbow.a[12]=.23f;
  out[3]=elbow;out[53]=nativeGun;out[0].a[13]=.95f;
  u32 last=69;CHECK(!GripSpace::guard(pose,id,out,last));
  out[0]=id;out[0].a[14]=-.7f;CHECK(!GripSpace::guard(pose,id,out,last));
  out[0].a[14]=-.26f;CHECK(GripSpace::guard(pose,id,out,last)&&last==69);
  out[0]=id;out[0].a[12]=.8f;CHECK(GripSpace::guard(pose,id,out,last)&&last==69);
  out[0]=id;out[53].a[13]=1;CHECK(GripSpace::guard(pose,id,out,last)&&last==1);
  CHECK(PoseBaseline::separation2(out[0],id)==0);
  last=69;CHECK(GripSpace::guard(pose,id,out,last,false)&&last==69);
  nativeGun.a[13]=1;last=69;CHECK(GripSpace::guard(pose,id,out,last)&&last==69);
  nativeGun.a[13]=0;
  out[53]=nativeGun;out[53].a[12]=.04f;out[3].a[12]=.64f;
  const auto target=PoseMul(out[53],out[0]);
  CHECK(GripSpace::guard(pose,id,out,last)&&last==1);
  const auto shown=PoseMul(nativeGun,out[0]);
  CHECK(PoseBaseline::separation2(shown,target)<1.e-9f);
  CHECK(elbow.a[12]==.23f&&nativeGun.a[12]==0);
  out[3]=id;last=54;CHECK(GripSpace::guard(pose,id,out,last)&&last==1);
  elbow=id;nativeGun=saved;
  PoseMatrix raised=id;raised.a[13]=1.f;
  CHECK(PoseSafety::unsafe(cam,cam,PoseMul(raised,cam),id));
  CHECK(!PoseSafety::unsafe(cam,PoseMul(raised,cam),PoseMul(raised,cam),id));
  u8 present[59];memset(present,1,sizeof(present));
  for(auto& m:idle)m=id;idle[54]=raised;
  CHECK(!Scope::build(pose,defs,id,idle,present,58,.5f,1,true,false));
  CHECK(Scope::build(pose,defs,id,idle,present,58,.5f,1,false,true)==58);
 }
 // Changing the parking direction, or which attachment disagrees, must
 // not change the decision. Keep the original scope glass angle when its
 // independent idle samples agree. Never let a vote fill a track hole.
 {
  const auto id=PoseIdentity();
  for(auto& m:idle)m=id;
  for(auto& m:mid[1])m=id;
  mid[1][2].a[14]=.1f;
  auto assess=[&](){return ParkedAds::assess(clip,idle[54],id,aimClip,true,54);};
  for(int i=55;i<59;i++)idle[i]=mid[1][2];
  idle[54]=mid[1][2];u32 mark=reads;
  CHECK(!assess().last&&reads-mark==2);
  for(int axis=12;axis<=14;axis++)for(int sign=-1;sign<=1;sign+=2){
   idle[54]=mid[1][2];idle[54].a[axis]+=sign*.8f;
   for(int i=55;i<59;i++){
    idle[i].a[12]=.12f;
    mark=endpointReads;auto a=assess();
    CHECK(a.last==58&&a.matched&&a.mask==(15u^(1u<<(i-55)))&&endpointReads==mark+3);
    idle[i]=mid[1][2];
   }
  }
  // Even a very large jump is native when the entire assembly moves.
  for(int i=54;i<=58;i++)idle[i].a[14]=1.13f;
  CHECK(!assess().last);
  for(int i=55;i<=58;i++)idle[i]=mid[1][2];
  idle[54]=mid[1][2];idle[54].a[12]=.299f;CHECK(!assess().last);
  idle[54].a[12]=.301f;CHECK(assess().last==58);
  idle[54].a[12]=0;idle[54].a[14]=-2.f;
  CHECK(!ParkedAds::assess(clip,idle[54],id,aimClip,false,54).last);
  CHECK(!ParkedAds::assess(clip,idle[54],id,aimClip,true,53).last);
  CHECK(!ParkedAds::assess(clip,idle[54],id,nullptr,true,54).last);
  idle[55].a[12]=idle[56].a[12]=.05f;CHECK(!assess().last);
  idle[56].a[12]=0;missing=58;CHECK(assess().last==57&&assess().mask==6);
  missing=-1;idle[55].a[12]=0;
  idle[55]=PoseFromQuat(PoseUnit({.026f,0,0,1}));idle[55].a[14]=.103f;
  field<unsigned short>(clip,0x3c)=6;
  later[0][0]=later[1][0]=idle[55];
  CHECK(assess().mask==15);
  later[0][0].a[12]=.08f;
  auto partial=assess();CHECK(partial.last==58&&partial.mask==14);
  root_cache.parkedStorage=GripSpace::layout(clip);
  root_cache.parkedMask=partial.mask;root_reload.start++;
  DisplayPoseBegin(sk);CHECK(Scope::publish(sk,sk,true));
  CHECK(field<PoseMatrix>(pose,55*72).a[14]==0&&field<PoseMatrix>(pose,56*72).a[14]==.1f);
  DisplayPoseEnd(sk);CHECK(!side_temporary.active);
  field<unsigned short>(clip,0x3c)=5;
  DisplayPoseBegin(sk);CHECK(!Scope::publish(sk,sk,true));DisplayPoseEnd(sk);
  CHECK(!root_cache.valid);root_cache.valid=true;
  field<unsigned short>(clip,0x3c)=0;root_cache.parkedStorage=GripSpace::layout(clip);root_cache.parkedMask=15;
  // Two equally plausible two-of-three votes cannot choose an anchor.
  missing=58;idle[55]=mid[1][2];idle[55].a[12]=-.008f;idle[57].a[12]=.008f;
  CHECK(!assess().last);missing=-1;
 }
 // A short cluster needs an independently matching endpoint. No sparse
 // hole, stale temporary write or damaged arm may extend the held range.
 for(auto& m:idle)m=PoseIdentity();
 missing=58;idle[54].a[13]=1;
 for(auto& m:mid[1])m=PoseIdentity();
 CHECK(ParkedAds::assess(clip,idle[54],idle[1],nullptr,true,54).last==0);
 missing=55;
 auto veto=ParkedAds::assess(clip,idle[54],idle[1],aimClip,true,54);
 CHECK(veto.rejectLift&&!veto.last);
 CHECK(!ParkedAds::assess(clip,idle[54],idle[1],nullptr,true,54).rejectLift);
 auto unknown=ParkedAds::assess(clip,idle[54],idle[1],aimClip,false,54);
 CHECK(unknown.rejectLift&&!unknown.last);
 missing=58;
 CHECK(ParkedAds::assess(clip,idle[54],idle[1],aimClip,true,54).last==57);
 mid[1][2].a[14]=.2f;CHECK(!ParkedAds::assess(clip,idle[54],idle[1],aimClip,true,54).last);
 mid[1][2].a[14]=0;missing=56;CHECK(!ParkedAds::assess(clip,idle[54],idle[1],aimClip,true,54).last);
 missing=58;root_cache.parkedLast=57;root_cache.parkedMask=7;root_reload.start++;
 DisplayPoseBegin(sk);CHECK(Scope::publish(sk,sk,true)&&side_temporary.boneCount==57);
 DisplaySideRestore(sk);CHECK(!side_temporary.active);DisplayPoseEnd(sk);
 missing=-1;root_cache.parkedLast=58;root_cache.parkedMask=15;
 // Some high-power optics park all three secondary parts below view.
 missing=58;
 for(int j=55;j<=57;j++)idle[j].a[13]=-1;
 CHECK(!ParkedAds::assess(clip,idle[54],idle[1],aimClip,true,54).last);
 mid[1][2].a[14]=.19f;
 CHECK(ParkedAds::assess(clip,idle[54],idle[1],aimClip,true,54).last==57);
 idle[56].a[13]=0;CHECK(!ParkedAds::assess(clip,idle[54],idle[1],aimClip,true,54).last);
 for(int j=55;j<=57;j++)idle[j].a[13]=0;
 missing=-1;mid[1][2].a[14]=0;
 // Full and short wrist layouts must never borrow a previous definition.
 {
  namespace o=OriginFixture;
  static u8 actor[700];
  field<void*>(actor,0x288)=sk;o::default_side.actor=actor;
  field<unsigned short>(defs,33*36+6)=32;
  replay=true;
  for(auto& m:arm)m=PoseIdentity();
  for(auto& m:endpoint)m=PoseIdentity();
  arm[5].a[14]=.06f;hipSample[2].a[14]=.254f;
  entry[2].a[14]=.214f;mid[0][2].a[14]=mid[1][2].a[14]=.123f;
  ++o::default_side.generation;o::phase=.5f;PoseMatrix shown;
  CHECK(o::DefaultSideReference(defs,&shown)&&std::fabs(shown.a[14]-.224f)<.0001f);
  CHECK(o::default_side_basis.origin.clearance>0);
  float prior=1;
  for(int j=0;j<=100;j++){
   o::phase=j*.005f;CHECK(o::DefaultSideReference(defs,&shown));
   CHECK(shown.a[14]<=prior+.00001f);prior=shown.a[14];
   PoseMatrix direct;CHECK(o::DefaultSideAssetReference(o::phase,direct));
   CHECK(!memcmp(&shown,&direct,sizeof(shown)));
  }
  o::phase=.5f;
  static u8 shortDefs[70*36];field<unsigned short>(shortDefs,33*36+6)=30;
  field<void*>(sk,8)=shortDefs;
  CHECK(o::DefaultSideReference(defs,&shown)&&o::default_side_basis.definition==shortDefs);
  field<void*>(sk,8)=defs;
  idle[54].a[13]=0;++o::default_side.generation;
  CHECK(o::DefaultSideReference(defs,&shown)&&std::fabs(shown.a[14]-.123f)<.0001f);
  idle[54].a[13]=1;arm[5]={};++o::default_side.generation;
  CHECK(o::DefaultSideReference(defs,&shown)&&std::fabs(shown.a[14]-.123f)<.0001f);
  replay=false;o::default_side.actor=nullptr;
 }

 // Optional rows: idle (0,1,54..58), then camera/root/gun triples for HIP,
 // entry, and the two frames surrounding the side midpoint.
 FILE* rows=nullptr;fopen_s(&rows,"origins.dat","rb");
 if(rows){
  PoseMatrix row[19];int total=0,changed=0;missing=-1;
  while(fread(row,sizeof(row),1,rows)==1){
   total++;idle[0]=row[0];idle[1]=row[1];memcpy(idle+54,row+2,5*sizeof(PoseMatrix));
   memcpy(entry,row+10,sizeof(entry));
   hip=PoseMul(PoseMul(row[9],row[8]),PoseInv(row[7]));
   origin.measure(clip,hip);
   {
    namespace o=OriginFixture;
    memcpy(hipSample,row+7,sizeof(entry));memcpy(mid,row+13,sizeof(mid));
    ++o::default_side.generation;
    for(int step=0;step<=10;step++){
     o::phase=step*.1f;
     PoseMatrix shown,again;
     CHECK(o::DefaultSideReference(defs,&shown));
     u32 before=reads;CHECK(o::DefaultSideReference(defs,&again)&&reads==before);
     CHECK(!memcmp(&again,&shown,sizeof(again)));
     PoseMatrix c,r,g;CHECK(o::DefaultSideRawBone(0,o::phase,c)&&o::DefaultSideRawBone(1,o::phase,r)&&o::DefaultSideRawBone(54,o::phase,g));
     PoseMatrix raw=PoseMul(PoseMul(g,r),PoseInv(c));
     if(!origin.delta[2]||step==10){CHECK(!memcmp(&raw,&shown,sizeof(raw)));}
     else CHECK(std::fabs(shown.a[14]-raw.a[14]-origin.delta[2]*RootSmooth(2-2*o::phase))<.0001f);
    }
   }
   if(!origin.delta[2])continue;
   CHECK(detect());changed++;
   for(int j=10;j<=16;j+=3){
    auto root=row[j+1];origin.apply(root,row[j],j==10?0:.5f);
    auto shown=PoseMul(PoseMul(row[j+2],root),PoseInv(row[j]));
    CHECK(PoseRigid(shown));
    if(j==10){for(int i=12;i<15;i++)CHECK(std::fabs(shown.a[i]-hip.a[i])<.001f);}
    else CHECK(shown.a[14]>.15f&&shown.a[14]<hip.a[14]);
   }
  }
  fclose(rows);CHECK(changed>0&&changed<total);
  FILE* log=nullptr;if(!fopen_s(&log,"coverage.txt","w")){fprintf(log,"%d %d",total,changed);fclose(log);}
 }
 // Optional real assets. Keep the current camera, root, equipment, HIP
 // wrist chain and both center samples separate from the actual endpoint.
 FILE* assets=nullptr;fopen_s(&assets,"poses.dat","rb");
 if(assets){
  namespace o=OriginFixture;
  static u8 actor[700];field<void*>(actor,0x288)=sk;o::default_side.actor=actor;
  FILE* log=nullptr;fopen_s(&log,"detail.txt","w");CHECK(log);
  replay=true;PoseMatrix row[28];int num=0,skipped=0;
  while(fread(row,sizeof(row),1,assets)==1){
   idle[0]=row[0];idle[1]=row[1];memcpy(idle+54,row+2,5*sizeof(PoseMatrix));
   memcpy(hipSample,row+7,sizeof(hipSample));memcpy(arm,row+10,sizeof(arm));
   memcpy(entry,row+16,sizeof(entry));memcpy(mid,row+19,sizeof(mid));memcpy(endpoint,row+25,sizeof(endpoint));
   ++o::default_side.generation;
   auto base=PoseMul(idle[1],PoseInv(idle[0]));
   const u32 beforeEnd=endpointReads;
   const auto choice=ParkedAds::assess(clip,PoseMul(idle[54],base),base,aimClip,true,54);
   CHECK(endpointReads-beforeEnd<=3);
   skipped+=beforeEnd==endpointReads;
   const u32 last=choice.last;
   CHECK(!choice.rejectLift||!last);
   const PoseMatrix native=PoseMul(PoseMul(hipSample[2],hipSample[1]),PoseInv(hipSample[0]));
   if(last){
    root_cache.parkedLast=last;root_cache.parkedMask=choice.mask;root_reload.start++;
    u8 raw[sizeof(pose)];memcpy(raw,pose,sizeof(pose));
    DisplayPoseBegin(sk);CHECK(Scope::publish(sk,sk,true));
    CHECK(side_temporary.boneCount==last);
    CHECK(!memcmp(raw+(last+1)*72,pose+(last+1)*72,(69-last)*72));
    DisplayPoseEnd(sk);CHECK(!memcmp(raw,pose,sizeof(pose)));
   }
   for(int i=0;i<=20;i++){
    o::phase=i/20.f;PoseMatrix shown,again,gun,c,r;
    CHECK(o::DefaultSideReference(defs,&shown));
    u32 cold=reads;CHECK(o::DefaultSideReference(defs,&again)&&reads==cold);
    CHECK(!memcmp(&shown,&again,sizeof(shown)));
    CHECK(o::DefaultSideRawBone(0,o::phase,c)&&o::DefaultSideRawBone(1,o::phase,r)&&o::DefaultSideRawBone(54,o::phase,gun));
    PoseMatrix raw=PoseMul(PoseMul(gun,r),PoseInv(c));
    CHECK(!PoseSafety::unsafe(PoseIdentity(),native,shown,PoseIdentity()));
    const auto& shift=o::default_side_basis.origin;
    CHECK(!memcmp(&raw,&shown,12*sizeof(float)));
    if(!last||!shift.delta[2]||i==20)CHECK(!memcmp(&raw,&shown,sizeof(raw)));
    if(i==10){
     CHECK(std::fabs(shown.a[14]-raw.a[14]-shift.delta[2]-shift.clearance)<.0001f);
     fprintf(log,"%d %u %.6f %.6f %.6f %.6f\n",num,last,shift.delta[2],shift.clearance,raw.a[14],shown.a[14]);
    }
   }
   num++;
  }
  fprintf(log,"endpoint-skipped %d/%d\n",skipped,num);fclose(log);fclose(assets);CHECK(num>0);
 }
 return 0;
}
extern "C" void CALLBACK Run(HWND,HINSTANCE,LPSTR,int){
 unsigned checks=0;int line=test(checks);
 FILE* f=nullptr;if(!fopen_s(&f,"report.txt","w")){fprintf(f,"%d %u",line,checks);fclose(f);}
}
