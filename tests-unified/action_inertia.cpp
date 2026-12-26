#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <intrin.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
using u32=unsigned;
using u8=unsigned char;
#include "UniversalRigidPose.h"
template<class T>static T& field(void* p,u32 offset){return *(T*)((u8*)p+offset);}
template<class T>static T engine(u32){static auto f=&GetCurrentThreadId;return (T)&f;}
static u32 RootBytesHash(const u8*,u32){return 1;}
static void SideZoomLodPresent(void*,float,bool){}
static void GestureRestoreVaultLayer(void*){}
static u8 skeleton[64],defs[70*36],pose[70*72];
static bool restore=true;
static void RootLocalRestoreOwned(void*){
 if(restore)field<PoseMatrix>(pose,72)=PoseIdentity();
}
#include "UnifiedDisplayScope.h"
#include "SightInertia.h"
static int test(unsigned& checks){
#define CHECK(c) do{++checks;if(!(c))return __LINE__;}while(0)
 using namespace DisplayHistory;
 field<void*>(skeleton,4)=pose;field<void*>(skeleton,8)=defs;field<u32>(skeleton,0x14)=70;
 const auto id=PoseIdentity();
 field<PoseMatrix>(pose,0)=field<PoseMatrix>(pose,72)=field<PoseMatrix>(pose,54*72)=id;
 Key key={defs,pose,defs,skeleton,pose,defs,1,2,0,54,70,DisplayPoseThread()};
 auto start=[&](u32 now,float dx){
  DisplayPoseBegin(skeleton);
  auto goal=id;goal.a[12]=dx;
  stage(key,now,8,4,defs,id,id,id,goal,goal,goal);
  field<PoseMatrix>(pose,72)=goal;
 };
 auto end=[](){DisplayPoseEnd(skeleton);};
 start(1,.001f);CHECK(!history.valid);end();CHECK(history.valid&&!history.interval);
 start(9,.003f);end();CHECK(history.interval==8&&history.previous.a[12]==.001f);
 CHECK(recent(key,12,8)&&!recent(key,12,9)&&!recent(key,110,8));
 auto changed=key;changed.weaponEpoch++;CHECK(!recent(changed,12,8));
 changed=key;changed.revision++;CHECK(!recent(changed,12,8));
 changed=key;changed.context=nullptr;CHECK(!recent(changed,12,8));
 start(15,.004f);field<PoseMatrix>(pose,72).a[13]=1;end();CHECK(!history.valid);
 start(22,.002f);restore=false;end();CHECK(!history.valid);restore=true;
 field<PoseMatrix>(pose,72)=id;
 start(32,.003f);DisplayPoseBegin(skeleton);end();end();CHECK(!history.valid);
 start(37,.002f);field<void*>(skeleton,8)=pose;end();CHECK(!history.valid);field<void*>(skeleton,8)=defs;
 start(45,.003f);end();start(45,.003f);end();CHECK(history.valid&&!history.interval);
 DisplayPoseBegin(skeleton);end();CHECK(!history.valid);
 ActionInertia::Tangent tangent={};
 auto next=PoseFromQuat(PoseUnit({.01f,.02f,.01f,1}));next.a[12]=.01f;
 tangent.capture(id,next,10,180);CHECK(tangent.span==80);
 for(unsigned i=0;i<=80;i++){
  auto current=id;const bool moved=tangent.offset(current,(float)i);
  CHECK(moved==(i>0&&i<80));CHECK(PoseRigid(current));
  CHECK(current.a[12]>=0&&current.a[12]<.004f);
  if(!moved)CHECK(!memcmp(&current,&id,sizeof(id)));
 }
 tangent.capture(id,next,101,180);CHECK(!tangent.span);
 next.a[12]=.3f;tangent.capture(id,next,10,180);CHECK(!tangent.span);
 // Outgoing velocity starts at the previous presentation time, not at
 // the first incoming sample. Stationary endpoints remain byte-identical.
 auto firing=id;firing.a[14]=.00165f;
 tangent.capture(id,firing,33,180,33);
 auto first=firing;CHECK(tangent.offset(first,0)&&first.a[14]>firing.a[14]);
 auto done=firing;CHECK(!tangent.offset(done,147)&&!memcmp(&done,&firing,sizeof(done)));
 tangent.capture(id,id,33,180,33);CHECK(!tangent.span);
 tangent.capture(id,firing,33,180,101);CHECK(!tangent.span);
 SightInertia::Seam seam={};
 auto old=id;old.a[12]=.012f;
 CHECK(!SightInertia::beginReload(seam,old,id,0,101));
 CHECK(SightInertia::beginReload(seam,old,id,100,100));
 auto offset=id;CHECK(SightInertia::apply(seam,offset,100)&&offset.a[12]==old.a[12]);
 auto recoil=id;recoil.a[14]=.024f;
 CHECK(SightInertia::apply(seam,recoil,140)&&recoil.a[14]==.024f&&std::fabs(recoil.a[12]-.006f)<.00001f);
 auto reverse=id;reverse.a[12]=-.005f;reverse.a[14]=recoil.a[14];
 CHECK(SightInertia::beginReload(seam,recoil,reverse,140,140));
 auto second=reverse;CHECK(SightInertia::apply(seam,second,140)&&std::fabs(second.a[12]-recoil.a[12])<.00001f);
 CHECK(SightInertia::apply(seam,reverse,220)&&seam.duration==0&&reverse.a[12]==-.005f);
 old.a[12]=.5f;CHECK(!SightInertia::beginReload(seam,old,id,0,1));
 for(float fps:{20.f,30.f,60.f,90.f,144.f,240.f}){
  for(bool jitter:{false,true}){
   ActionInertia::Phase phase={};
   float from=1,to=0,v=0,t=0,dt=1000/fps;
   for(int i=0;i<60;i++){
    t+=dt*(jitter?(i%3==0?.22f:1.39f):1.f);
    float x=phase.sample(from,to,t,180,v);CHECK(x>=0&&x<=1);
    if(i%3==1){
     float prior=v;from=x;to=1-to;t=0;
     phase.reverse(from,v,180);
     CHECK(phase.sample(from,to,0,180,v)==x);
     CHECK(std::fabs(v-prior)<.000001f);
    }
   }
   CHECK(phase.sample(from,to,180,180,v)==to&&v==0);
  }
 }
 return 0;
}
extern "C" void CALLBACK Run(HWND,HINSTANCE,LPSTR,int){
 unsigned checks=0;int line=test(checks);
 FILE* f=nullptr;if(!fopen_s(&f,"report.txt","w")){fprintf(f,"%d %u",line,checks);fclose(f);}
}
