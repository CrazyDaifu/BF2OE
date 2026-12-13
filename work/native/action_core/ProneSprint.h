#pragma once
#include "ProneSprintPolicy.h"
// The scoped native posture consumer performs
// the final live checks. Raw snapshots and movement axes are never changed.
namespace ProneSprint {
static Gesture gesture={};
struct Attempt {Word active,capture,actor,epoch,actorId,weapon,weaponId,at,pose,request,action;};
static Attempt attempt={};
// Only an OLD held crouch can yield to this rise gesture. Do not relax the
// independent direction/ADS/fire/prone gates or consume the mode step twice.
static bool crouchCanYield(void* actor){
 const ActionCore::Frame& f=ActionCoreFrame;
 if(!actor||actor!=local_actor()||gesture.actor!=(Word)actor||
    gesture.ring!=f.input.ring||gesture.epoch!=f.facts.actorEpoch||
    gesture.weaponEpoch!=f.facts.weaponEpoch||f.input.blocked)return false;
 bool crouch=ActionCore::down(f.input,38);
 if(ActionCore::down(f.input,37)||(crouch&&!(gesture.wasPosture&2u)))return false;
 if(gesture.owns()&&gesture.startPose==1)return true;
 return ActionCore::down(f.input,13)&&!gesture.wasRun&&
  field<u32>(actor,0x230)==1&&field<u32>(actor,0x234)==1;
}
static void input(void* ring,void* packet,void* actor,bool movementConflict){
 using namespace ActionCore;
 const Frame& frame=ActionCoreFrame;const InputSnapshot& s=frame.input;
 if(attempt.capture!=frame.captures)attempt.active=0;
 bool same=s.ring==(Word)ring&&s.packet==(Word)packet&&frame.facts.actor==(Word)actor;
 bool live=same&&ring&&packet&&actor&&actor==local_actor()&&!s.blocked&&
  !field<u32>(ring,0x38)&&LocalInfantryAccess::aliveAndControlled(actor);
 Word pose=live?field<u32>(actor,0x230):~0u,request=live?field<u32>(actor,0x234):~0u;
 bool previouslyOwned=gesture.owns()&&gesture.actor==(Word)actor&&same&&actor==local_actor();
 bool conflict=movementConflict||SlideP1::ownsCrouchGesture()||DiveP0::state.active||
  DiveP0::state.pendingDiveEdge||DiveP0::pendingBindingEdge()||down(s,8)||down(s,9)||
  selecting(s)||s.reloadHeld||
  frame.facts.quickMask||frame.facts.inspectTracked||frame.facts.reloadPlaying||
  frame.facts.deploying||frame.facts.weaponBusy||
  (frame.facts.context&&(field<u32>((void*)frame.facts.context,8)&16)&&
   (frame.facts.zoomed||down(s,31)||(valid(s,31)&&aim_held)))||
  ((frame.facts.known&AmmoKnown)&&frame.facts.ammoState>=2)||
  (frame.facts.context&&playing_message((void*)frame.facts.context,32))||
  (live&&DefaultSideHipConsumers(actor));
 bool permitted=live&&!conflict;
 float forward=valid(s,3)?value(s,3):0.0f,strafe=valid(s,0)?value(s,0):0.0f;
 if((field<u32>(&forward,0)&0x7f800000u)==0x7f800000u)forward=0;
 if((field<u32>(&strafe,0)&0x7f800000u)==0x7f800000u)strafe=0;
 bool moving=(forward>.1f||forward<-.1f||strafe>.1f||strafe<-.1f);
 Facts f={frame.captures,(Word)actor,frame.facts.actorEpoch,(Word)ring,
  packet&&field<float>(packet,13*4)>.5f?1u:0u,pose,request,permitted?1u:0u,moving?1u:0u,
  (down(s,37)?1u:0u)|(down(s,38)?2u:0u),frame.facts.weaponEpoch,down(s,13)?1u:0u};
 bool rise=gesture.step(f);
 // Keep the single mode transform's hold/hybrid/toggle result. Only a real
 // cancellation clears a stale latch; an effective latched release is not one.
 if(packet&&previouslyOwned&&!gesture.owns()){
  reset(&sprint_state,f.physicalRun,s.now,RuntimeConfig.sprintMs);
  ((float*)packet)[13]=0.0f;
 }
 if(!rise&&!(gesture.owns()&&gesture.startPose==1&&down(s,38)))return;
 void* weapon=inspect_weapon(actor);
 if((Word)weapon!=frame.facts.weapon)return;
 attempt.active=1;attempt.capture=frame.captures;attempt.actor=(Word)actor;
 attempt.epoch=frame.facts.actorEpoch;attempt.actorId=field<u32>(actor,0x10);
 attempt.weapon=(Word)weapon;attempt.weaponId=weapon?field<u32>(weapon,0x10):0;attempt.at=s.now;attempt.pose=pose;attempt.request=request;attempt.action=gesture.startPose==2?1u:2u;
}
static Word consume(void* actor,Word nativeProne,Word nativeCrouch){
 if(!attempt.active||!gesture.owns()||attempt.actor!=(Word)actor)return false;
 Attempt r=attempt;attempt.active=0;
 const ActionCore::Frame& f=ActionCoreFrame;
 // Original caller only defines AL/DL; high bits can contain floating status or
 // pointers. Native code reads BYTE stack arguments, not whole-register bools.
 if((nativeProne&255)||(r.action==1&&(nativeCrouch&255))||f.captures!=r.capture||
    f.facts.actorEpoch!=r.epoch||f.facts.actor!=(Word)actor||f.input.blocked||
    clock_ms()-r.at>100u||actor!=local_actor()||!LocalInfantryAccess::aliveAndControlled(actor)||
    field<u32>(actor,0x10)!=r.actorId||DefaultSideHipConsumers(actor))return false;
 void* weapon=inspect_weapon(actor);
 if((Word)weapon!=r.weapon||(weapon&&field<u32>(weapon,0x10)!=r.weaponId))return false;
 if(f.facts.context){
  void* comp=weapon?field<void*>(weapon,0x1a4):0;
  if(!comp||field<void*>(comp,4)!=(void*)f.facts.context)return false;
  void* context=(void*)f.facts.context;
  if(playing_message(context,32)||playing_reload(context))return false;
  if((field<u32>(context,8)&16)&&(f.facts.zoomed||ActionCore::down(f.input,31)||
     (ActionCore::valid(f.input,31)&&aim_held)))return false;
 }
 // Last checks use the live receiver immediately before its ordinary handler.
 // Pose/request changes cancel our intent; the caller's real arguments survive.
 if(field<u32>(actor,0x230)!=r.pose||field<u32>(actor,0x234)!=r.request)return 0;
 return r.action;
}
// This callback sees only the native classifier's BY-VALUE copy. Suppressing
// its run result during rise lets native Player input emit a fresh 0x2A after
// stand; native stamina, collision and weapon gates still decide acceptance.
static void classify(void* actor,void* copy){
 const ActionCore::Frame& f=ActionCoreFrame;
 if(!copy||!gesture.waiting()||gesture.actor!=(Word)actor||actor!=local_actor()||
    gesture.capture!=f.captures||gesture.epoch!=f.facts.actorEpoch||
    gesture.weaponEpoch!=f.facts.weaponEpoch||f.input.blocked||
    !f.input.ring||field<u32>((void*)f.input.ring,0x38)||
    !LocalInfantryAccess::aliveAndControlled(actor)||field<u32>(actor,0x10)!=attempt.actorId)return;
 Word pose=field<u32>(actor,0x230),request=field<u32>(actor,0x234);
 if((pose!=0&&pose!=gesture.startPose)||(request!=0&&request!=gesture.startPose)){
  // A live posture race is a real cancellation too; do not strand a latch
  // after clearing the transaction before the next input() cleanup can see it.
  reset(&sprint_state,ActionCore::down(f.input,13)?1u:0u,f.input.now,RuntimeConfig.sprintMs);
  gesture.phase=gesture.startPose=gesture.suppressed=0;
  ((float*)copy)[12]=((float*)copy)[13]=0.0f;return;
 }
 ((float*)copy)[12]=((float*)copy)[13]=0.0f;
 gesture.suppressed=1;
}
}
