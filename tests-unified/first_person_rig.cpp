#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <intrin.h>
#include <algorithm>
using u8=unsigned char; using u32=unsigned;
#include "UniversalRigidPose.h"
#include <cstring>
#include <cstdio>

struct Source{const char* name;int parent,id;};
static Source bf2_31[70],bf2_55[70],bf2_111[70],cnd_31[70];
#ifdef VERIFY_LOCAL_ASSETS
#include "asset_profiles.inc"
#endif
static void makeProfiles(){
 static char labels[70][24];
 for(int i=0;i<70;i++)sprintf_s(labels[i],"extra%d",i);
 for(Source* s:{bf2_31,bf2_55,bf2_111,cnd_31}){
  for(int i=0;i<70;i++){
   const int id=s==bf2_111?111+(i*13)%71:(s==bf2_55?55:31)+i;
   s[i]={labels[i],i<2?-1:1,id};
  }
  s[0].name="Camerabone";s[1].name="torus";s[54].name="mesh1";
  for(int j:{2,28}){
   s[j].name=j==2?"L_collar":"R_collar";s[j+1].name=j==2?"L_arm":"R_arm";
   s[j+2].name=j==2?"L_elbowMiddleJoint":"R_elbowJoint";
   s[j+3].name=j==2?"L_lowerarm":"R_lowerarm";s[j+4].name=j==2?"L_ullna":"R_ullna";
   s[j+5].name=j==2?"L_wrist":"R_wrist";
   for(int k=1;k<6;k++)s[j+k].parent=j+k-1;
   for(int k=6;k<26;k++)s[j+k].parent=(k-6)%4?j+k-1:j+5;
   if(s==cnd_31)s[j+5].parent=j+2;
  }
 }
}

