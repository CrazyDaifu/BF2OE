#pragma once
#include "PoseSafety.h"
#include "AdsArmVisibility.h"
// A hidden mesh can move in any direction independently of the sight.
#include "AdsPoseBasis.h"
namespace ParkedAds {
constexpr u32 Last=58;
static bool aligned(const PoseMatrix& a,const PoseMatrix& b){
 return PoseBaseline::turn2(a,b)<.0025f;
}
// This decision lives in the existing weapon/pose caches. The vote mask
// identifies only the equipment locals allowed to join a matching idle.
struct Decision {u32 last,mask;bool matched,rejectLift;};
static u32 votes(u32 v){
 v=(v&5u)+((v>>1)&5u);return (v&3u)+(v>>2);
}
using PoseBaseline::visible;
// Four or fewer tracks allow at most one dissenter. Reject ties instead
// of trusting whichever attachment happens to occupy the first slot.
static bool coherent(const PoseMatrix* part,u32 set){
 for(u32 i=1;i<4;i++)if(set&(1u<<i))
  for(u32 j=0;j<i;j++)if((set&(1u<<j))&&PoseBaseline::separation2(part[i],part[j])>.0001f)return false;
 return true;
}
static u32 consensus(const PoseMatrix* part,u32 set,u32 required){
 const u32 n=votes(set);
 if(n<required)return 0;
 if(coherent(part,set))return set;
 if(n==required)return 0;
 u32 found=0;
 for(u32 bit=1;bit<=8;bit<<=1)if((set&bit)&&coherent(part,set^bit)){
  if(found)return 0;
  found=set^bit;
 }
 return found;
}
// A scope glass can be rotated independently of its carrier. It does not
// vote for the cluster. Keep its own idle angle only when it is co-located
// with every voter and its local remains stable at the middle and end.
static u32 idleMask(void* idle,const PoseMatrix& base,const PoseMatrix* part,u32 mask,u32 count){
 const u32 all=(1u<<count)-1;
 if(mask==all||!coherent(part,all))return mask;
 const u32 n=field<unsigned short>(idle,0x3c);
 if(!n||n>10000)return mask;
 u32 i=0;while(i<count&&(mask&(1u<<i)))++i;
 if(i==count)return mask;
 const u32 frames[]={n/2,n-1};
 for(u32 frame:frames){
  if(!frame)break;
  PoseMatrix local;
  if(!RootReadAssetFrame(idle,55+i,frame,&local))return mask;
  const PoseMatrix check=PoseMul(local,base);
  if(!PoseRigid(check)||!aligned(part[i],check)||PoseBaseline::separation2(part[i],check)>.0001f)return mask;
  if(frame==n-1)break;
 }
 return all;
}
template<class Resolve>
static Decision decide(void* idle,const PoseMatrix& gun,const PoseMatrix& base,
                       bool fixed,u32 slot,Resolve resolve){
 Decision result={};
 if(!idle||!PoseRigid(gun)||!PoseRigid(base))return result;
 constexpr float gapMin=.30f;
 constexpr float closePart=gapMin*(2.f/3.f);
 const bool high=gun.a[13]>.65f;
 const bool eligible=fixed&&slot==54;
 if(!eligible&&!high)return result;
 PoseMatrix part[4];
 u32 count=0;
 if(eligible){
  for(u32 i=0;i<4;i++){
   PoseMatrix local;
   if(!RootReadAssetFrame(idle,55+i,0,&local)){
    if(!high&&i<2)return result;
    continue;
   }
   if(count!=i){count=0;break;} // a hole never expands a contiguous borrow
   part[i]=PoseMul(local,base);
   if(!PoseRigid(part[i])){count=0;break;}
   ++count;
   // Triangle inequality: a supporter within gap/4 of the endpoint
   // must be at least .75*gap from the gun. Two nearer parts already
   // preclude a majority. Leave margin for pose quantization.
   if(!high&&i==1&&PoseBaseline::separation2(gun,part[0])<closePart*closePart&&
      PoseBaseline::separation2(gun,part[1])<closePart*closePart)return result;
  }
 }
 if(!high&&count<2)return result;
 void* transition=resolve();
 const u32 n=transition?field<unsigned short>(transition,0x3c):0;
 PoseMatrix camera,end;
 const bool sampled=n>=2&&n<=10000&&PoseBaseline::sample(transition,n-1,camera,end,slot);
 const float gap=sampled?PoseBaseline::separation2(gun,end):0;
 const bool ready=sampled&&gap>=gapMin*gapMin&&aligned(gun,end)&&visible(end);
 result.rejectLift=ready&&PoseSafety::lifted(gun.a[13],end.a[13]);
 if(count<2||(!ready&&!high))return result;
 u32 nearMask=0,opposite=0,alignedMask=0;
 for(u32 i=0;i<count;i++){
  if(!aligned(gun,part[i]))continue;
  alignedMask|=1u<<i;
  if(!ready)continue;
  const float d=PoseBaseline::separation2(part[i],end);
  // Sparse groups still need exact endpoint corroboration.
  if(d<=(count==4?gap*.0625f:.0001f))nearMask|=1u<<i;
  if(d>.49f&&gap>.49f&&end.a[14]>0){
   float dot=0;
   for(u32 j=12;j<15;j++)dot+=(gun.a[j]-end.a[j])*(part[i].a[j]-end.a[j]);
   if(dot<0&&dot*dot>.81f*gap*d)opposite|=1u<<i;
  }
 }
 u32 mask=consensus(part,nearMask,count/2+1);
 if(!mask)mask=consensus(part,opposite,3);
 if(mask)return {54+count,idleMask(idle,base,part,mask,count),true,false};
 // Preserve the original four-part proof even without a usable transition.
 if(!sampled&&high&&alignedMask==15&&visible(part[0])&&PoseSafety::lifted(gun.a[13],part[0].a[13])){
  const float dx=part[0].a[12]-gun.a[12],dz=part[0].a[14]-gun.a[14];
  if(dx*dx+dz*dz<.01f&&consensus(part,15,4))return {Last,15,false,false};
 }
 return result;
}
static Decision assess(void* idle,const PoseMatrix& gun,const PoseMatrix& base,void* transition,
                       bool fixed,u32 slot){
 return decide(idle,gun,base,fixed,slot,[transition](){return transition;});
}
}
