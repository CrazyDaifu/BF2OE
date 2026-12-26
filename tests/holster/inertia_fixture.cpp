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
template<class T>static T method(void* p,u32 offset){return field<T>(field<void*>(p,0),offset);}
static u32 now=100,queryId=123;
static u32 clock_ms(){return now;}
static int __stdcall NoCounter(long long*){return 0;}
static auto fallback=&NoCounter;
template<class T>static T engine(u32 address){return address==0x91c3dc?(T)&queryId:(T)&fallback;}
static u8 actor[0x300],a[512],b[512],ctx[8],sk[32],vt[32],pose[70*72],defs[70*36];
static void* current=a;
static void* local_actor(){return actor;}
static void* inspect_weapon(void*){return current;}
static bool RootSkeletonProfile(void* p){return p==sk;}
static bool GestureOwnsPresentation(){return false;}
static void* RootHierarchyReturnAddress=(void*)0x1234;
static struct {void* skeleton;u32 serial;} display_scope={sk,1};
static bool DisplayPoseCanEvaluate(){return true;}
static u32 DisplayPoseSerial(){return display_scope.serial;}
struct ActionBareOwner {u32 id;};
static bool ActionBareLive(ActionBareOwner& o,void*,void* w){return o.id==field<u32>(w,16);}
static bool ActionBareCapture(ActionBareOwner& o,void*,void* w){o.id=field<u32>(w,16);return true;}
static void ActionBareClear(ActionBareOwner& o){o={};}
namespace LocalInfantryAccess {static bool aliveAndControlled(void*){return true;}}
namespace SlideP1 {
 enum {Active=1};static struct {u32 mode;} state;
 static void* animationContextFromComponent(void* p){return p;}
}
static struct {
 u32 genericHolsterEnabled=1,genericHolsterDurationMs=600,genericHolsterPitchMilliDegrees=20000,
 genericHolsterAdsRollMilliDegrees=20000,genericHolsterScreenRollMilliDegrees=13000,
 genericHolsterLoweringMm=650,genericHolsterRetreatMm=280,genericHolsterRotationLeadPercent=65,
 genericHolsterLoweringExponent=3,genericHolsterRetreatExponent=2;
} RuntimeConfig;
static void* __fastcall query(void* p,void*,u32 id){return id==queryId?(u8*)p+0x170:nullptr;}
static int captures=0;
static bool GenericHolsterCaptureLine(void*,void*,bool,PoseMatrix& line){
 line=PoseIdentity();line.a[12]=.1f*++captures;return true;
}
#include "GenericHolsterPresentation.h"
static void observe(){GenericHolsterObserve(sk,actor,0x1234);}
static PoseMatrix deploy(){PoseMatrix root=PoseIdentity();root.a[12]=.0001f*now;return root;}
static bool draw(bool success=true){
 ++display_scope.serial;
 PoseMatrix root=deploy();
 float phase;
 if(!GenericHolsterTransform(sk,actor,root,phase))return false;
 GenericHolsterDrawResult(success,phase);
 return PoseRigid(root);
}
static int checks=0;
#define TEST(x) do{checks++;if(!(x))return __LINE__;}while(0)
static int verify(){
 field<void*>(actor,0x288)=sk;field<void*>(sk,4)=pose;field<void*>(sk,8)=defs;
 field<void*>(vt,12)=(void*)query;
 for(auto item:{a,b}){
  field<void*>(item,0)=vt;field<u32>(item,16)=1;field<void*>(item,0x1a4)=ctx;item[0x1cc]=1;
 }
 for(int i=0;i<70;i++)field<PoseMatrix>(pose,72*i)=PoseIdentity();
 auto& g=generic_holster;
 for(int duration:{100,600,2000})for(int step:{7,16,33,66}){
  RuntimeConfig.genericHolsterDurationMs=duration;
  observe();TEST(GenericHolsterBegin(actor,current,ctx));
  for(int age=0;age<duration;age+=step){
   TEST(draw());TEST(g.lastPhase==GenericHolsterEase((float)age/duration));now+=step;
  }
  TEST(draw()&&GenericHolsterReady());GenericHolsterClear();
  observe();TEST(GenericHolsterBegin(actor,current,ctx));now+=duration/2;TEST(draw());
  float initial=g.lastPhase,oldRate=GenericHolsterOutgoing(g,now),rate=0;
  TEST(oldRate>0&&initial==.5f);const int n=captures;
  GenericHolsterCancel();
  TEST(GenericHolsterPhase(g,0,&rate)==initial&&std::fabs(rate-oldRate)<1.e-7f);
  // Estimate one-sided speed separately from the analytic rate output.
  const float limit=g.carryMs*.005f;
  TEST(limit>0);
  const float measured=(GenericHolsterPhase(g,limit)-initial)/limit;
  TEST(std::fabs(measured-oldRate)<.01f*oldRate);
  TEST(g.duration==duration/2);
  for(unsigned t=0;t<=g.duration;t++){
   const float p=GenericHolsterPhase(g,float(t));
   if(!(p>=0&&p<=.53001f))return __LINE__;
  }
  TEST(GenericHolsterPhase(g,float(g.duration),&rate)==0&&rate==0);
  now+=g.duration/2;TEST(draw());float last=g.lastPhase;oldRate=GenericHolsterOutgoing(g,now);
  observe();TEST(GenericHolsterBegin(actor,current,ctx));
  TEST(captures==n&&oldRate<0);
  TEST(GenericHolsterPhase(g,0,&rate)==last&&std::fabs(rate-oldRate)<1.e-7f);
  GenericHolsterCancel();TEST(g.stage==2&&g.from==last);
  TEST(GenericHolsterPhase(g,0,&rate)==last&&std::fabs(rate-oldRate)<1.e-7f);
  now+=g.duration;float phase;PoseMatrix native=deploy(),shown=native;
  ++display_scope.serial;
  TEST(GenericHolsterTransform(sk,actor,shown,phase)&&phase==0);
  TEST(!std::memcmp(&shown,&native,sizeof(shown)));
  GenericHolsterDrawResult(true,phase);TEST(!g.stage);
 }
 RuntimeConfig.genericHolsterDurationMs=600;
 observe();TEST(GenericHolsterBegin(actor,a,ctx));now+=300;TEST(draw());now+=101;GenericHolsterCancel();TEST(!g.carryMs);
 GenericHolsterClear();observe();TEST(GenericHolsterBegin(actor,a,ctx));now+=300;TEST(draw());now+=7;TEST(draw(false));
 GenericHolsterCancel();TEST(!g.carryMs);
 // Time since a held pose was published must survive request churn.
 GenericHolsterClear();observe();TEST(GenericHolsterBegin(actor,a,ctx));now+=300;TEST(draw());
 GenericHolsterCancel();now+=45;observe();TEST(GenericHolsterBegin(actor,a,ctx));
 now+=65;GenericHolsterCancel();TEST(!g.carryMs);
 // Irregular updates and multiple rapid direction changes stay bounded.
 for(int j=0;j<24;j++){
  now+=j%3==0?13:j%3==1?27:6;
  TEST(draw()&&g.lastPhase>=0&&g.lastPhase<=1);
  const float from=g.lastPhase;
  if(g.stage==1)GenericHolsterCancel();
  else {observe();TEST(GenericHolsterBegin(actor,a,ctx));}
  TEST(GenericHolsterPhase(g,0)==from);
 }
 current=b;observe();TEST(GenericHolsterBegin(actor,b,ctx));TEST(!g.from&&!g.carryMs);
 now+=300;TEST(draw());++field<u32>(b,16);GenericHolsterCancel();TEST(!g.stage);
 return 0;
}
extern "C" void CALLBACK Run(HWND,HINSTANCE,LPSTR,int){
 int line=verify();FILE* out=nullptr;
 if(!fopen_s(&out,"report.txt","w")){fprintf(out,"%d %d",line,checks);fclose(out);}
}
