#pragma once
// Resource graph facts, not weapon names or a second input dispatcher.
#include "DefaultSideTypes.h"
#include "BoltShiftGraph.h"
#include "SideMovementVisualPolicy.h"
static bool DefaultSideVector(void* node,u32 offset,u32& begin,u32& count){
 begin=field<u32>(node,offset);u32 end=field<u32>(node,offset+4);
 if(end<begin||((begin|end)&3)||(!begin&&end))return false;
 count=(end-begin)/4;return count<=32;
}
static bool WeaponNativeFireSeparate(void* root){
 void* pending[16]={root};u32 count=1,seen=0;
 while(count){
  if(seen++==32)return false;
  void* node=pending[--count];if(!node)return false;
  void* type=field<void*>(node,0);
  if(type==engine<void*>(0x941408)){
   const u32 mask=field<u32>(node,0x30);
   if(mask&1)return false;
   if(mask)continue; // An unrelated message owns its own subtree.
  }
  u32 begin,childCount;
  if(!DefaultSideVector(node,0x18,begin,childCount)||count+childCount>16)return false;
  for(u32 i=0;i<childCount;i++)pending[count++]=((void**)begin)[i];
 }
 return true;
}
static void* WeaponNativeFirePoseLeaf(void* node,u32 pose){
 for(u32 depth=0;node&&depth<4;++depth){
  if(field<void*>(node,0)!=engine<void*>(0x941570))return node;
  u32 children,count;
  if(!DefaultSideVector(node,0x18,children,count)||!count)return 0;
  node=((void**)children)[pose<count?pose:count-1];
 }
 return 0;
}
// Resolve the mounted pose before identifying a unique fire message. The
// selected MessageTrigger retains its entire native playback subtree.
static void* WeaponNativeFireMessage(void* stance,void* context){
 if(!context)return 0;
 const u32 pose=field<u32>(context,4);
 stance=WeaponNativeFirePoseLeaf(stance,pose);
 if(!stance)return 0;
 void* type=field<void*>(stance,0);
 if(type==engine<void*>(0x941408))return field<u32>(stance,0x30)==1?stance:0;
 if(type!=engine<void*>(0x941c60))return 0;
 u32 children,count;
 if(!DefaultSideVector(stance,0x18,children,count)||!count)return 0;
 void* message=0;
 for(u32 i=0;i<count;i++){
  void* child=WeaponNativeFirePoseLeaf(((void**)children)[i],pose);
  if(!child)return 0;
  if(field<void*>(child,0)==engine<void*>(0x941408)&&field<u32>(child,0x30)==1){
   if(message)return 0;message=child;
  }else if(!WeaponNativeFireSeparate(child))return 0;
 }
 return message;
}
static void* WeaponNativeSingleFireBundle(void* message){
 u32 bundles,bundleCount,children,childCount;
 if(!message||!DefaultSideVector(message,8,bundles,bundleCount)||bundleCount!=1||
    !DefaultSideVector(message,0x18,children,childCount)||childCount)return 0;
 return *(void**)bundles;
}
static bool WeaponNativeFireOwns(void* message,void* trigger,void* bundle){
 if(!message||!trigger||!bundle)return false;
 void* todo[32]={message};u32 pending=1,visited=0;
 while(pending&&visited++<64){
  void* node=todo[--pending];if(!node)return false;
  u32 begin,count;
  if(node==trigger){
   if(!DefaultSideVector(node,8,begin,count))return false;
   for(u32 i=0;i<count;i++)if(((void**)begin)[i]==bundle)return true;
   return false;
  }
  if(!DefaultSideVector(node,0x18,begin,count)||pending+count>32)return false;
  for(u32 i=0;i<count;i++)todo[pending++]=((void**)begin)[i];
 }
 return false;
}
__declspec(noinline) static bool DefaultSideCollect(void* start,void* base,u32 pose,DefaultSideGraphRef* refs,u32& count,void** nodes,u32& nodeCount){
 struct Work{void* node;u32 role;bool poseSelected;};Work todo[64];u32 pending=1;todo[0]={start,0,false};count=0;nodeCount=0;
 while(pending){
  Work w=todo[--pending];if(!w.node)return false;bool seen=false;
  for(u32 i=0;i<nodeCount;i++)if(nodes[i]==w.node)seen=true;if(seen)continue;
  if(nodeCount==64)return false;nodes[nodeCount++]=w.node;
  void* vt=field<void*>(w.node,0);
  bool message=vt==engine<void*>(0x941408)||vt==engine<void*>(0x941610);
  if(!message&&vt!=engine<void*>(0x941c60)&&vt!=engine<void*>(0x941cb0)&&vt!=engine<void*>(0x9415c0)&&vt!=engine<void*>(0x941468)&&vt!=engine<void*>(0x941570))return false;
  if(message){if(field<u32>(w.node,0x30)!=1)continue;w.role=SideFire;}
  if(vt==engine<void*>(0x941468))w.role=SideMove;
  if(w.node==base)w.role=SideBase;
  u32 b,n;if(!DefaultSideVector(w.node,8,b,n))return false;
  for(u32 i=0;i<n;i++)if(w.role){
   void* bundle=((void**)b)[i];if(!bundle||count==32)return false;
   bool duplicate=false;
   for(u32 k=0;k<count;k++)if(refs[k].bundle==bundle){
    if(refs[k].role!=w.role)return false;
    if(w.poseSelected&&!refs[k].poseSelected)refs[k]={bundle,w.node,w.role,true};
    duplicate=true;
   }
   if(!duplicate)refs[count++]={bundle,w.node,w.role,w.poseSelected};
  }
  if(!DefaultSideVector(w.node,0x18,b,n))return false;
  if(vt==engine<void*>(0x941570)&&n){
   // B420 PoseTrigger::accept clamps to its final child.
   todo[pending++]={((void**)b)[pose<n?pose:n-1],w.role,true};
  }else{
   if(pending+n>64)return false;
   for(u32 i=n;i;i--)todo[pending++]={((void**)b)[i-1],w.role,w.poseSelected};
  }
 }
 return true;
}
static bool DefaultSideAddPair(DefaultSideContract& c,void* source,void* target,u32 role){
 if(!source||!target||c.pairCount==32)return false;
 for(u32 i=0;i<c.pairCount;i++)if(c.pairs[i].source==source)return c.pairs[i].target==target&&c.pairs[i].role==role;
 c.pairs[c.pairCount++]={source,target,role};return true;
}
__declspec(noinline) static bool DefaultSideBuildGraph(DefaultSideContract& c,void* normal,void* zoom,void* hipStill){
 DefaultSideGraphRef hip[32],ads[32];void* nodes[64];u32 hn=0,an=0,nn=0;
 if(!DefaultSideCollect(normal,hipStill,c.pose,hip,hn,nodes,nn))return false;
 c.nodeCount=0;for(u32 i=0;i<nn;i++)c.nodes[c.nodeCount++]=nodes[i];
 if(!DefaultSideCollect(zoom,c.still,c.pose,ads,an,nodes,nn))return false;
 // An authored MovementTrigger can legitimately accept no pose bundle (for
 // example a missing addBundle name is ignored by B420). An explicitly empty
 // leaf has no animation contribution to map. Do not invent a HIP movement
 // pair or treat an absent/unknown/nonempty branch as this narrow no-op case.
 bool emptyMove=false;
 for(u32 i=0;i<nn;i++)if(field<void*>(nodes[i],0)==engine<void*>(0x941468)){
  u32 begin=0,count=0,children=0,childCount=0;
  if(!DefaultSideVector(nodes[i],8,begin,count)||!DefaultSideVector(nodes[i],0x18,children,childCount))return false;
  if(!count&&!childCount)emptyMove=true;
 }
 for(u32 i=0;i<nn;i++){bool seen=false;for(u32 j=0;j<c.nodeCount;j++)if(c.nodes[j]==nodes[i])seen=true;if(!seen){if(c.nodeCount==96)return false;c.nodes[c.nodeCount++]=nodes[i];}}
 c.hipFire=WeaponNativeFireMessage(normal,c.context);c.adsFire=WeaponNativeFireMessage(zoom,c.context);
 c.pairCount=0;
 if(c.transition){if(!DefaultSideAddPair(c,c.transition,c.hipIdle,SideBase))return false;}
 else if(!c.endpointReference)return false;
 bool hipFire=false,adsFire=false,poseMove=false;u32 move=0;float visualScale=0;bool visualValid=true;
 for(u32 i=0;i<hn;i++){
  if(hip[i].role==SideFire)hipFire=true;
  if(hip[i].role==SideMove&&hip[i].poseSelected)poseMove=true;
 }
 c.movementVisualScale=1.0f;
 for(u32 i=0;i<an;i++){
  // SIDE reuses the HIP fire message, so the actual accepted native fire
  // instances enter the pose queue directly. If a graph has no proven route,
  // keep the actual ADS instance instead of mapping it to a guessed candidate.
  if(ads[i].role==SideFire){adsFire=true;continue;}
  void* target=0;void* targetTrigger=0;u32 ordinal=0,total=0;
  for(u32 j=0;j<i;j++)if(ads[j].role==ads[i].role)++ordinal;
  // A pose-selected walk/run leaf is a stronger counterpart than a direct
  // sibling such as sprint. Graphs without a pose selector keep their order.
  auto counterpart=[&](u32 index){
   return hip[index].role==ads[i].role&&(ads[i].role!=SideMove||!poseMove||hip[index].poseSelected);
  };
  for(u32 j=0;j<hn;j++)if(counterpart(j))++total;
  if(!total&&ads[i].role!=SideBase)return false;
  // A multi-direction ADS movement bundle can use the ordinary HIP run
  // bundle; native directional indices are retained only for matching shapes.
  u32 chosen=total?ordinal%total:0,at=0;
  for(u32 j=0;j<hn;j++)if(counterpart(j)&&at++==chosen){target=hip[j].bundle;targetTrigger=hip[j].trigger;break;}
  if(ads[i].role==SideBase)target=c.hipIdle; // resolved current PoseTrigger leaf
  if(!target)return false;
  u32 targetCount=field<u32>(target,8),sourceCount=field<u32>(ads[i].bundle,8);
  const bool directional=ads[i].role==SideMove&&SideMovementVisualPolicy::SingleToDirectional(sourceCount,targetCount)&&
   field<void*>(ads[i].trigger,0)==engine<void*>(0x941468)&&targetTrigger&&
   field<void*>(targetTrigger,0)==engine<void*>(0x941468)&&
   field<u8>(ads[i].bundle,0x2b)&&field<u8>(target,0x2b);
  if(!sourceCount||sourceCount>16||!targetCount||targetCount>16||
   (targetCount!=1&&targetCount!=sourceCount&&!directional))return false;
  if(!DefaultSideAddPair(c,ads[i].bundle,target,ads[i].role))return false;
  if(ads[i].role==SideMove){
   ++move;
   // 7FF552/7FF555: MovementTrigger rate = context speed / descriptor+8.
   // Sampling maps source time/source duration to the HIP bundle duration.
   // Restore HIP cycle frequency using the authored descriptors, not gear 2/3.
   void* st=ads[i].trigger;void* tt=targetTrigger;
   void* sd=st&&field<void*>(st,0)==engine<void*>(0x941468)?field<void*>(st,0x30):0;
   void* td=tt&&field<void*>(tt,0)==engine<void*>(0x941468)?field<void*>(tt,0x30):0;
   float scale=SideMovementVisualPolicy::Scale(sd?field<float>(sd,8):0,
    td?field<float>(td,8):0,field<float>(ads[i].bundle,0x1c),field<float>(target,0x1c));
   if(!(scale>0)|| (visualScale>0&&!SideMovementVisualPolicy::Compatible(visualScale,scale)))visualValid=false;
   else if(!visualScale)visualScale=scale;
  }
 }
 if(visualValid&&visualScale>0)c.movementVisualScale=visualScale;
 // Add optional shift only after mandatory pairs. A full/ambiguous graph
 // retains ordinary SIDE support but cannot opt into retained shift.
 void *ht=0,*hb=0,*at=0,*ab=0;
 if(c.pairCount<32&&BoltShiftBranch(normal,ht,hb)&&BoltShiftBranch(zoom,at,ab)&&
    field<u32>(hb,8)==field<u32>(ab,8))
  DefaultSideAddPair(c,ab,hb,SideShift);
 return hipFire&&adsFire&&(move||emptyMove);
}
static const DefaultSidePair* DefaultSidePairFor(const DefaultSideContract& c,void* bundle){
 for(u32 i=0;i<c.pairCount;i++)if(c.pairs[i].source==bundle)return &c.pairs[i];return 0;
}
