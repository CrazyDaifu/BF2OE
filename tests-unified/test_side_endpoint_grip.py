#!/usr/bin/env python3
"""Exercise the production SIDE pose publication with synthetic native locals on MSVC x86."""

import os
from pathlib import Path
import re
import runpy
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[1]
CORE = ROOT / 'work/native/action_core'


FIXTURE = r'''
#include <cmath>
#include <initializer_list>
#include <cstdio>
#include <cstring>
using u8 = unsigned char;
using u32 = unsigned int;
#include "UniversalRigidPose.h"
#include "BafLocalPose.h"
#include "WeaponFirePoseView.h"
#include "BoltFallbackBlend.h"
#include "GenericHolsterPose.h"
#include "VaultPresentationClock.h"

template<class T> T field(void* p, u32 offset){ T out; std::memcpy(&out, static_cast<u8*>(p)+offset, sizeof(T)); return out; }
#include "FirstPersonRig.h"
#include "GripSpace.h"
#include "AdsActionDepth.h"
template<class T> T engine(u32 address){return reinterpret_cast<T>(address);}
static u8 actorBytes[0x300], skeletonBytes[32], nativePose[70*72];
static u8 definition[70*36];
constexpr u32 HierarchyCaller=0x1ab2;
static void* RootHierarchyReturnAddress=reinterpret_cast<void*>(HierarchyCaller);
static struct { void* skeleton; u32 serial; } display_scope={skeletonBytes, 1};
static struct { bool modelHandoff, mappedBase; float phase; } default_side_pass;
static struct { unsigned blocked, retargeted; } DefaultSideDebug;
struct DefaultSideContract {void* context;bool endpointReference,detachedIdle,genericGrip;float duration,exitDuration;};
static struct {DefaultSideContract contract;void *actor;bool presentationOnly;void* weapon;struct {bool side;float target,phase;} motion;float entryRate;} default_side={{&definition,false},actorBytes,false};
static bool SlideSideDefaultOwns(){return false;}
static bool GenericHolsterDisplayOwns(void*,void*){return false;}
static int detachedSource=0;
static bool DefaultSideUnmappedBase(const DefaultSideContract&,bool& empty){
 empty=detachedSource==2;return detachedSource!=0;
}
static bool SideZoomLodHasDisplayedFullModel(void*){return true;}
static struct { bool hipBone[70], aimBone[70]; PoseMatrix aimPose[70],hipPose[70];u32 gripPolicy;bool incompatible; } default_side_basis;
static struct { bool full,coreOnly; u32 fullSerial; PoseMatrix shown[69]; float blend; PoseArc wrists[2]; } default_side_tail;
static PoseMatrix hips[70], mains[70], default_side_pose_output[69], published[69];
static float phase, mapped, lowering;
static u32 publications;
static bool publishAllowed=true;

static bool DisplayPoseCanEvaluate(){ return true; }
static bool DefaultSideMechanicalPresentation(void*){ return false; }
static bool DefaultSidePresentationAdvance(){ return true; }
static bool DefaultSidePoseActive(){ return true; }
static bool RootSkeletonProfile(void* skeleton){ return skeleton==skeletonBytes; }
static bool GestureOwnsPresentation(){ return false; }
static bool DefaultSideGraphCurrent(){ return true; }
static bool DefaultSideVisualZoomReady(){ return true; }
static bool DefaultSidePassReady(void*,u8*){ return true; }
static bool DefaultSideBasis(){ return true; }
static bool DefaultSideLive(){ return true; }
static bool DefaultSideTailOwns(void*,u8*){ return default_side_tail.full; }
static float DefaultSideMappedWeight(){ return mapped; }
static float DefaultSidePresentationPhase(){ return phase; }
static float DefaultSidePresentationLowering(){ return lowering; }
static bool DefaultSideAssetBone(u32 i,float p,PoseMatrix& out){ if(p!=1&&p!=.5f) return false; out=mains[i]; return true; }
static PoseMatrix DefaultSideHipBone(u32 i){ return hips[i]; }
static u32 RootBytesHash(const u8* bytes,u32 count){ u32 hash=2166136261u; while(count--) hash=(hash^*bytes++)*16777619u; return hash; }
static u32 written=0;
static bool DisplayLocalsPublish(void* skeleton,u8* pose,void* defs,u32 hash,u32 first,u32 count,const PoseMatrix* out){
 if(first!=1||(count!=1&&count!=54&&count!=69))return false;
 for(u32 i=0;i<count;i++)if(!PoseRigid(out[i]))return false;
 if(!publishAllowed||skeleton!=skeletonBytes||pose!=nativePose||defs!=&definition||hash!=RootBytesHash(nativePose,sizeof(nativePose)))return false;
 written=count;std::memcpy(published,out,count*sizeof(PoseMatrix)); ++publications; return true;
}

static int movedBone=-1;
static bool RootReadAssetFrame(void*,u32 bone,u32 frame,PoseMatrix* out){
 *out=PoseIdentity();
 // Both hands follow gun recoil. Optional offhand motion at the quarter
 // frame must not be mistaken for a rigid raised firing stance.
 if(bone==54||bone==2||bone==28)out->a[14]=.01f*frame;
 if(frame==3&&bone==(u32)movedBone)out->a[12]=.04f;
 return true;
}
static PoseMatrix anchor[3];
static bool WeaponFireRead(void*,u32 bone,float,PoseMatrix& out){
 out=anchor[bone==54?2:bone];return true;
}
@@PRODUCTION@@

static PoseMatrix sample(u32 bone,float k){
 const float half=.03f*static_cast<float>(1+bone%5)*k;
 PoseQuat q={0,0,0,std::cos(half)};
 const float sine=std::sin(half);
 if(bone%3==0) q.x=sine;
 else if(bone%3==1) q.y=sine;
 else q.z=sine;
 PoseMatrix m=PoseFromQuat(q);
 m.a[12]=.005f*(1+bone%7)*k;
 m.a[13]=-.013f*(1+bone%4)*k;
 m.a[14]=.018f*(1+bone%6)*k;
 return m;
}

static float maxDelta(const PoseMatrix& a,const PoseMatrix& b){
 float max=0;
 for(u32 i=0;i<16;++i){ const float d=std::fabs(a.a[i]-b.a[i]); if(d>max)max=d; }
 return max;
}

static PoseMatrix gunInCamera(const PoseMatrix* out){ return PoseMul(PoseMul(out[53],out[0]),PoseInv(field<PoseMatrix>(nativePose,0))); }

struct Case { float phase, mapped, lowering, tail; bool preview; };

extern "C" __declspec(dllexport) int __cdecl verify_side_endpoint_grip(){
 void* ptr=skeletonBytes;
 std::memcpy(actorBytes+0x288,&ptr,sizeof(ptr));
 ptr=nativePose; std::memcpy(skeletonBytes+4,&ptr,sizeof(ptr));
 ptr=&definition; std::memcpy(skeletonBytes+8,&ptr,sizeof(ptr));
 definition[7*36+6]=6;definition[33*36+6]=32;
 const Case cases[]={
  {.25f,1.f,.5f,-1,false}, {.25f,.42f,.5f,-1,false}, {.50f,1.f,1.f,-1,false},
  {.75f,1.f,.5f,-1,false}, {.75f,.53f,.5f,-1,false}, {.67f,.36f,.5f,-1,false},
  {.32f,1.f,.31f,-1,true}, {.50f,1.f,1.f,0,false}, {.50f,1.f,1.f,.33f,false},
  {.50f,1.f,1.f,.98f,false}, {.66f,.71f,.7f,.55f,false},
 };
 u32 checks=0;
 {
  const PoseMatrix aim=PoseIdentity(),goal=sample(1,.2f);
  for(int fps:{30,60,144}){
   PoseMatrix previous=aim;
   for(int i=1;i<=3*fps;i++){
    float seconds=float(i)/fps;
    PoseMatrix shown=RootReloadEdge(aim,goal,previous,seconds*1000,1000.f/fps,seconds,3,1,180);
    if(!PoseRigid(shown))return 122;
    if(seconds>=.75f&&seconds<=2.25f&&maxDelta(shown,goal)>0)return 123;
    if(i==3*fps&&maxDelta(shown,aim)>1.e-6f)return 124;
    if(i==1&&!(shown.a[14]>0&&shown.a[14]<goal.a[14]))return 125;
    if(seconds>2.6f&&shown.a[14]>previous.a[14]+1.e-6f)return 126;
    previous=shown;
   }
   checks+=5;
  }
  if(maxDelta(RootReloadEdge(aim,goal,aim,10,0,.01f,3,1,180),aim)>0)return 127;
  if(maxDelta(RootReloadEdge(aim,goal,aim,10,200,.01f,3,1,180),goal)>0)return 128;
  if(maxDelta(RootReloadEdge(aim,goal,aim,50,20,.1f,.2f,2,180),goal)>0)return 129;
  if(maxDelta(RootReloadEdge(aim,goal,aim,50,20,.1f,3,0,180),goal)>0)return 130;
  if(maxDelta(RootReloadEdge(aim,goal,aim,3020,20,3.02f,3,1,180),aim)>1.e-6f)return 131;
  checks+=5;
 }
 {
  // Independent native matrix from B420 6D9180 for this raw sample.
  // Check each boundary separately. A symmetric local round-trip can hide
  // the wrong convention on both sides.
  const PoseMatrix expected={{.66f,.3377639f,.67105556f,0,
   -.01776389f,.9f,-.4355278f,0,-.7510556f,.27552778f,.6f,0,.125f,-.25f,.5f,1}};
  PoseMatrix read;
  const float xyz[]={.125f,-.25f,.5f};
  if(!BafLocalPose::decode({.2f,.4f,-.1f,.8888194417f},xyz,read)||maxDelta(read,expected)>.000001f)return 102;
  static WeaponFirePose::View view={};
  float track[4];BafLocalPose::rotation(expected,track);
  if(!WeaponFirePose::Encode(view,0,track,expected.a+12,14))return 103;
  const float stored[]={.2f,.4f,-.1f,.8888194417f,.125f,-.25f,.5f};
  for(u32 k=0;k<7;k++){
   const float value=(short)view.samples[0][k*2+1]/(k<4?32767.f:16383.f);
   if(view.samples[0][k*2]!=0x0282u||std::fabs(value-stored[k])>.00004f)return 104;
  }
  if(BafLocalPose::decode({0,0,0,0},xyz,read))return 105;
  anchor[0]=anchor[1]=PoseIdentity();anchor[2]=expected;
  if(!SideFirePose::startsAt(nullptr,anchor[0],expected))return 106;
  anchor[2].a[13]+=.01f;
  if(SideFirePose::startsAt(nullptr,anchor[0],expected))return 107;
  anchor[2]=expected;anchor[0].a[12]=anchor[1].a[12]=.1f;
  if(SideFirePose::startsAt(nullptr,PoseIdentity(),expected))return 108;
  // Preserve the stored sign for each dominant axis beyond 120 degrees.
  for(int axis=0;axis<3;axis++){
   float raw[4]={0,0,0,.28f};raw[axis]=.96f;
   if(!BafLocalPose::decode({raw[0],raw[1],raw[2],raw[3]},xyz,read))return 109;
   BafLocalPose::rotation(read,track);
   for(int k=0;k<4;k++)if(std::fabs(track[k]-raw[k])>1.e-6f)return 110;
   checks+=5;
  }
  checks+=13;
 }
 {
  // Only a sustained alternate firing stance should change its baseline.
  PoseMatrix idle=PoseIdentity(),raised=PoseFromQuat(PoseUnit({0,.4f,0,1}));
  raised.a[12]=.18f;
  PoseMatrix kick=raised;kick.a[14]=-.028f;
  if(!SideFirePose::raised(idle,raised,kick))return 90;
  if(SideFirePose::raised(idle,raised,idle))return 91;
  kick.a[12]=-.18f;if(SideFirePose::raised(idle,raised,kick))return 92;
  kick=raised;kick.a[14]=.15f;if(SideFirePose::raised(idle,raised,kick))return 93;
  kick=idle;kick.a[12]=.18f;if(SideFirePose::raised(idle,kick,kick))return 94;
  raised.a[12]=.04f;if(SideFirePose::raised(idle,raised,raised))return 95;
  checks+=6;
  const u32 full=FirstPersonRig::FullArm,direct=FirstPersonRig::DirectArm;
  if(!SideFirePose::fixedGrips(actorBytes,13,full,full))return 96;
  PoseMatrix reference[34];for(auto& m:reference)m=PoseIdentity();
  if(!SideFirePose::fixedGrips(actorBytes,13,full,full,reference))return 119;
  reference[7].a[12]=.29f;
  if(SideFirePose::fixedGrips(actorBytes,13,full,full,reference))return 120;
  u8 clipHeader[80]={};const auto key=GripSpace::layout(clipHeader);
  for(unsigned offset:{0x28u,0x2cu,0x30u,0x34u,0x3cu,0x40u}){
   clipHeader[offset]=1;if(key==GripSpace::layout(clipHeader))return 121;
   clipHeader[offset]=0;
  }
  checks+=8;
  movedBone=7;if(SideFirePose::fixedGrips(actorBytes,13,full,full))return 97;
  movedBone=33;if(SideFirePose::fixedGrips(actorBytes,13,full,direct))return 98;
  movedBone=31;if(!SideFirePose::fixedGrips(actorBytes,13,full,direct))return 99;
  movedBone=-1;if(SideFirePose::fixedGrips(actorBytes,13,0,full))return 100;
  kick=PoseFromQuat(PoseUnit({0,.3f,0,1}));
  if(SideFirePose::gripClose(idle,kick))return 101;
  checks+=6;
 }
 {
  // Synthetic two-link arm. Cross the old 180 mm cut-off and align the
  // requested wrist with the upper arm without losing the palm orientation.
  using namespace vault_test;
  ArmArcs arc={};PoseMatrix prior=PoseIdentity();
  for(int step=-1;step<=80;step++){
   PoseMatrix arm[26]={};
   for(u32 j=0;j<6;j++)arm[j]=PoseIdentity();
   arm[2].a[12]=.24f;arm[4].a[13]=.17f;
   for(u32 j=0;j<6;j++)std::memcpy(nativePose+72*(j+2),&arm[j],64);
   PoseMatrix target=PoseIdentity();target.a[12]=.24f;target.a[13]=.17f-2*(.14f+.001f*step);
   ArmSample sample={0,0,0,.5f,.5f,0};
   PoseMatrix elbow=PoseIdentity();elbow.a[12]=.24f;elbow.a[13]=-.18f;
   if(step<0){
    // An opposing pole exceeds the physical joint guard. No partial solution
    // may leak into the local fallback or the next arc.
    elbow.a[13]=.18f;target.a[13]=.17f-2*.14f;
    if(guideWrist(nativePose,target,PoseIdentity(),elbow,false,sample,.18f,arm,arc))return 83;
    for(u32 j=0;j<6;j++)if(std::memcmp(&arm[j],nativePose+72*(j+2),64))return 84;
    arc={};++checks;continue;
   }
   if(!guideWrist(nativePose,target,PoseIdentity(),elbow,false,sample,.18f,arm,arc))return 81;
   PoseMatrix hand=PoseIdentity();
   for(u32 j=0;j<6;j++)hand=PoseMul(arm[j],hand);
   if(!PoseRigid(hand)||(step&&maxDelta(hand,prior)>.003f)||std::fabs(hand.a[13]-.17f)>.18001f)return 82;
   prior=hand;++checks;
  }
 }
 {
  // Preserve the selected arc when a moving wrist crosses 180 degrees.
  PoseArc arcs[2]={};BoltFallbackLift lift={};
  const PoseMatrix start=PoseIdentity();
  PoseMatrix old=start,shown=start;
  for(int step=0;step<2;step++){
   const float angle=(179.f+2.f*step)*.00872664626f;
   const PoseMatrix end=PoseFromQuat({0,0,std::sin(angle),std::cos(angle)});
   shown=DefaultSideTailBlend(start,end,.5f,7,arcs);
   PoseMatrix bolt;
   if(!BoltFallbackBridge(start,end,.5f,6,lift,bolt)||maxDelta(shown,bolt)>.0001f)return 71;
   if(step&&maxDelta(old,shown)>.02f)return 72;
   if(arcs[1].valid||!arcs[0].valid)return 73;
   if(step&&maxDelta(DefaultSideTailBlend(start,end,.5f,33,arcs),shown)<1.f)return 74;
   old=shown;
  }
  if(maxDelta(DefaultSideTailBlend(start,shown,1,7,arcs),shown)>0)return 75;
  checks+=8;
 }
 {
  using namespace AdsReloadGrip;
  PoseMatrix origin=PoseIdentity(),live=origin;
  float confidence=0,previous=1;
  for(int mm=0;mm<=31;mm++){
   live.a[12]=float(mm)/1000;
   u32 rank=classify(live,origin,&confidence);
   if(rank!=(mm>30?2u:mm>16?1u:0u)||confidence>previous||confidence<0)return 76;
   if((mm<=23&&confidence!=1)||(mm>=30&&confidence>1.e-5f))return 77;
   previous=confidence;checks++;
  }
  live=PoseFromQuat({0,0,std::sin(.17453293f),std::cos(.17453293f)});
  if(classify(live,origin,&confidence)!=1||!(confidence>0&&confidence<1))return 78;
  ++checks;
 }
 {
  u8 normal[48]={},still[48]={},idle[48]={},other[48]={},context[16]={};
  void* refs[]={idle,idle,idle};void* children[]={still};
  auto bind=[](u8* node,u32 offset,void** first,u32 count){
   void** end=first+count;
   std::memcpy(node+offset,&first,4);std::memcpy(node+offset+4,&end,4);
  };
  u32 type=0x941c60;std::memcpy(still,&type,4);
  bind(normal,0x18,children,1);idle[0x2b]=1;
  for(u32 count=1;count<=3;count++){
   bind(still,8,refs,count);
   if(DefaultSideIdleTrigger(normal,context)!=still||DefaultSideSingle(still,context)!=idle)return 40;
   ++checks;
  }
  refs[2]=other;
  if(DefaultSideIdleTrigger(normal,context)||DefaultSideSingle(still,context))return 41;
  refs[2]=idle;idle[0x2b]=0;
  if(DefaultSideSingle(still,context))return 42;
  idle[0x2b]=1;idle[0x29]=1;
  if(DefaultSideSingle(still,context))return 43;
  idle[0x29]=0;type=0x9415c0;std::memcpy(still,&type,4);
  if(DefaultSideSingle(still,context))return 44;
  type=0x941408;std::memcpy(still,&type,4);
  if(DefaultSideSingle(still,context))return 45;
  checks+=5;
 }
 {
  u8 bundle[48]={},clip[4]={},head[8]={},records[3][16]={};
  auto ptr=[](u8* at,void* p){std::memcpy(at,&p,4);};
  ptr(bundle+4,head);bundle[8]=3;
  ptr(head,records[0]);ptr(head+4,records[2]);
  for(int i=0;i<3;i++){
   ptr(records[i],i==2?head:records[i+1]);
   ptr(records[i]+4,i==0?head:records[i-1]);
   ptr(records[i]+12,clip);
  }
  if(DefaultSideRepeatedClip(bundle)!=clip)return 61;
  ptr(records[1]+12,bundle);if(DefaultSideRepeatedClip(bundle))return 62;
  ptr(records[1]+12,clip);records[1][11]=0x3f;
  if(DefaultSideRepeatedClip(bundle))return 63;
  records[1][11]=0;ptr(head+4,records[1]);
  if(DefaultSideRepeatedClip(bundle))return 64;
  checks+=4;
 }
 {
  u8 hip[48]={},aim[48]={};hip[0x2b]=aim[0x2b]=1;
  auto fades=[](u8* b,float in,float out){
   std::memcpy(b+0x20,&in,4);std::memcpy(b+0x24,&out,4);
  };
  float enter=0,exit=0;
  fades(hip,.2f,.1f);fades(aim,.01f,.1f);
  if(!DefaultSideEndpointDurations(hip,aim,enter,exit)||enter!=.1f||exit!=.2f)return 1;
  default_side.contract.endpointReference=true;
  default_side.contract.duration=enter;default_side.contract.exitDuration=exit;
  default_side.motion.phase=.25f;
  if(DefaultSideDuration(.5f)!=enter||DefaultSideDuration(0.f)!=exit)return 6;
  default_side.motion.phase=.75f;
  if(DefaultSideDuration(.5f)!=exit||DefaultSideDuration(1.f)!=enter)return 7;
  default_side.contract.endpointReference=false;
  if(DefaultSideDuration(0.f)!=enter)return 8;
  checks+=3;
  fades(hip,.2f,.2f);fades(aim,.2f,.2f);
  if(!DefaultSideEndpointDurations(hip,aim,enter,exit)||enter!=.2f||exit!=.2f)return 2;
  fades(aim,.3f,.4f);
  if(!DefaultSideEndpointDurations(hip,aim,enter,exit)||enter!=.3f||exit!=.4f)return 3;
  if(!DefaultSideEndpointDurations(hip,aim,enter,exit,0,.2f)||enter!=.3f||exit!=.2f)return 51;
  if(!DefaultSideEndpointDurations(hip,aim,enter,exit,.1f,0)||enter!=.1f||exit!=.4f)return 52;
  if(!DefaultSideEndpointDurations(hip,aim,enter,exit,.1f,.2f)||enter!=.1f||exit!=.2f)return 53;
  if(DefaultSideEndpointDurations(hip,aim,enter,exit,-1,.2f))return 54;
  checks+=4;
  fades(aim,.3f,0.f);
  if(DefaultSideEndpointDurations(hip,aim,enter,exit))return 4;
  fades(aim,.2f,.2f);hip[0x2b]=0;
  if(DefaultSideEndpointDurations(hip,aim,enter,exit))return 5;
  checks+=5;
 }
 for(const Case& c:cases){
  ++display_scope.serial;
  phase=c.phase; mapped=c.mapped; lowering=c.lowering;
  default_side.presentationOnly=c.preview;
  default_side_tail.full=c.tail>=0;
  default_side_tail.blend=c.tail;
  for(u32 i=0;i<70;++i){
   const PoseMatrix raw=sample(i,1.3f+.02f*display_scope.serial);
   std::memcpy(nativePose+i*72,&raw,sizeof(raw));
   default_side_basis.hipPose[i]=hips[i]=sample(i,-.4f);
   mains[i]=sample(i,2.4f);
   default_side_basis.hipBone[i]=default_side_basis.aimBone[i]=true;
   default_side_basis.aimPose[i]=RootArmInterpolate(hips[i],mains[i],phase);
   if(i)default_side_tail.shown[i-1]=sample(i,-1.2f);
  }

  // Use an equivalent sampled transition for the old per-bone trajectory.
  default_side.contract.endpointReference=false;
  if(!DefaultSideRetarget(skeletonBytes,actorBytes,HierarchyCaller))return 10;
  const PoseMatrix expected=gunInCamera(published);
  const PoseMatrix rawRoot=field<PoseMatrix>(nativePose,72);
  const PoseMatrix rawGun=field<PoseMatrix>(nativePose,54*72);
  if(maxDelta(expected,PoseMul(PoseMul(rawGun,rawRoot),PoseInv(field<PoseMatrix>(nativePose,0))))<.01f)return 11;
  if(!std::memcmp(&published[32],nativePose+33*72,sizeof(PoseMatrix)))return 12;
  checks+=3;

  default_side.contract.endpointReference=true;
  default_side_tail.fullSerial=0;
  if(!DefaultSideRetarget(skeletonBytes,actorBytes,HierarchyCaller))return 20;
  if(!PoseRigid(published[0])||maxDelta(expected,gunInCamera(published))>0.00002f)return 21;
  ++checks;
  for(u32 bone=2;bone<70;++bone){
   if(std::memcmp(&published[bone-1],nativePose+bone*72,sizeof(PoseMatrix))){
    std::printf("SIDE changed native child bone %u at phase %.3f\n",bone,phase);
    return 22;
   }
   ++checks;
  }
  if(default_side_tail.fullSerial!=(c.tail>=0?display_scope.serial:0))return 23;
  ++checks;
 }

 // A mismatched clip and a short wrist both keep the native children,
 // even while returning from a previous displayed pose.
 default_side.contract.endpointReference=false;
 default_side_basis.incompatible=true;
 if(!DefaultSideRetarget(skeletonBytes,actorBytes,HierarchyCaller)||written!=1)return 111;
 PoseMatrix mappedRoot=published[0];
 default_side_basis.incompatible=false;definition[7*36+6]=4;
 if(!DefaultSideRetarget(skeletonBytes,actorBytes,HierarchyCaller)||written!=1||
    maxDelta(mappedRoot,published[0])>1.e-6f)return 112;
 definition[7*36+6]=6;
 PoseMatrix small=PoseIdentity(),big=small;
 small.a[12]=.114f;big.a[13]=.29f;
 if(!GripSpace::conflict(small,big)||!GripSpace::conflict(big,small))return 113;
 big.a[13]=-.114f;if(GripSpace::conflict(small,big))return 114;
 checks+=4;
 // Replay the production fallback at entry, mixed and full weight. The
 // camera-relative equipment trajectory must survive limiting writes to Root1.
 {
  auto& c=fallback::bolt_fallback_cache; auto& receipt=fallback::bolt_fallback_receipt;
  u8 weapon[512]={},zoom[64]={};ptr=zoom;std::memcpy(weapon+0x18c,&ptr,sizeof(ptr));
  c.defs=definition;c.weapon=weapon;c.pose=nativePose;receipt.actor=actorBytes;receipt.skeleton=skeletonBytes;
  receipt.hasEntry=1;receipt.entryLast=69;fallback::default_side.weapon=weapon;phase=.5f;
  for(u32 i=0;i<70;i++){
   c.bones[i]=1;c.hip[i]=field<PoseMatrix>(nativePose,i*72);
   c.aim[i]=mains[i]=c.hip[i];
   if(i==1||i==54)c.aim[i]=mains[i]=sample(i,.85f);
   if(i)receipt.entry[i-1]=sample(i,.93f);
  }
  for(int side=0;side<2;side++)for(int j=0;j<=10;j++){
   fallback::default_side.owns=side!=0;
   fallback::shotWeight=.35f;receipt.entryClock.elapsed=receipt.aimClock.elapsed=10.f*j;
   zoom[12]=j<6;receipt.aimTarget=zoom[12]?1.f:0.f;receipt.aimFrom=1-receipt.aimTarget;
   receipt.holdGrip=false;c.rootOnly=false;definition[7*36+6]=6;
   if(!fallback::BoltFallbackApply(skeletonBytes,actorBytes,HierarchyCaller)||written!=69)return 115;
   const PoseMatrix before=gunInCamera(published);
   for(int mode=0;mode<3;mode++){
    receipt.holdGrip=false;c.rootOnly=mode==0;definition[7*36+6]=mode==1?4:6;
    PoseMatrix held=c.hip[7];if(mode==2)c.hip[7].a[12]+=1;
    if(!fallback::BoltFallbackApply(skeletonBytes,actorBytes,HierarchyCaller)||written!=1)return 116;
    c.hip[7]=held;
    if(!receipt.holdGrip)return 118;
    const PoseMatrix gun=PoseMul(field<PoseMatrix>(nativePose,54*72),published[0]);
    if(maxDelta(before,PoseMul(gun,PoseInv(field<PoseMatrix>(nativePose,0))))>.00003f||receipt.entryLast!=69)return 117;
    checks+=2;
   }
  }
 }
 // An untracked helper is not required by a direct wrist. Switching
 // back to the serial chain must invalidate the previous cached decision.
 default_side.contract.endpointReference=false;
 default_side.contract.genericGrip=true;
 default_side_tail.full=false;
 for(u32 k=0;k<70;k++)default_side_basis.hipPose[k]=mains[k]=PoseIdentity();
 default_side_basis.hipPose[2].a[14]=default_side_basis.hipPose[28].a[14]=-.2f;
 default_side_basis.hipBone[31]=false;
 unsigned short left=6,right=30;
 std::memcpy(definition+7*36+6,&left,2);std::memcpy(definition+33*36+6,&right,2);
 if(!DefaultSideGripAvailable(definition))return 24;
 right=32;std::memcpy(definition+33*36+6,&right,2);
 if(DefaultSideGripAvailable(definition))return 25;
 default_side.contract.genericGrip=false;
 default_side_tail.full=true;
 checks+=2;
 // Direct wrists bypass both helpers. A helper with an unrelated transform
 // must not move the target or leak into the six-slot solver output.
 {
  using namespace AdsReloadGrip;
  Entry e={};Sample raw={};raw.mask=e.mask=FirstPersonRig::DirectArm;
  raw.gun=PoseIdentity();
  for(u32 i=0;i<Count;++i){
   raw.arm[i]=PoseIdentity();
   raw.arm[i].a[13]=i==2?.304f:i==5?.29f:i==3||i==4?2.f:.12f;
   e.anchor[i]=raw.arm[i];
  }
  if(!wrist(raw,nullptr,e.wrist)||std::fabs(e.wrist.a[13]-.834f)>.00001f)return 26;
  PoseMatrix out[Count];
  if(!solve(raw,e,1.f,out)||maxDelta(out[3],PoseIdentity())||maxDelta(out[4],PoseIdentity()))return 27;
  raw.arm[5].a[13]=.114f;
  if(wrist(raw,nullptr,e.wrist))return 28;
  checks+=3;
 }
 // An unavailable paired model sample and a rejected transaction cannot publish.
 const u32 previous=publications;
 default_side_tail.fullSerial=0;
 default_side_pass.modelHandoff=true;
 if(DefaultSideRetarget(skeletonBytes,actorBytes,HierarchyCaller)||publications!=previous)return 30;
 default_side_pass.mappedBase=true;
 publishAllowed=false;
 default_side_tail.wrists[0].valid=default_side_tail.wrists[1].valid=0;
 if(DefaultSideRetarget(skeletonBytes,actorBytes,HierarchyCaller)||publications!=previous||default_side_tail.fullSerial||
    default_side_tail.wrists[0].valid||default_side_tail.wrists[1].valid)return 31;
 publishAllowed=true;
 if(!DefaultSideRetarget(skeletonBytes,actorBytes,HierarchyCaller)||publications!=previous+1||default_side_tail.fullSerial!=display_scope.serial)return 32;
 default_side_tail.coreOnly=true;
 if(!DefaultSideRetarget(skeletonBytes,actorBytes,HierarchyCaller)||written!=54)return 55;
 default_side_tail.coreOnly=false;
 if(!DefaultSideRetarget(skeletonBytes,actorBytes,HierarchyCaller)||written!=69)return 56;
 checks+=2;
 // Missing idle, then fire with an invalid auxiliary track and a sticky
 // last frame. Only the rigid path may leave those attachments native.
 default_side_tail.full=false;
 default_side.contract.detachedIdle=true;
 default_side.motion={true,.5f};
 default_side_pass.mappedBase=false;
 default_side_basis.hipBone[31]=true;
 mapped=1;phase=.5f;
 const u32 invalid=0x7fc00000u;
 std::memcpy(nativePose+58*72,&invalid,4);
 if(DefaultSideRetarget(skeletonBytes,actorBytes,HierarchyCaller))return 33;
 detachedSource=1;
 if(!DefaultSideRetarget(skeletonBytes,actorBytes,HierarchyCaller)||written!=54)return 34;
 if(std::memcmp(&published[32],nativePose+33*72,sizeof(PoseMatrix)))return 35;
 detachedSource=2;
 if(!DefaultSideRetarget(skeletonBytes,actorBytes,HierarchyCaller)||written!=54)return 36;
 if(std::memcmp(&published[32],&hips[33],sizeof(PoseMatrix)))return 37;
 std::memcpy(nativePose+54*72,&invalid,4);
 if(DefaultSideRetarget(skeletonBytes,actorBytes,HierarchyCaller))return 38;
 std::printf("SIDE_ENDPOINT_GRIP_CHECKS=%u\n",checks+9);
 return 0;
}
'''


