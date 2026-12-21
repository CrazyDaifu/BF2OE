#pragma once
// B420 first-person record layout. Name registration IDs are not slot indices.
// Callers must validate the full profile before reading an individual arm.
namespace FirstPersonRig {
// A verified name conflict can disqualify an otherwise identical parent
// array. This address is comparison-only and is never followed.
static volatile long remappedDefinition=0;
static bool remapped(void* definition){return definition&&(u32)remappedDefinition==(u32)definition;}
constexpr u32 Bones=70, Camera=0, Root=1, Equipment=54;
constexpr u32 Left=2, Right=28, ArmSlots=6, Wrist=ArmSlots-1;
constexpr u32 FullArm=(1u<<ArmSlots)-1, DirectArm=(1u<<Wrist)|7u;
static u32 armMask(void* definition,u32 first){
 if(!definition||(first!=Left&&first!=Right))return 0;
 const u32 parent=field<unsigned short>(definition,(first+Wrist)*36+6);
 // The wrist may attach at the elbow or either forearm helper. Earlier
 // edges still have to form the exact collar/upper arm/elbow chain.
 if(parent<first+2||parent>=first+Wrist)return 0;
 return ((1u<<(parent-first+1))-1u)|(1u<<Wrist);
}
}
