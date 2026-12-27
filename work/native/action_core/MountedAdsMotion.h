#pragma once
#include "AdsPoseBasis.h"
#include "AdsActionDepth.h"

// The mounted MAIN idle is the stationary reference for its displayed
// model. Four independent clips can justify rebasing moving layers to it.
namespace MountedAdsMotion {
struct Offset {float move,fire;};
static bool axial(const PoseMatrix& idle,const PoseMatrix& other){
 const float x=idle.a[12]-other.a[12],y=idle.a[13]-other.a[13],z=idle.a[14]-other.a[14];
 return z*z>.04f*.04f&&z*z<=.15f*.15f&&x*x+y*y<=.01f*.01f&&PoseBaseline::turn2(idle,other)<.0025f;
}
static Offset choose(const PoseMatrix& idle,const PoseMatrix& end,const PoseMatrix& move,
                     const PoseMatrix& moveEnd,const PoseMatrix& fireEnd,const PoseMatrix& idleEnd){
 using PoseBaseline::agrees;
 if(!axial(idle,move)||!agrees(idle,idleEnd)||!agrees(move,moveEnd)||
    !PoseBaseline::visible(idle)||!PoseBaseline::visible(end)||!PoseBaseline::visible(move)||
    idle.a[14]<=.05f||end.a[14]<=.05f||move.a[14]<=.05f)return {};
 // Movement is a loop, fire can begin at maximum recoil. Its RETURN, not
 // its first sample, corroborates the mounted entry endpoint.
 if(axial(idle,end)&&agrees(end,move)&&agrees(end,moveEnd)&&agrees(end,fireEnd))
  return {idle.a[14]-move.a[14],idle.a[14]-fireEnd.a[14]};
 // A stance deliberately lowered or rotated while walking is not a Z error.
 if(agrees(idle,end)&&agrees(idle,fireEnd))return {idle.a[14]-move.a[14],0};
 return {};
}
struct Layer {
 void *trigger,*bundle,*clip;
 GripSpace::Layout storage;
 bool bind(void* node,bool loop){
  trigger=node;bundle=AuthoredAimSingleBundle(node);
  clip=RootSingleAnimation(bundle);
  if(!clip||!field<u8>(clip,0)||field<int>(clip,0x24)!=-1||
     field<u8>(bundle,0x29)||(field<u8>(bundle,0x2b)!=0)!=loop||
     field<float>(field<void*>(field<void*>(bundle,4),0),8)!=0)return false;
  storage=GripSpace::layout(clip);
  return storage.data&&frames()>=2&&frames()<=10000;
 }
 u32 frames()const{return field<unsigned short>(clip,0x3c);}
 bool sample(u32 frame,PoseMatrix& gun)const{
  PoseMatrix camera;
  return PoseBaseline::sample(clip,frame,camera,gun);
 }
};
enum class Status {Off,Pending,Active};
struct Plan {
 Status status;
 void *factory,*context;
 Layer idle,move,fire;
 Offset offset;
};
static Plan plan={};
static void reset(bool eligible){plan.status=eligible?Status::Pending:Status::Off;}

// Only direct children or the selected pose leaf. Ambiguous, random,
// multi-record and detached resources keep their native playback.
static bool bind(Plan& p,void* context,void* expectedIdle,const PoseMatrix& idle){
 void* root=NativeAimRoot(context);
 void* branch=NativeAimMountedBranch(root,true);
 if(!branch||field<void*>(branch,0)!=engine<void*>(0x941c60))return false;
 void* idleNode=DefaultSideIdleTrigger(branch,context);
 void* leaf=nullptr;
 if(!idleNode||DefaultSideSingle(idleNode,context,&leaf)!=expectedIdle||!leaf||
    !p.idle.bind(leaf,true))return false;
 u32 begin,count;
 if(!DefaultSideVector(branch,0x18,begin,count))return false;
 void *move=nullptr,*fire=nullptr;
 for(u32 i=0;i<count;i++){
  void* node=WeaponNativeFirePoseLeaf(((void**)begin)[i],field<u32>(context,4));
  if(!node)return false;
  const auto type=field<void*>(node,0);
  if(type==engine<void*>(0x941468)){if(move)return false;move=node;}
  if(type==engine<void*>(0x941408)&&field<u32>(node,0x30)==1){if(fire)return false;fire=node;}
 }
 Layer entry;
 if(!move||!fire||field<u32>(move,0x18)!=field<u32>(move,0x1c)||
    field<u32>(fire,0x18)!=field<u32>(fire,0x1c)||!p.move.bind(move,true))return false;
 PoseMatrix travel,finish,fireEnd,end,idleEnd;
 if(!p.move.sample(0,travel)||!axial(idle,travel))return false;
 if(!entry.bind(root,false)||!p.fire.bind(fire,false))return false;
 const Layer* layers[]={&p.idle,&entry,&p.move,&p.fire};
 for(u32 i=0;i<4;i++)for(u32 j=0;j<i;j++)
  if(layers[i]->clip==layers[j]->clip||layers[i]->storage.data==layers[j]->storage.data)return false;
 if(!p.move.sample(p.move.frames()-1,finish)||!p.fire.sample(p.fire.frames()-1,fireEnd)||
    !entry.sample(entry.frames()-1,end)||!p.idle.sample(p.idle.frames()-1,idleEnd))return false;
 p.offset=choose(idle,end,travel,finish,fireEnd,idleEnd);
 if(!p.offset.move)return false;
 // A departing shot must actually return to this group. Treat large
 // one-way travel as a separate action rather than a recoil offset.
 if(p.offset.fire){
  PoseMatrix shot;
  if(!p.fire.sample(0,shot)||PoseBaseline::separation2(shot,fireEnd)>.04f*.04f)return false;
 }
 // Only outliers pay for the interior samples. Do not re-read the
 // same quantized frame of a short loop.
 u32 prior=0;
 for(u32 i=1;i<=3;i++){
  const u32 frame=(p.move.frames()-1)*i/4;
  if(frame==prior)continue;
  prior=frame;
  PoseMatrix step;
  if(!p.move.sample(frame,step)||
     !(step.a[14]-travel.a[14]>=-.01f&&step.a[14]-travel.a[14]<=.01f))return false;
 }
 p.context=context;p.factory=field<void*>(context,0x48);return p.factory!=nullptr;
}
static float contribution(const Plan& p,void* ctx){
 if(p.context!=ctx||p.factory!=field<void*>(ctx,0x48))return 0;
 const auto list=PlaybackInstanceList::Read(ctx);
 if(!list.head||list.count<2||list.count>3)return 0;
 void* node=field<void*>(list.head,0);
 const Layer* layers[]={&p.idle,&p.move,&p.fire};
 float weights[3]={};u32 priority[3]={},seen=0;
 for(u32 i=0;i<list.count;i++){
  if(!node||node==list.head)return 0;
  void* member=field<void*>(node,8);node=field<void*>(node,0);
  if(!member||field<u8>(member,0x37))return 0;
  void* b=field<void*>(member,8);void* tr=field<void*>(member,12);
  u32 j=0;while(j<3&&(layers[j]->bundle!=b||layers[j]->trigger!=tr))++j;
  if(j==3||(seen&(1u<<j)))return 0;
  const Layer& l=*layers[j];
  if(RootSingleAnimation(b)!=l.clip||!(GripSpace::layout(l.clip)==l.storage))return 0;
  weights[j]=AdsActionDepth::weight(member);
  if(weights[j]<0)return 0;
  priority[j]=field<u32>(member,0x3c);seen|=1u<<j;
 }
 if(node!=list.head||!(weights[0]>0))return 0;
 if((weights[1]>0&&priority[1]<=priority[0])||
    (weights[2]>0&&(priority[2]<=priority[0]||(weights[1]>0&&priority[2]<=priority[1]))))return 0;
 // A shot covers the movement beneath it. Do not add the shared bias twice.
 return p.offset.move*weights[1]*(1-weights[2])+p.offset.fire*weights[2];
}
static float correction(Plan& p,void* ctx,void* idleBundle,const PoseMatrix& idle,float liveZ){
 if(p.status==Status::Off||field<u32>(ctx,0x64)<2)return 0;
 if(p.status==Status::Pending){
  p.status=Status::Off;
  if(!bind(p,ctx,idleBundle,idle))return 0;
  p.status=Status::Active;
 }
 if(idleBundle!=p.idle.bundle)return 0;
 const float dz=contribution(p,ctx);
 // Fade out when the native mixer disagrees with the predicted weights.
 // Never learn from this transient pose or clamp actual recoil to the idle.
 const float error=liveZ+dz-idle.a[14],a=error<0?-error:error;
 if(a<=.02f)return dz;
 if(!(a<.04f))return 0;
 const float u=(.04f-a)*50.f;
 return dz*u*u*(3-2*u);
}
}
