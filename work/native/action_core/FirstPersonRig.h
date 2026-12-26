#pragma once
#include "ArmChainPolicy.h"
// B420 first-person record layout. Name registration IDs are not slot indices.
// Callers must validate the full profile before reading an individual arm.
namespace FirstPersonRig {
constexpr u32 Bones=70, Camera=0, Root=1, Equipment=54;
constexpr u32 Left=ArmChainPolicy::Left, Right=ArmChainPolicy::Right, Wrist=ArmChainPolicy::Wrist, ArmSlots=Wrist+1;
constexpr u32 FullArm=ArmChainPolicy::Full, DirectArm=ArmChainPolicy::Direct;
static u32 armMask(void* definition,u32 first){
 if(!definition||(first!=Left&&first!=Right))return 0;
 const u32 parent=field<unsigned short>(definition,(first+Wrist)*36+6);
 // The wrist may attach at the elbow or either forearm helper. Earlier
 // edges still have to form the exact collar/upper arm/elbow chain.
 return ArmChainPolicy::mask(first,parent);
}

enum class FixedShape { Invalid, Standard, ShortWrist };

// The parent graph and record layout establish structure. Resolving the
// registered names is a separate check on the current local rig.
static FixedShape fixedShape(void* skeleton){
 if(!skeleton||field<u32>(skeleton,0x14)!=Bones)return FixedShape::Invalid;
 auto* definition=field<u8*>(skeleton,8);
 auto* locals=field<u8*>(skeleton,4);
 if(!definition||!locals)return FixedShape::Invalid;
 FixedShape shape=FixedShape::Standard;
 u32 names[128]={};
 for(u32 bone=0;bone<Bones;++bone){
  if(field<short>(definition,bone*36+6)!=ArmChainPolicy::Parents[bone]){
   if(bone<Wrist||!armMask(definition,bone-Wrist))return FixedShape::Invalid;
   shape=FixedShape::ShortWrist;
  }
  if(field<u32>(definition,bone*36)!=bone||field<void*>(locals,bone*72+64)||
     field<u8>(locals,bone*72+68)!=255||field<u8>(locals,bone*72+69)!=1)return FixedShape::Invalid;
  const u32 id=field<unsigned short>(definition,bone*36+4),value=id+1;
  u32 slot=(id*2654435761u)>>25;
  while(names[slot]){
   if(names[slot]==value)return FixedShape::Invalid;
   slot=(slot+1)&127;
  }
  names[slot]=value;
 }
 return shape;
}
}
