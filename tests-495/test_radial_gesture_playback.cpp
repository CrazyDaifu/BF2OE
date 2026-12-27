#include <fstream>
#include <vector>
#include <cstring>
using u32=unsigned;
using u8=unsigned char;

struct {u32 resourceReason,resourceReady,resourceAttempts;} RadialGestureDebug;
struct {u32 radialGestureEnterPercent,radialGestureExitPercent,radialGestureOffsetXMm,radialGestureOffsetYMm,radialGestureOffsetZMm;} RuntimeConfig={18,27};
static u32 revision,reads,samples,opens,closes;
static bool known=true;
static std::vector<u8> zip;
#undef UINT_MAX
// PRODUCTION
#define CHECK(x) if(!(x)){std::ofstream("result.txt")<<__LINE__<<": "<<#x;return;}
extern "C" void __stdcall Run(void*,void*,char*,int){
 std::ifstream stream("pack.zip",std::ios::binary);
 zip.assign(std::istreambuf_iterator<char>(stream),std::istreambuf_iterator<char>());
 gesture_random=89;
 GestureClip* first=GestureAcquire(4,nullptr,nullptr);
 CHECK(first&&first->id>=28&&first->id<=30&&samples==26*60&&opens==1&&closes==1)
 u32 prior=first->id,seen=0;
 for(int i=0;i<60;i++){
  GestureRemember(4,prior);
  GestureClip* current=GestureAcquire(4,nullptr,nullptr);
  CHECK(current&&current->id!=prior)
  prior=current->id;seen|=1u<<(prior-28);
 }
 CHECK(seen==7&&samples==3*26*60)
 u32 cold=reads;
 CHECK(GestureAcquire(4,nullptr,nullptr)&&reads==cold)
 // File replacement must not overwrite either pinned clip.
 GestureClip* queued=GestureAcquire(1,first,nullptr);
 CHECK(queued)
 u32 a=first->id,b=queued->id;
 ++revision;
 for(u32 cmd=1;cmd<=11;cmd++){
  GestureClip* loaded=GestureAcquire(cmd,first,queued);
  CHECK(loaded&&loaded!=first&&loaded!=queued&&loaded->gesture_baf_data.frames==60)
 }
 CHECK(reads>cold&&first->id==a&&queued->id==b)
 // A bad alternative should fall back to the only working variant.
 ++revision;CHECK(GestureEnsureIndex(zip.data()))
 gesture_entries[1].crc^=1;
 GestureRemember(1,1);
 GestureClip* only=GestureAcquire(1,nullptr,nullptr);
 CHECK(only&&only->id==1)
 cold=reads;
 CHECK(GestureAcquire(1,nullptr,nullptr)==only&&reads==cold)
 gesture_entries[0].present=0;
 CHECK(!GestureAcquire(1,nullptr,nullptr)&&opens==closes)
 known=false;
 CHECK(GestureAcquire(1,nullptr,nullptr))
 cold=reads;
 CHECK(GestureAcquire(1,nullptr,nullptr)&&reads>cold)
 known=true;++revision;
 GestureClip* partial=GestureAcquire(1,nullptr,nullptr);
 CHECK(partial&&partial->id==2)
 partial->gesture_baf_left[5]=-1;
 GestureClip* complete=GestureAcquire(1,nullptr,nullptr,true);
 CHECK(complete&&complete->id==1&&gesture_entries[1].shortIncompatible)
 CHECK(GestureAcquire(1,nullptr,nullptr,false)==partial)
 ++revision;CHECK(GestureEnsureIndex(zip.data())&&!gesture_entries[1].shortIncompatible)
 u8 data[136]={71,83,80,49,1,12,24,80,0,0,0x85,0xff};
 auto p=GestureParseParameters(data,sizeof(data),1);
 CHECK(p.enter==12&&p.exit==24&&p.follow==80&&!p.fit&&p.offset[0]==-123)
 CHECK(GestureParseParameters(data,sizeof(data),2).follow==50)
 data[5]=41;
 CHECK(GestureParseParameters(data,sizeof(data),1).enter==18)
 CHECK(GestureParseParameters(data,135,1).exit==27)
 u8 profile[238]={71,83,80,50,1,12,24,80,0,0,0x85,0xff};
 profile[136]=3;std::memcpy(profile+137,"M16",3);
 profile[232]=56;profile[233]=255;profile[234]=45;
 p=GestureParseParameters(profile,sizeof(profile),1);
 GestureWeaponOffsets(p,profile,sizeof(profile),"m16a2",5);
 CHECK(p.offset[0]==-123)
 GestureWeaponOffsets(p,profile,sizeof(profile),"m16",3);
 CHECK(p.offset[0]==-300&&p.offset[1]==45&&p.follow==80)
 GestureMotion m={};
 GestureMotionStep(m,10,true,.108f,-.152f,.148f,-.22f);
 CHECK(m.clearance==0&&m.sway[0]==0)
 GestureMotionStep(m,26,true,.116f,-.16f,.14f,-.22f);
 CHECK(m.sway[0]>0&&m.sway[1]<0)
 float x=m.sway[0];
 GestureMotionStep(m,26,true,.1f,0,.1f,-.22f);
 CHECK(m.sway[0]==x)
 GestureMotionStep(m,42,false,.1f,0,.1f,-.22f);
 CHECK(m.sway[0]<x&&m.sway[0]>0)
 GestureMotionStep(m,300,true,.03f,0,.11f,-.22f);
 CHECK(m.clearance==.055f&&m.sway[0]==0)
 GestureMotionStep(m,600,true,.19f,-.21f,.21f,-.45f);
 CHECK(m.clearance==.055f&&m.sway[1]==0)
 GestureMotionStep(m,616,true,.45f,-.5f,.2f,-.2f);
 CHECK(m.sway[0]==0&&m.sway[1]==0&&m.clearance>.052f&&m.clearance<.055f)
 for(int i=1;i<90;i++)GestureMotionStep(m,616+i*16,false,.13f,0,.2f,-.2f);
 CHECK(m.clearance<.001f)
 for(int i=1;i<65;i++)GestureMotionStep(m,2050+i*16,false,.03f,0,.20f,-.20f);
 CHECK(m.clearance>.054f)
 // Exact endpoints, finite curved phases, proximal lead and wrist settling.
 for(u32 bone=0;bone<26;bone++)for(bool exit:{false,true}){
  float begin=exit?1.f:0.f;
  CHECK(GestureJointWeight({0,exit},bone,.5f)==begin)
  CHECK(GestureJointWeight({1,exit},bone,.5f)==1-begin)
  for(int i=0;i<=100;i++){
   float t=i*.01f;
   float weight=GestureJointWeight({t,exit},bone,.5f);
   CHECK(weight>=-.025f&&weight<=1.025f)
   PoseMatrix a=PoseIdentity(),b=PoseFromQuat(PoseUnit({.1f,.4f,.3f,.8f}));
   b.a[12]=.3f;
   auto pose=GestureJointBlend(a,b,{t,exit},bone);
   CHECK(PoseRigid(pose)&&pose.a[12]>=0&&pose.a[12]<=.3f)
  }
 }
 CHECK(GestureJointWeight({.25f,false},0,0)<.20f)
 CHECK(GestureJointWeight({.25f,true},0,0)>.85f)
 CHECK(GestureJointWeight({.5f,false},0,0)>GestureJointWeight({.5f,false},5,0))
 CHECK(GestureJointWeight({.5f,true},0,0)<GestureJointWeight({.5f,true},5,0))
 // Two 100 degree turns must not unwind 260 degrees through one
 // sleeve joint merely to save 40 degrees at the palm.
 using namespace GestureTrajectory;
 PoseMatrix start[6],end[6],out[6];
 for(int i=0;i<6;i++){
  start[i]=PoseIdentity();start[i].a[13]=i?.09f:0;
  end[i]=start[i];
 }
 for(int i=3;i<=4;i++){
  end[i]=PoseFromQuat(PoseUnit({0,.76604444f,0,.64278761f}));
  end[i].a[13]=.09f;
 }
 end[0].a[12]=-.17f;
 for(bool exit:{false,true}){
  Path path={};float total=0,forearm=0;
  PoseMatrix priorLocal=exit?end[3]:start[3];
  PoseMatrix previous=wrist(exit?end:start);
  for(int i=0;i<=60;i++){
   CHECK(blend(path,out,start,end,{i/60.f,exit,0},exit?270.f:180.f,false))
   PoseMatrix cur=wrist(out);CHECK(PoseRigid(cur))
   float cosine=PoseFromMatrix(PoseMul(PoseInv(previous),cur)).w;
   total+=2*PoseAcos(cosine<0?-cosine:cosine);
   float bend=PoseFromMatrix(PoseMul(PoseInv(priorLocal),out[3])).w;
   forearm+=2*PoseAcos(bend<0?-bend:bend);
   priorLocal=out[3];previous=cur;
  }
  CHECK(total>3.40f&&total<3.65f&&forearm<2.05f)
  for(int i=0;i<6;i++)for(int j=0;j<16;j++)CHECK(out[i].a[j]==(exit?start:end)[i].a[j])
 }
 Path path={};
 // A collar and upper arm rotating 160 degrees each would take the
 // articulated guide through the opposite hemisphere of the palm arc.
 PoseMatrix folded[6];
 for(int i=0;i<6;i++){
  folded[i]=start[i];
  if(i<2){
   folded[i]=PoseFromQuat(PoseUnit({0,.98480775f,0,.17364818f}));
   folded[i].a[13]=start[i].a[13];
  }
 }
 for(bool returning:{false,true}){
  Path route={};
  PoseMatrix lastPose=wrist(returning?folded:start);
  for(int i=0;i<=180;i++){
   CHECK(blend(route,out,start,folded,{i/180.f,returning,0},180,false))
   CHECK(route.guideShoulder)
   PoseMatrix hand=wrist(out);
   CHECK(PoseFromMatrix(PoseMul(PoseInv(lastPose),hand)).w>.999f)
   lastPose=hand;
  }
 }
 for(float sign:{-1.f,1.f}){
  PoseMatrix goal=PoseFromQuat(PoseUnit({1,0,0,.001f*sign}));
  PoseMatrix corrected=guideRotation(start[0],goal,.7f);
  CHECK(corrected.a[5]>.9999f)
 }
 // A folded support grip can carry the requested elbow through the
 // shoulder. Its direction must lose influence before it changes sign.
 PoseMatrix nearShoulder=PoseIdentity(),joint=PoseIdentity(),shoulder=PoseIdentity();
 joint.a[13]=.24f;
 for(float x:{-.005f,0.f,.005f}){
  nearShoulder.a[12]=x;
  CHECK(steerShoulder(shoulder,joint,nearShoulder)<.001f)
  CHECK(shoulder.a[0]>.999f&&PoseRigid(shoulder))
 }
 // The grip crosses 180 degrees during movement; a per-frame shortest
 // arc would reverse the joint halfway through an otherwise smooth exit.
 for(int jointIndex:{1,5})for(bool returning:{false,true}){
  PoseMatrix changing[6];Path route={};
  for(int j=0;j<6;j++)changing[j]=start[j];
  PoseMatrix priorPose=PoseIdentity();
  for(int k=0;k<=120;k++){
   float step=.012f-.024f*k/120;
   changing[jointIndex]=PoseFromQuat(PoseUnit({0,1,0,step}));
   changing[jointIndex].a[13]=start[jointIndex].a[13];
   CHECK(blend(route,out,changing,start,{k/120.f,returning,0},180,false))
   PoseMatrix now=wrist(out);
   if(k)CHECK(PoseFromMatrix(PoseMul(PoseInv(priorPose),now)).w>.995f)
   priorPose=now;
  }
 }
 PoseMatrix last=wrist(start),priorHand=last;
 priorHand.a[12]-=.018f;
 capture(path.carry,priorHand,last,16);
 CHECK(blend(path,out,start,end,{16.f/196,false,0},196,true))
 CHECK(wrist(out).a[12]>.006f)
 capture(path.carry,priorHand,last,101);CHECK(path.carry.interval==0)
 capture(path.carry,priorHand,last,0);CHECK(path.carry.interval==0)
 priorHand=PoseFromQuat(PoseUnit({0,-.07f,0,1}));
 for(int i=12;i<15;i++)priorHand.a[i]=last.a[i];
 capture(path.carry,priorHand,last,16);
 applyCarry(path.carry,last,.08f,196);
 CHECK(PoseFromMatrix(last).y>.025f)
 CHECK(settle(.6f)==0&&settle(.87f)>.99f&&settle(1)==0)
 CHECK(settle(167.f/180)>.3f&&settle(233.f/270)>.95f)
 History history={};Carry filtered={};
 PoseMatrix p0=PoseIdentity(),p1=p0,p2=p0;
 p1.a[12]=.01f;p2.a[12]=.03f;
 record(history,filtered,p0,p1,16);
 record(history,filtered,p1,p2,16);
 CHECK(filtered.shift[0]>.01f&&filtered.shift[0]<.02f)
 record(history,filtered,p2,p1,16);
 CHECK(filtered.shift[0]<-.019f)
 record(history,filtered,p1,p2,101);
 CHECK(!filtered.interval&&!history.recent[0].interval&&!history.recent[1].interval)
 PoseMatrix grip=PoseIdentity();grip.a[13]=-.18f;
 CHECK(support(grip)==1)
 grip.a[13]=-.55f;CHECK(support(grip)==0)
 PoseMatrix bent=PoseFromQuat(PoseUnit({0,0,-.5f,1}));bent.a[13]=.04f;
 for(bool exit:{false,true}){
  GestureEdge e={exit?.7f:.3f,exit,0};
  auto released=finger(bent,bent,e,11,1);
  CHECK(PoseRigid(released)&&released.a[13]==.04f&&released.a[0]>bent.a[0])
  CHECK(finger(bent,bent,e,11,0).a[0]<released.a[0])
  e.phase=exit?1.f:0.f;
  auto held=finger(bent,bent,e,11,1);
  for(int j=0;j<16;j++)CHECK(held.a[j]==bent.a[j])
 }
 CHECK(GestureProgress({.25f,false,1},0)>GestureProgress({.25f,false,0},0))
 CHECK(GestureEdgeAt(180,180,270).phase==1&&GestureEdgeAt(730,180,270).phase==1)
 CHECK(GestureEdgeAt(865,180,270).exiting&&GestureEdgeAt(865,180,270).phase==.5f)
 CHECK(GestureEdgeAt(0,0,0).phase==1)
 std::ofstream("result.txt")<<"PASS";
}
