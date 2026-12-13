#pragma once
#include <cstdint>

// Bounded current-traversal facts, no placement authority.
// A candidate rectangle is not evidence of non-transparent pixels or a draw.
namespace widepicturediag {
struct Event {
 uint32_t root=0,geometryNode=0,witnessNode=0,snapshots=0,leaves=0;
 uint32_t reject=0,rejectStage=0,rejectNode=0,rejectVptr=0,rejectDraw=0,rejectAddress=0,rejectExpected=0,rejectObserved=0;bool rejectReadable=false;
 bool layoutValid=false;uint32_t layoutReason=0;
 int side=0;bool closure=false,contextChecked=false,contextClear=false,sceneViewportAccepted=false;
 bool veto=false,authoredCornerVeto=false,blocked=false,owner=false;float actualShift=0;
};
struct Gate {
 enum { Lanes=2,KeysPerLane=16,LinesPerLane=32 };
 struct Key {uint32_t root=0,geometryNode=0,witnessNode=0,snapshots=0,leaves=0,bits=0,reject=0,rejectNode=0,rejectAddress=0,layoutReason=0;};
 Key keys[Lanes][KeysPerLane]{};unsigned lines[Lanes]{};
 static uint32_t bits(const Event& e)noexcept{return (e.closure?1u:0u)|(e.contextChecked?2u:0u)|
  (e.contextClear?4u:0u)|(e.sceneViewportAccepted?8u:0u)|(e.veto?16u:0u)|
  (e.blocked?32u:0u)|(e.owner?64u:0u)|(e.actualShift!=0?128u:0u)|(e.layoutValid?256u:0u)|
  (e.authoredCornerVeto?512u:0u);}
 bool pending(const Event& e,bool armed,bool alive,bool passive)const noexcept {
  if(!armed||!alive||!passive||!e.root||(!e.geometryNode&&!e.reject&&!e.authoredCornerVeto)||(e.side!=-1&&e.side!=1))return false;
  const unsigned lane=e.side>0?1:0;if(lines[lane]>=LinesPerLane)return false;
  for(unsigned i=0;i<KeysPerLane;++i){const auto& k=keys[lane][i];
   if(!k.root)return true;
   if(k.root==e.root&&k.geometryNode==e.geometryNode)return k.witnessNode!=e.witnessNode||k.snapshots!=e.snapshots||k.leaves!=e.leaves||k.bits!=bits(e)||k.reject!=e.reject||k.rejectNode!=e.rejectNode||k.rejectAddress!=e.rejectAddress||k.layoutReason!=e.layoutReason;
  }
  return false;
 }
 bool take(const Event& e,bool armed,bool alive,bool passive)noexcept {
  if(!pending(e,armed,alive,passive))return false;const unsigned lane=e.side>0?1:0;
  for(unsigned i=0;i<KeysPerLane;++i){auto& k=keys[lane][i];if(!k.root||(k.root==e.root&&k.geometryNode==e.geometryNode)){
   k={e.root,e.geometryNode,e.witnessNode,e.snapshots,e.leaves,bits(e),e.reject,e.rejectNode,e.rejectAddress,e.layoutReason};++lines[lane];return true;}}
  return false;
 }
};
}
