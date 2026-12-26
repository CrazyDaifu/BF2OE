#pragma once
// Only the wrist edge can differ. Callers validate the rest of the hierarchy.
namespace ArmChainPolicy {
static constexpr int Parents[70]={-1,-1,1,2,3,4,5,6,7,8,9,10,7,12,13,14,7,16,17,18,7,20,21,22,7,24,25,26,1,28,29,30,31,32,33,34,35,36,33,38,39,40,33,42,43,44,33,46,47,48,33,50,51,52,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1};
constexpr unsigned Left=2,Right=28,Wrist=5,Full=63,Direct=39;
constexpr unsigned mask(unsigned first,unsigned parent){
 return (first==Left||first==Right)&&parent>=first+2&&parent<first+Wrist
     ? ((1u<<(parent-first+1))-1u)|(1u<<Wrist) : 0;
}
}
