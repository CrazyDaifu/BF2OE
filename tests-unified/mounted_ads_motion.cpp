#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstring>
using u8=unsigned char;
using u32=unsigned;
#include "UniversalRigidPose.h"
#include <initializer_list>
template<class T>static T& field(void* p,u32 o){return *reinterpret_cast<T*>((u8*)p+o);}
template<class T>static T engine(u32 p){static auto thread=&GetCurrentThreadId;return p==0x87f104?(T)&thread:(T)p;}
static u32 RootBytesHash(const u8* p,u32 n){u32 h=0;while(n--)h=33*h+*p++;return h;}
static void SideZoomLodPresent(void*,float,bool){}
static void GestureRestore(void*){}
static void RootLocalRestoreOwned(void*){}
#include "UnifiedDisplayScope.h"
#include "GripSpace.h"
#include "PlaybackInstanceList.h"
#include "mounted.inc"
struct Node {
 u8 trigger[64],bundle[64],clip[80],head[16],record[16],link[16],instance[80];
 void* slot;
 PoseMatrix samples[128];
 void init(u32 type,bool loop,float z){
  slot=bundle;
  field<u32>(trigger,0)=type;field<void*>(trigger,8)=&slot;field<void*>(trigger,12)=&slot+1;
  field<void*>(bundle,4)=head;field<u32>(bundle,8)=1;field<u8>(bundle,0x2b)=loop;
  field<void*>(head,0)=field<void*>(head,4)=record;field<void*>(record,0)=head;
  field<void*>(record,12)=clip;clip[0]=1;field<int>(clip,0x24)=-1;field<unsigned short>(clip,0x3c)=5;field<void*>(clip,0x40)=samples;
  field<void*>(link,8)=instance;field<void*>(instance,8)=bundle;field<void*>(instance,12)=trigger;
  field<float>(instance,0x20)=field<float>(instance,0x24)=field<float>(instance,0x28)=1;
  for(auto& x:samples){x=PoseIdentity();x.a[14]=z;}
 }
};
static Node idle,entry,walk,fire;
static u8 ctx[128],mainNode[64],list[16];
static unsigned reads;
static void* NativeAimRoot(void*){return entry.trigger;}
static bool RootReadAssetFrame(void* asset,u32 bone,u32 frame,PoseMatrix* result){
 ++reads;
 if(frame>=field<unsigned short>(asset,0x3c))return false;
 *result=bone==54?field<PoseMatrix*>(asset,0x40)[frame]:PoseIdentity();
 return PoseRigid(*result);
}
#include "MountedAdsMotion.h"
static unsigned checks,cases,hits;
static int test(){
 using namespace MountedAdsMotion;
#define CHECK(x) do{++checks;if(!(x))return __LINE__;}while(0)
 entry.init(0x941610,false,.202f);idle.init(0x941c60,true,.331f);
 walk.init(0x941468,true,.202f);fire.init(0x941408,false,.202f);
 field<u32>(idle.instance,60)=4;field<u32>(walk.instance,60)=5;field<u32>(fire.instance,60)=6;
 field<u32>(entry.trigger,0x30)=4;field<u32>(fire.trigger,0x30)=1;
 void* branches[]={mainNode,ctx};void* children[]={idle.trigger,walk.trigger,fire.trigger};
 field<void*>(entry.trigger,24)=branches;field<void*>(entry.trigger,28)=branches+2;
 field<u32>(mainNode,0)=0x941c60;field<void*>(mainNode,24)=children;field<void*>(mainNode,28)=children+3;
 field<void*>(ctx,0x48)=entry.trigger;field<void*>(ctx,0x60)=list;field<u32>(ctx,0x64)=3;
 field<void*>(list,0)=idle.link;field<void*>(idle.link,0)=walk.link;field<void*>(walk.link,0)=fire.link;
 field<void*>(fire.link,0)=list;
 const auto& reference=idle.samples[0];
 auto probe=[&](){reset(true);return correction(plan,ctx,idle.bundle,reference,.202f);};
 CHECK(std::fabs(probe()-.129f)<.00001f);
 unsigned cold=reads;
 for(int i=0;i<=20;i++)for(int j=0;j<=20;j++){
  float m=i*.05f,f=j*.05f;
  field<float>(walk.instance,0x28)=m;field<float>(fire.instance,0x28)=f;
  const float live=.331f-.129f*(m*(1-f)+f)+.002f*m-.012f*f;
  float out=live+correction(plan,ctx,idle.bundle,reference,live);
  CHECK(std::fabs(out-(.331f+.002f*m-.012f*f))<.000001f);
 }
 CHECK(reads==cold);
 field<float>(idle.instance,0x28)=.25f;
 CHECK(std::fabs(correction(plan,ctx,idle.bundle,reference,.202f)-.129f)<.00001f);
 field<float>(idle.instance,0x28)=1;
 field<u32>(fire.instance,60)=5;CHECK(!contribution(plan,ctx));field<u32>(fire.instance,60)=6;
 field<u8>(fire.instance,0x37)=1;CHECK(!contribution(plan,ctx));field<u8>(fire.instance,0x37)=0;
 field<float>(fire.instance,0x20)=-1;field<float>(fire.instance,0x24)=-1;
 CHECK(!contribution(plan,ctx));field<float>(fire.instance,0x20)=field<float>(fire.instance,0x24)=1;
 field<float>(fire.instance,0x28)=-.5f;CHECK(!contribution(plan,ctx));field<float>(fire.instance,0x28)=1;
 CHECK(!correction(plan,ctx,walk.bundle,reference,.202f));
 field<void*>(fire.link,8)=walk.instance;CHECK(!contribution(plan,ctx));field<void*>(fire.link,8)=fire.instance;
 field<void*>(walk.link,0)=list;field<u32>(ctx,0x64)=2;
 CHECK(std::fabs(correction(plan,ctx,idle.bundle,reference,.202f)-.129f)<.00001f);
 field<void*>(idle.link,0)=fire.link;
 CHECK(std::fabs(correction(plan,ctx,idle.bundle,reference,.202f)-.129f)<.00001f);
 field<void*>(idle.link,0)=walk.link;field<void*>(walk.link,0)=fire.link;field<u32>(ctx,0x64)=3;
 field<u32>(ctx,0x64)=4;CHECK(!contribution(plan,ctx));field<u32>(ctx,0x64)=3;
 for(int i=0;i<=20;i++){
  const float other=.202f+i*.001f;
  CHECK(std::fabs(other+correction(plan,ctx,idle.bundle,reference,other)-(.331f+i*.001f))<.00001f);
 }
 CHECK(reads==cold);
 CHECK(!correction(plan,ctx,idle.bundle,reference,.331f));
 field<void*>(fire.link,0)=nullptr;CHECK(!contribution(plan,ctx));field<void*>(fire.link,0)=list;
 field<void*>(fire.instance,12)=walk.trigger;CHECK(!contribution(plan,ctx));field<void*>(fire.instance,12)=fire.trigger;
 field<void*>(ctx,0x48)=ctx;CHECK(!contribution(plan,ctx));field<void*>(ctx,0x48)=entry.trigger;
 field<void*>(fire.clip,0x40)=walk.samples;CHECK(!contribution(plan,ctx)&&!probe());
 field<void*>(fire.clip,0x40)=fire.samples;
 field<void*>(mainNode,28)=children+2;CHECK(!probe());field<void*>(mainNode,28)=children+3;
 field<u32>(fire.trigger,0x30)=8;CHECK(!probe());field<u32>(fire.trigger,0x30)=1;
 fire.samples[0].a[14]=.06f;CHECK(!probe());fire.samples[0].a[14]=.202f;
 walk.samples[1].a[14]+=.1f;CHECK(!probe());walk.samples[1].a[14]=.202f;
 walk.samples[2].a[14]=.331f;CHECK(!probe());walk.samples[2].a[14]=.202f;
 walk.samples[4].a[14]=.331f;CHECK(!probe());walk.samples[4].a[14]=.202f;
 walk.samples[0].a[13]=-.06f;CHECK(!probe());walk.samples[0].a[13]=0;
 idle.samples[4].a[14]=.4f;CHECK(!probe());idle.samples[4]=reference;
 entry.samples[4]=fire.samples[4]=reference;
 CHECK(probe()==0&&plan.status==Status::Active);
 field<float>(fire.instance,0x28)=0;CHECK(std::fabs(contribution(plan,ctx)-.129f)<.00001f);
 reset(false);CHECK(!correction(plan,ctx,idle.bundle,reference,.202f));
 // Replay live weights with an oblique camera. Only the temporary root
 // may change. The existing hierarchy restores the whole native pose.
 static u8 sk[32],defs[70*36],pose[70*72],before[70*72];
 field<void*>(sk,4)=pose;field<void*>(sk,8)=defs;field<u32>(sk,0x14)=70;
 const auto cam=PoseFromQuat(PoseUnit({.1f,.3f,-.15f,.9f}));
 field<PoseMatrix>(pose,0)=cam;
 field<PoseMatrix>(pose,54*72)=PoseIdentity();
 entry.samples[4]=fire.samples[4]=walk.samples[0];
 reset(true);
 for(unsigned step=0;step<=40;step++){
  float w=(step<=20?step:40-step)*.05f;
  field<float>(walk.instance,0x28)=w;
  float live=.331f-.129f*w+.001f*w;
  PoseMatrix gun=reference;gun.a[14]=live;
  auto root=PoseMul(gun,cam);field<PoseMatrix>(pose,72)=root;
  memcpy(before,pose,sizeof(pose));
  const float dz=correction(plan,ctx,idle.bundle,reference,live);
  AdsActionDepth::translate(root,cam,dz);
  DisplayPoseBegin(sk);
  CHECK(DisplayLocalsPublish(sk,pose,defs,RootBytesHash(pose,sizeof(pose)),1,1,&root));
  const auto shown=PoseMul(field<PoseMatrix>(pose,72),PoseInv(cam));
  CHECK(std::fabs(shown.a[14]-(.331f+.001f*w))<.000001f);
  for(unsigned i=0;i<14;i++)CHECK(std::fabs(shown.a[i]-gun.a[i])<.000001f);
  DisplayPoseEnd(sk);CHECK(!memcmp(before,pose,sizeof(pose)));
 }
 // Optional actual camera-relative motion tracks, with synthetic mix factors.
 FILE* cycle=nullptr;fopen_s(&cycle,"cycle.dat","rb");
 if(cycle){
  for(Node* node:{&idle,&entry,&walk,&fire}){
   u32 n;CHECK(fread(&n,4,1,cycle)&&n>=2&&n<=128);
   CHECK(fread(node->samples,sizeof(PoseMatrix),n,cycle)==n);
   field<unsigned short>(node->clip,0x3c)=(unsigned short)n;
  }
  fclose(cycle);reset(true);
  float peak=0,corrected=0;unsigned steps=0;
  const u32 n=field<unsigned short>(walk.clip,0x3c),k=field<unsigned short>(fire.clip,0x3c);
  const float z=reference.a[14],moveZ=walk.samples[0].a[14],fireZ=fire.samples[k-1].a[14];
  for(u32 i=0;i<n;i++)for(u32 j=0;j<k;j++)for(int w=0;w<=10;w++){
   const float m=w*.1f,f=j+1==k?0.f:1.f-j/float(k);
   field<float>(walk.instance,0x28)=m;field<float>(fire.instance,0x28)=f;
   float live=z+(walk.samples[i].a[14]-z)*m;live+=(fire.samples[j].a[14]-live)*f;
   const float out=live+correction(plan,ctx,idle.bundle,reference,live);
   const float residual=(walk.samples[i].a[14]-moveZ)*m*(1-f)+(fire.samples[j].a[14]-fireZ)*f;
   CHECK(std::fabs(out-z-residual)<.000001f);
   if(std::fabs(live-z)>peak)peak=std::fabs(live-z);
   if(std::fabs(out-z)>corrected)corrected=std::fabs(out-z);
   if(!steps)cold=reads;
   CHECK(reads==cold);steps++;
  }
  FILE* stats=nullptr;fopen_s(&stats,"cycle.txt","w");CHECK(stats);
  fprintf(stats,"steps=%u before=%.3f after=%.3f mm",steps,peak*1000,corrected*1000);fclose(stats);
 }
 // Idle, entry endpoint, movement start/end, fire return, idle end.
 FILE* input=nullptr;fopen_s(&input,"frames.dat","rb");
 if(input){
  PoseMatrix v[6];
  while(fread(v,sizeof(v),1,input)==1){
   ++cases;auto q=choose(v[0],v[1],v[2],v[3],v[4],v[5]);
   if(!q.move)continue;
   hits++;CHECK(std::fabs(v[0].a[14]-v[2].a[14]-q.move)<.000001f);
   if(q.fire)CHECK(std::fabs(v[0].a[14]-v[4].a[14]-q.fire)<.000001f);
  }
  fclose(input);CHECK(cases>0);
 }
 return 0;
}
extern "C" void CALLBACK Run(HWND,HINSTANCE,LPSTR,int){
 const int error=test();FILE* f=nullptr;
 if(!fopen_s(&f,"report.txt","w")){fprintf(f,"%d %u %u %u",error,checks,cases,hits);fclose(f);}
}