def function(source, name):
    match = re.search(rf'^static \w+\*? {name}\([^()]+\)\{{(?:[^\n]*\}}$|.*?^\}})', source, re.M | re.S)
    if not match:
        raise ValueError(f'Could not locate production function {name}')
    return match[0]


def run(presentation):
    reload_policy = (CORE / 'NativeRootReloadPolicy.h').read_text(encoding='utf-8')
    production = '\n'.join((function(reload_policy, 'RootArmInterpolate'),
                           function(presentation, 'DefaultSideChangeBasis'),
                           function(presentation, 'DefaultSideCheckGrip'),
                           function(presentation, 'DefaultSideGripAvailable'),
                           function(presentation, 'DefaultSideTailBlend'),
                           function(reload_policy, 'RootSmooth'),
                           function(reload_policy, 'RootReloadEdge'),
                           function(presentation, 'DefaultSideRetarget')))
    bolt = (CORE / 'BoltFallbackPresentation.h').read_text(encoding='utf-8')
    production += '\nnamespace fallback {\n' + r"""
struct ActionOwnerSession {u32 dummy;};
namespace PresentationTime {
 struct State {float elapsed;};
 static void Begin(State& c,u32,u32,bool){c.elapsed=0;}
 static float Elapsed(State& c,u32,u32,bool){return c.elapsed;}
}
static struct {bool owns;void* weapon;} default_side;
static float shotWeight;
static bool live=true;
static bool BoltFallbackCacheLive(){return live;}
static bool BoltFallbackContributes(void*,float* w=nullptr){if(w)*w=shotWeight;return live;}
static bool BoltFallbackFresh(){return false;}
static bool DefaultSidePresentationKeepsScope(){return false;}
static bool DefaultSideMechanicalBatchReady(void*,void*){return true;}
static u32 RootReloadBlendMs(){return 100;}
static u32 clock_ms(){return 0;}
static bool DisplaySidePublish(void* s,u8* p,void* d,u32 h,const PoseMatrix* out){
 return DisplayLocalsPublish(s,p,d,h,1,69,out);
}
"""
    production += bolt[bolt.index('struct BoltFallbackCache {'):bolt.index('static void BoltFallbackAbort(')]
    production += function(presentation,'DefaultSideCachedBone')
    production += function(bolt,'BoltFallbackApply') + '\n}\n'
    side = (CORE / 'DefaultSideInput.h').read_text(encoding='utf-8')
    vault = (CORE / 'VaultPresentation.h').read_text(encoding='utf-8')
    production += '\nnamespace vault_test {\n' + function(vault, 'transition') + '\n'
    production += vault[vault.index('struct ArmSample'):vault.index('static ArmSample armSample(')]
    production += vault[vault.index('struct WristPoint'):vault.index('static bool armPose(')] + '\n}\n'
    fire = (CORE / 'DefaultSideFirePose.h').read_text(encoding='utf-8')
    production += '\nnamespace SideFirePose {\n' + function(fire, 'alignment') + '\n' + function(fire, 'raised') + '\n'
    production += function(fire, 'gripClose') + '\n' + function(fire, 'fixedGrips') + '\n'
    production += function(fire, 'sameAnchor') + '\n' + function(fire, 'startsAt') + '\n}\n'
    production += '\n' + function(side, 'DefaultSideRepeatedClip')
    production += '\n' + function(side, 'DefaultSideEndpointDurations')
    production += '\n' + function(side, 'DefaultSideDuration')
    production += '\n' + function((CORE / 'DefaultSideGraph.h').read_text(encoding='utf-8'), 'DefaultSideVector')
    production += '\n' + function((CORE / 'AuthoredAimGraph.h').read_text(encoding='utf-8'), 'AuthoredAimSingleBundle')
    production += '\n' + function(side, 'DefaultSideSingle') + '\n' + function(side, 'DefaultSideIdleTrigger')
    grip = (CORE / 'AdsReloadGrip.h').read_text(encoding='utf-8')
    production += '\n' + grip[grip.index('namespace AdsReloadGrip'):grip.index('struct Session')]
    production += '\n'.join(function(grip, name) for name in ('distance2','classify','wrist','solve')) + '\n}\n'
    sys.path.insert(0, str(ROOT / 'build-tools'))
    compiler = runpy.run_path(str(ROOT / 'build-tools/build.py'))['find_tools']()['cl.exe']
    ps32 = Path(os.environ['WINDIR']) / 'SysWOW64/WindowsPowerShell/v1.0/powershell.exe'
    temp = ROOT / 'temp'
    temp.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='side-endpoint-grip-', dir=temp) as directory:
        folder = Path(directory)
        source = folder / 'fixture.cpp'
        dll = folder / 'fixture.dll'
        source.write_text(FIXTURE.replace('@@PRODUCTION@@', production), encoding='utf-8')
        subprocess.run([compiler, '/nologo', '/LD', '/MT', '/O2', '/utf-8', '/std:c++14',
                        '/I' + str(CORE), str(source), '/link', '/OUT:' + str(dll)],
                       cwd=folder, check=True)
        script = folder / 'run.ps1'
        script.write_text(f'''$ErrorActionPreference = 'Stop'
Add-Type @'
using System.Runtime.InteropServices;
public static class EndpointGrip {{
    [DllImport(@"{dll.as_posix()}", CallingConvention=CallingConvention.Cdecl, ExactSpelling=true)]
    public static extern int verify_side_endpoint_grip();
}}
'@
exit [EndpointGrip]::verify_side_endpoint_grip()
''', encoding='utf-8-sig')
        env = dict(os.environ, TMP=directory, TEMP=directory)
        subprocess.run([str(ps32), '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', str(script)],
                       cwd=folder, env=env, check=True)


if __name__ == '__main__':
    run((CORE / 'DefaultSidePresentation.h').read_text(encoding='utf-8'))