struct BfString{u32 pad;char text[16];u32 size,cap;};
struct Bounds{u32 start,stop,limit;};
static_assert(sizeof(BfString)==28 && sizeof(void*)==4,"x86");
static Bounds bounds;
static void* tablePtr=&bounds;
static BfString indexNames[512];
static unsigned char actor[0x300],sk[0x50],pose[72*256],defs[36*256];
static auto module=&GetModuleHandleA;
static auto proc=&GetProcAddress;
static int lookups,tableReads,inject;
template<class T>static T engine(u32 va){
 static auto thread=&GetCurrentThreadId;
 if(va==0x87f104)return (T)&thread;
 ++lookups;
 if(va==0x87f148)return (T)&module;
 if(va==0x87f14c)return (T)&proc;
 if(va==0xa33ae8){
  if(++tableReads==2){
   if(inject==1)bounds.stop-=28;
   if(inject==2)++*(u32*)(actor+0x10);
   if(inject==3)defs[4]++;
   if(inject==4)tablePtr=(void*)1;
  }
  return (T)tablePtr;
 }
 throw 1;
}
template<class T>static T& field(void* p,int off){return *(T*)((u8*)p+off);}
static bool semanticOnly;
#include "FirstPersonRig.h"
#include "FirstPersonRigResolver.h"
static void* local_actor(){return actor;}
static bool RootSkeletonProfile(void*,bool=true);
#include "profile.inc"
static bool fixedNative(void* rig,bool direct){
 const auto shape=FirstPersonRig::fixedShape(rig);
 return shape==FirstPersonRig::FixedShape::Standard||
     (direct&&shape==FirstPersonRig::FixedShape::ShortWrist);
}
using namespace SemanticRig;
static void entry(int id,const char* n){
 BfString& b=indexNames[id]; b={}; b.size=(u32)strlen(n);
 if(b.size<16){memcpy(b.text,n,b.size);b.cap=15;}
 else{*(const char**)b.text=n;b.cap=31;}
}
static void init(Source* data,int count=70,bool flip=false){
 memset(indexNames,0,sizeof(indexNames));memset(pose,0,sizeof(pose));memset(defs,0,sizeof(defs));
 inject=0;tableReads=0;tablePtr=&bounds;bounds={(u32)indexNames,(u32)(indexNames+512),(u32)(indexNames+512)};
 field<u32>(actor,0x10)=70;field<void*>(actor,0x288)=sk;field<u32>(actor,0x2b8)=0;
 field<void*>(sk,4)=pose;field<void*>(sk,8)=defs;field<u32>(sk,0x14)=count;
 auto slot=[flip](int i){return !flip?i:i<0?-1:i<2?1-i:i<28?i+26:i<54?i-26:i==54?55:i==55?54:i;};
 for(int k=0;k<count;k++){
  int i=slot(k);auto v=k<70?data[k]:Source{"aux",1,k+150};
  if(semanticOnly&&count==70&&k==69)v.parent=0;
  if(k>=70){char name[16];sprintf_s(name,"aux%d",k);entry(v.id,name);}else entry(v.id,v.name);
  field<u32>(defs,i*36)=i;field<u32>(defs,i*36+4)=(u32(slot(v.parent))<<16)|v.id;
  pose[i*72+68]=255;pose[i*72+69]=1;
 }
}
static int checks;
#define CHECK(x) do{++checks;if(!(x)){printf("FAIL %d line %d %s\n",checks,__LINE__,#x);return __LINE__;}}while(0)
// Synthetic native owner, name vector and action state. Use the actual
// local process copy API and production resolver, gates, borrow and restore.
static struct {Layout rig;void* definition;} root_cache;
static struct {bool adsReloadAntiClipEnabled=true;} RuntimeConfig;
namespace LocalInfantryAccess { static bool aliveAndControlled(void* p){return p==actor;} }
namespace AdsReloadGrip {
 enum {Count=6,First=28};
 struct Entry {u32 mask;};
 static bool apply(...){throw 2;}
 static void resetHistory(){}
}
static bool SideZoomLodHasDisplayedFullModel(void*){return true;}
enum { RootPoseFinalTuple,RootPoseOutputInvalid,RootPoseBorrowBusy,RootPoseRestoreMismatch,RootPoseRestored };
static void RootPoseCount(int){}
static void RootPosePublish(...){}
static void RootPoseBoundarySnapshot(...){}
static struct {u32 denied,restored,restoreFailed,rootRestoredHash,mechanicalAfterHash;}NativeRootReloadDebug;
static bool mutate;
static bool RootReadAssetFrame(void* asset,u32 slot,u32,PoseMatrix* out){
 if(slot>field<u32>(asset,0x34))return false;
 const auto track=field<unsigned short*>(asset,0x30)[slot];
 if(track>=field<u32>(asset,0x28))return false;
 *out=PoseIdentity();out->a[12]=.125f*slot;
 if(mutate)field<u32>(actor,0x10)++;
 return true;
}
#include "root.inc"
#include "ArmRetarget.h"
template<class T>T Field(void* p,u32 off){return field<T>(p,off);}
#include "../work/crawl/crawl_rig.hpp"
static int verify(){
 makeProfiles();
 for(int left:{4,5,6})for(int right:{30,31,32}){
  init(bf2_31);field<unsigned short>(defs,7*36+6)=left;field<unsigned short>(defs,33*36+6)=right;
  CHECK(fixedNative(sk,true));
  CHECK(ClassifyCrawlRig(sk)==(left==6&&right==32?CrawlRig::Standard:CrawlRig::ShortWrist));
  for(u32 first:{2u,28u}){
   const u32 mask=FirstPersonRig::armMask(defs,first);
   PoseMatrix input[26],target[26],out[26];u8 native[26*72];
   for(auto& m:input)m=PoseIdentity();
   input[2].a[13]=.304f;input[5].a[13]=.29f;
   for(int i=0;i<26;i++)field<PoseMatrix>(native,i*72)=target[i]=input[i];
   target[2].a[13]=0;target[2].a[12]=.196f;
   target[5].a[13]=0;target[5].a[14]=.24f;
   for(int k=0;k<=10;k++){
    memcpy(out,target,sizeof(out));
    CHECK(ArmRetarget::apply(out,native,mask,k*.1f));
    if(mask==63){CHECK(!memcmp(out,target,sizeof(out)));continue;}
    if(!k)CHECK(!memcmp(input,out,sizeof(out)));
    CHECK(!memcmp(input+3,out+3,23*sizeof(PoseMatrix)));
    CHECK(out[2].a[13]==.304f&&PoseRigid(out[2]));
    if(k==10){
     PoseMatrix upper=PoseMul(out[1],out[0]),elbow=PoseMul(out[2],upper),hand=PoseMul(out[5],elbow);
     CHECK(elbow.a[12]>.3039f&&hand.a[14]>.2899f);
    }
   }
   if(mask!=63){
    target[2].a[12]=0;CHECK(!ArmRetarget::apply(target,native,mask,1.f));
    target[2].a[13]=-.2f;CHECK(!ArmRetarget::apply(target,native,mask,1.f));
   }
  }
 }
 init(bf2_31);field<unsigned short>(defs,7*36+6)=3;
 CHECK(!fixedNative(sk,true)&&ClassifyCrawlRig(sk)==CrawlRig::Invalid);

 semanticOnly=true;
 Layout l={};auto cold=[&](){clear();return observe(actor,sk,l);};auto hot=[&](){return profile(actor,sk,l)&&l.revision;};
 for(auto s:{bf2_31,bf2_55,bf2_111,cnd_31}){
  for(bool flip:{false,true}){
   int n=flip?71:70;init(s,n,flip);CHECK(cold());CHECK(l.revision&&l.count==n);
   CHECK(l.camera==u32(flip)&&l.root==u32(!flip)&&l.mesh==54+flip);
   for(int j=0;j<2;j++){
    auto& a=l.arms[j];int start=(int(flip)^j)?28:2;
    CHECK(a.count==(s==cnd_31?4:6));
    for(int i=0;i<a.count;i++)CHECK(a.slot[i]==start+(i==a.count-1?5:i));
   }
   auto rev=l.revision;int reads=lookups;CHECK(hot());CHECK(observe(actor,sk,l));CHECK(rev==l.revision&&reads==lookups);
  }
 }
 init(bf2_31);CHECK(cold());auto rev=l.revision;
 CHECK(SemanticRig::lock());CHECK(!observe(actor,sk,l));SemanticRig::unlock();CHECK(hot()&&l.revision==rev);
 init(cnd_31);CHECK(!hot());CHECK(observe(actor,sk,l)&&rev!=l.revision&&l.arms[0].count==4);
 rev=l.revision;init(bf2_111);CHECK(!hot());CHECK(observe(actor,sk,l)&&rev!=l.revision);
 for(int n:{3,55,69,70,71,96,128,255,256}){
  init(bf2_31,n);CHECK(cold()==(n>=55));if(n>=55)CHECK(hot()&&l.count==n);
 }
 init(bf2_31);field<u32>(sk,0x14)=257;CHECK(!cold());
 init(bf2_31);field<u32>(sk,0x14)=2;CHECK(!cold());
 init(bf2_31);CHECK(cold());
 ++field<u32>(actor,0x10);CHECK(!hot());CHECK(observe(actor,sk,l));
 field<u32>(actor,0x2b8)=1;CHECK(!hot()&&!observe(actor,sk,l));init(bf2_31);CHECK(cold());
 field<void*>(sk,4)=nullptr;CHECK(!hot()&&!observe(actor,sk,l));init(bf2_31);CHECK(cold());
 field<void*>(sk,8)=nullptr;CHECK(!hot()&&!observe(actor,sk,l));init(bf2_31);CHECK(cold());
 pose[68]=0;CHECK(!hot()&&!observe(actor,sk,l));init(bf2_31);CHECK(cold());
 field<u32>(defs,36)=0;CHECK(!hot()&&!observe(actor,sk,l));
 init(bf2_31);entry(31,"NO_CAMERA");CHECK(!cold());
 init(bf2_31);entry(86,"MeSh1");CHECK(!cold());
 init(bf2_31);entry(85,"mesh3");CHECK(!cold());
 init(bf2_31);entry(38,"NO_WRIST");CHECK(cold()&&!l.arms[0].count&&l.arms[1].count==6);
 init(bf2_31);field<unsigned short>(defs,33*36+6)=4;CHECK(cold()&&l.arms[0].count==6&&!l.arms[1].count);
 init(bf2_31);field<unsigned short>(defs,7*36+6)=7;CHECK(!cold());
 init(bf2_31);field<unsigned short>(defs,54*36+6)=0;CHECK(!cold());
 init(bf2_31);field<unsigned short>(defs,4*36+4)=31;CHECK(!cold());
 init(bf2_31);field<unsigned short>(defs,4*36+4)=65535;CHECK(!cold());
 init(bf2_31);bounds.stop--;CHECK(!cold());
 init(bf2_31);bounds.start++;CHECK(!cold());
 init(bf2_31);bounds.limit--;CHECK(!cold());
 init(bf2_31);bounds.start=0;CHECK(!cold());
 init(bf2_31);bounds.start=0x1000;bounds.stop=0x1000+512*28;bounds.limit=bounds.stop;CHECK(!cold());
 init(bf2_31);tablePtr=(void*)1;CHECK(!cold());CHECK(!hot());
 init(bf2_31);indexNames[31].size=256;CHECK(!cold());
 init(bf2_31);indexNames[31].cap=0;CHECK(!cold());
 init(bf2_31);indexNames[31].text[10]='x';CHECK(!cold());
 init(bf2_31);indexNames[31].cap=31;*(u32*)indexNames[31].text=1;CHECK(!cold());
 init(bf2_31);module=nullptr;CHECK(!cold());module=&GetModuleHandleA;
 proc=nullptr;CHECK(!cold());proc=&GetProcAddress;CHECK(cold());
 for(int j=1;j<=4;j++){init(bf2_31);inject=j;CHECK(!cold());CHECK(!hot());}
 init(bf2_31);field<unsigned short>(defs,7*36+6)=5;CHECK(cold()&&l.arms[0].count==5&&l.arms[1].count==6);
 init(bf2_31);field<unsigned short>(defs,54*36+6)=65535;CHECK(!cold());
 init(bf2_31);field<unsigned short>(defs,3*36+6)=80;CHECK(!cold());
 init(bf2_31);field<unsigned short>(defs,1*36+6)=0;CHECK(!cold());
 init(bf2_31);field<unsigned short>(defs,6*36+6)=0;CHECK(cold()&&!l.arms[0].count);
 init(bf2_31);field<unsigned short>(defs,3*36+6)=1;CHECK(cold()&&!l.arms[0].count);
 init(bf2_31);field<unsigned short>(defs,33*36+6)=2;CHECK(cold()&&!l.arms[1].count);
 init(bf2_31);pose[69]=0;CHECK(!cold());
 init(bf2_31);pose[64]=4;CHECK(!cold());
 init(bf2_31);CHECK(cold());field<u32>(sk,0x14)=60;CHECK(!hot());
 init(bf2_31);CHECK(cold());field<void*>(actor,0x288)=nullptr;CHECK(!hot());CHECK(!observe(actor,sk,l));
 init(bf2_31);CHECK(cold());clear();CHECK(!hot());CHECK(!observe(nullptr,nullptr,l));
 init(bf2_31);indexNames[31].size=0;CHECK(!cold());
 init(bf2_31);indexNames[31].cap=10;CHECK(!cold());
 init(bf2_31);entry(31,"CAMERABONE");CHECK(cold());
 init(bf2_31);entry(31,"CAMERABONE_X");CHECK(!cold());
 init(bf2_31);CHECK(cold());
 // A sparse animation can put equipment on the first track.
 u8 clip[96]={1};unsigned short ids[3]={54,0,1},map[70];
 memset(map,255,sizeof(map));map[0]=1;map[1]=2;map[54]=0;
 field<u32>(clip,0x28)=3;field<u32>(clip,0x34)=54;
 field<void*>(clip,0x2c)=ids;field<void*>(clip,0x30)=map;
 CHECK(supports(clip,l));map[54]=65535;CHECK(!supports(clip,l));
 map[54]=0;ids[0]=1;CHECK(!supports(clip,l));ids[0]=54;
 field<u32>(clip,0x34)=53;CHECK(!supports(clip,l));
 field<u32>(clip,0x34)=54;field<u32>(clip,0x28)=2;CHECK(!supports(clip,l));
 field<u32>(clip,0x28)=3;clip[0]=0;CHECK(!supports(clip,l));
 init(bf2_31);bounds.stop=bounds.limit=bounds.start+101*28;CHECK(cold());
 bounds.stop-=28;CHECK(!cold());init(bf2_31);CHECK(cold());
 // A reordered camera and root are valid for reading, never for a Root1 write.
 init(bf2_31,71,true);CHECK(cold());CHECK(!RootCurrentRig(actor,sk,false));
 SnapshotCheck::Current c={};c.actor=actor;c.skeleton=sk;
 SnapshotCheck::clip=clip;SnapshotCheck::context=c;
 SnapshotCheck::Snapshot snap={};ids[0]=55;map[54]=65535;map[55]=0;
 clip[0]=1;field<u32>(clip,0x34)=55;
 CHECK(SnapshotCheck::read(c,snap)&&snap.camera.a[12]==.125f&&snap.root.a[12]==0&&snap.mesh.a[12]==6.875f);
 CHECK(snap.relative.a[12]==6.75f);
 ids[0]=54;CHECK(!SnapshotCheck::read(c,snap)&&snap.reason==SnapshotCheck::InvalidPose);
 ids[0]=55;mutate=true;
 CHECK(!SnapshotCheck::read(c,snap)&&snap.reason==SnapshotCheck::ChangedDuringRead);mutate=false;
 init(bf2_31);entry(86,"L_wrist");CHECK(cold()&&!l.arms[0].count&&l.arms[1].count==6);
 // Relaxed labels identify read-only paths, never a fixed-slot writer.
 init(bf2_31);entry(31,"Camera_Bone");entry(85,"Mesh-1");
 entry(33,"Left.Collar");entry(34,"LeftArm");entry(38,"Left Wrist");
 entry(59,"R-Collar");entry(60,"RArm");entry(64,"Right_Wrist");
 CHECK(cold()&&l.revision&&l.arms[0].count==6&&l.arms[1].count==6&&!RootSkeletonProfile(sk));
 int aliasReads=lookups;CHECK(hot()&&lookups==aliasReads);
 init(bf2_31);entry(85,"Mesh_10");CHECK(!cold());
 init(bf2_31);entry(85,"Me_sh1");CHECK(!cold());
 init(bf2_31);entry(86,"Mesh-1");CHECK(!cold());
 init(bf2_31);entry(86,"LeftWrist");CHECK(cold()&&!l.arms[0].count&&l.arms[1].count==6);
 // Two additional helpers in the wrist path. Never collapse or write them.
 init(bf2_31,72);entry(38,"twist");entry(221,"LeftWrist");
 field<unsigned short>(defs,70*36+6)=7;field<unsigned short>(defs,71*36+6)=70;
 CHECK(cold()&&l.revision&&l.arms[0].count==8&&l.arms[0].slot[7]==71);
 root_cache.rig=l;root_cache.definition=defs;
 for(int i=0;i<72;i++)field<PoseMatrix>(pose,72*i)=PoseIdentity();
 field<PoseMatrix>(pose,2*72).a[12]=.5f;field<PoseMatrix>(pose,28*72).a[12]=.6f;
 field<PoseMatrix>(pose,71*72).a[12]=-.25f;
 float armDistance=0;
 auto measure=[&](){return RootArmDistance(pose,PoseIdentity(),PoseIdentity(),armDistance,defs);};
 CHECK(measure()&&armDistance==.25f);
 CHECK(!RootArmDistance(pose,PoseIdentity(),PoseIdentity(),armDistance,nullptr));
 field<PoseMatrix>(pose,71*72)={};CHECK(measure()&&armDistance==.6f);
 field<PoseMatrix>(pose,33*72)={};CHECK(!measure());
 field<unsigned short>(defs,71*36+6)=1;CHECK(!hot()&&!measure());
 init(bf2_31,73);entry(38,"twist");entry(222,"LeftWrist");
 for(int j=70;j<=72;j++)field<unsigned short>(defs,j*36+6)=j==70?7:j-1;
 CHECK(cold()&&!l.arms[0].count&&l.arms[1].count==6);
 // The input budget also works when no lens feature is running.
 init(bf2_31,71);clear();RootRigInput(actor,100);CHECK(hot());rev=l.revision;
 init(cnd_31,71);RootRigInput(actor,101);CHECK(hot()&&l.revision!=rev);
 init(cnd_31,71,true);CHECK(cold());CHECK(!RootCurrentRig(actor,sk,false));
 // Translate the mesh slot, leave camera/root at the writer's required slots.
 for(int count:{55,69,70,71,128,256}){
  init(cnd_31,count);
  if(count>55)std::swap(field<unsigned short>(defs,54*36+4),field<unsigned short>(defs,55*36+4));
  CHECK(cold());CHECK(l.mesh==u32(count==55?54:55));
  root_cache.rig=l;root_cache.definition=defs;
  PoseMatrix camera,base,mesh;
  CHECK(sample(clip,0,camera,base,mesh,l.mesh)==(count==55?3:7));
  CHECK(RootCurrentRig(actor,sk,true));
  for(int i=0;i<count;i++)field<PoseMatrix>(pose,72*i)=PoseIdentity();
  field<PoseMatrix>(pose,72*2).a[12]=.5f;
  field<PoseMatrix>(pose,72*28).a[12]=.6f;
  float distance=0;
  CHECK(RootArmDistance(pose,PoseIdentity(),PoseIdentity(),distance,defs)&&distance==.5f);
  u8 saved[sizeof(pose)];memcpy(saved,pose,sizeof(saved));
  borrow(l);CHECK(root_temporary.active&&root_temporary.bones==count&&!root_temporary.gripMask);
  CHECK(field<PoseMatrix>(pose,72).a[13]==.125f);
  CHECK(!memcmp(saved,pose,72)&&!memcmp(saved+136,pose+136,sizeof(saved)-136));
  CHECK(root_temporary.mechanicalHash==RootBytesHash(saved+144,(count-2)*72));
  RootLocalRestoreOwned(sk);CHECK(!root_temporary.active&&!memcmp(saved,pose,sizeof(saved)));
  CHECK(root_temporary.mechanicalHash==NativeRootReloadDebug.mechanicalAfterHash);
  ++field<u32>(actor,0x10);borrow(l);CHECK(!root_temporary.active&&!memcmp(saved,pose,sizeof(saved)));
 }
 semanticOnly=false;
 init(cnd_31);
 CHECK(cold()&&!l.revision&&RootSkeletonProfile(sk)&&!RootSkeletonProfile(sk,false));
 CHECK(BF2OECrawlRigShape(actor,sk)==2);
 // CND bypasses forearm helpers. Corrupt unused helpers must not disable
 // an otherwise valid native wrist path.
 root_cache.rig=l;root_cache.definition=defs;
 for(int j=0;j<70;j++)field<PoseMatrix>(pose,72*j)=PoseIdentity();
 field<PoseMatrix>(pose,72*2).a[12]=.5f;field<PoseMatrix>(pose,72*28).a[12]=.6f;
 field<PoseMatrix>(pose,72*5)={};field<PoseMatrix>(pose,72*31)={};
 CHECK(measure()&&armDistance==.5f);
 field<PoseMatrix>(pose,72*7)={};CHECK(measure()&&armDistance==.6f);
 CHECK(!BF2OECrawlRigShape(nullptr,sk)&&!BF2OECrawlRigShape(actor,nullptr));
 init(bf2_31);CHECK(fixedNative(sk,false)&&!RootSkeletonProfile(sk,false));
 CHECK(!BF2OECrawlRigShape(actor,sk));
 CHECK(cold()&&!l.revision);
 const int reads=lookups;
 CHECK(observe(actor,sk,l)&&!l.revision&&l.count==70&&l.mesh==54&&reads==lookups);
 CHECK(!hot());
 // Same count, same parents. Slot IDs alone reveal a swapped mesh pair.
 std::swap(field<unsigned short>(defs,54*36+4),field<unsigned short>(defs,55*36+4));
 CHECK(fixedNative(sk,false)&&!RootSkeletonProfile(sk));
 CHECK(observe(actor,sk,l)&&l.revision&&l.mesh==55&&!RootSkeletonProfile(sk));
 CHECK(profile(actor,sk,l)&&l.mesh==55);
 CHECK(!BF2OECrawlRigShape(actor,sk));
 init(bf2_31);CHECK(!RootSkeletonProfile(sk));
 RootRigInput(actor,381);CHECK(profile(actor,sk,l)&&!l.revision&&RootSkeletonProfile(sk));
 CHECK(BF2OECrawlRigShape(actor,sk)==1);
 CHECK(SemanticRig::lock());CHECK(!BF2OECrawlRigShape(actor,sk));SemanticRig::unlock();
 for(int i=2;i<28;i++)std::swap(field<unsigned short>(defs,i*36+4),field<unsigned short>(defs,(i+26)*36+4));
 CHECK(!RootSkeletonProfile(sk));
 CHECK(observe(actor,sk,l)&&l.revision&&l.arms[0].slot[0]==28&&l.arms[1].slot[0]==2);
 CHECK(!RootSkeletonProfile(sk));
 // A map can reuse the same arrays. Neither an old conflict nor an old
 // fixed approval can survive first-person owner or layout reuse.
 RootRigInput(nullptr,382);
 init(bf2_31);++field<u32>(actor,0x10);
 CHECK(!RootSkeletonProfile(sk)&&!profile(actor,sk,l));
 RootRigInput(actor,383);CHECK(RootSkeletonProfile(sk)&&profile(actor,sk,l)&&!l.revision);
 const int readyReads=lookups;
 RootRigInput(actor,384);CHECK(lookups==readyReads);
 // A temporary borrow denies writers, then the same valid definition may resume.
 field<u32>(pose,64)=1;RootRigInput(actor,384);
 CHECK(!RootSkeletonProfile(sk)&&!profile(actor,sk,l)&&lookups==readyReads);
 field<u32>(pose,64)=0;RootRigInput(actor,384);
 CHECK(RootSkeletonProfile(sk)&&lookups==readyReads);
 // A confirmed loss of structure invalidates the old approval even when
 // the same addresses and name IDs return under a changed registry.
 field<u32>(sk,0x14)=0;RootRigInput(actor,384);
 CHECK(!RootSkeletonProfile(sk)&&!profile(actor,sk,l)&&lookups==readyReads);
 field<u32>(sk,0x14)=70;entry(38,"NO_WRIST");
 RootRigInput(actor,385);CHECK(profile(actor,sk,l)&&l.revision&&!l.arms[0].count&&!RootSkeletonProfile(sk));
 CHECK(lookups>readyReads);
 init(bf2_31);entry(86,"L_wrist");clear();
 RootRigInput(actor,386);CHECK(profile(actor,sk,l)&&l.revision&&!l.arms[0].count&&!RootSkeletonProfile(sk));
 init(bf2_31);
 root_cache.rig={};root_cache.definition=defs;
 for(u32 bone=0;bone<70;bone++)field<PoseMatrix>(pose,72*bone)=PoseIdentity();
 const PoseMatrix camera=PoseIdentity();
 PoseMatrix raw=camera, target=camera;raw.a[14]=.30f;target.a[14]=.04f;
 PoseMatrix limited=target, legacy=target;
 float gain=1;
 CHECK(RootArmNearLimitWithGain(pose,&camera,&raw,&limited,gain)&&gain>0&&gain<1);
 CHECK(RootArmNearLimit(pose,&camera,&raw,&legacy)&&memcmp(&limited,&legacy,sizeof(limited))==0);
 NativeArmEnvelopeDebug.gainBits=0;
 float nextGain=1;limited=target;
 CHECK(RootArmNearLimitWithGain(pose,&camera,&raw,&limited,nextGain)&&nextGain==gain);
 PoseMatrix bad=raw;bad.a[15]=0;
 nextGain=.25f;limited=target;
 CHECK(!RootArmNearLimitWithGain(pose,&camera,&bad,&limited,nextGain)&&nextGain==.25f&&memcmp(&limited,&target,sizeof(target))==0);
 init(bf2_31);clear();module=nullptr;
 RootRigInput(actor,500);CHECK(!RootSkeletonProfile(sk)&&!profile(actor,sk,l));
 module=&GetModuleHandleA;
 const int deniedReads=lookups;
 RootRigInput(actor,749);CHECK(!RootSkeletonProfile(sk)&&lookups==deniedReads);
 RootRigInput(actor,750);CHECK(RootSkeletonProfile(sk)&&profile(actor,sk,l)&&!l.revision);
#ifdef VERIFY_LOCAL_ASSETS
 init(installedStock);clear();
 RootRigInput(actor,751);CHECK(RootSkeletonProfile(sk,false)&&profile(actor,sk,l)&&!l.revision);
 init(installedCnd);CHECK(!RootSkeletonProfile(sk));
 RootRigInput(actor,752);CHECK(RootSkeletonProfile(sk)&&!RootSkeletonProfile(sk,false)&&profile(actor,sk,l)&&!l.revision);
#endif
 return 0;
}
extern "C" void CALLBACK Run(HWND,HINSTANCE,LPSTR,int){
 int line=verify();FILE* f=nullptr;
 if(!fopen_s(&f,"result.txt","w")){fprintf(f,"%d %d",line,checks);fclose(f);}
}
