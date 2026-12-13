#pragma once
// B420 5A5EC9 is only the standing non-sprint gait selector. Keep the
// firearm zoom/deviation getter and the independent sprint guard unchanged.
struct SideGaitLease {ActionOwnerSession owner;void *actor,*weapon;u32 active;};
static SideGaitLease side_gait={0};
struct SideGaitData {volatile u32 sequence;u32 samples,clock,actor,weapon,beforeGear,afterGear,stance,side,walkingSeen,walkingNative,walkingChosen;};
extern "C" SideGaitData SideMovementGaitDebug={0};static u32 side_gait_walk_seen,side_gait_walk_native,side_gait_walk_chosen;
static void SideMovementSelectAndRecord(void* a,void* w,bool side){
 ++SideMovementGaitDebug.sequence;++SideMovementGaitDebug.samples;SideMovementGaitDebug.clock=clock_ms();SideMovementGaitDebug.actor=(u32)a;SideMovementGaitDebug.weapon=(u32)w;SideMovementGaitDebug.beforeGear=field<u32>(a,0x2d8);SideMovementGaitDebug.stance=field<u32>(a,0x230);SideMovementGaitDebug.side=side?1:0;
 side_gait_walk_seen=0;typedef void (__thiscall* Select)(void*);engine<Select>(0x5a5e80)(a);
 SideMovementGaitDebug.afterGear=field<u32>(a,0x2d8);SideMovementGaitDebug.walkingSeen=side_gait_walk_seen;SideMovementGaitDebug.walkingNative=side_gait_walk_native;SideMovementGaitDebug.walkingChosen=side_gait_walk_chosen;++SideMovementGaitDebug.sequence;
}
extern "C" u32 __fastcall SideMovementWalking(void* actor,void*){
 typedef u32 (__thiscall* Zoomed)(void*);u32 native=engine<Zoomed>(0x5a5c70)(actor);
 u32 chosen=DefaultSideHipConsumers(actor)?0:native;if(actor==local_actor()){side_gait_walk_seen=1;side_gait_walk_native=native&255u;side_gait_walk_chosen=chosen&255u;}return chosen;
}
static void SideMovementReconcile(){
 if(SlideP1::state.mode==SlideP1::Active)return; // never change slide physics
 void* a=local_actor();void* w=a?inspect_weapon(a):0;
 bool side=DefaultSideHipConsumers(a);
 if(side){
  if(!side_gait.active||!ActionOwnerLive(side_gait.owner,a,w)){
   ActionOwnerClear(side_gait.owner);side_gait.active=0;
   if(!ActionOwnerCapture(side_gait.owner,a,w))return;
   side_gait.actor=a;side_gait.weapon=w;side_gait.active=1;
  }
  // Manual SIDE does not change real zoom, so native setZoom cannot be
  // relied on to trigger a new gait selection. Re-run that existing selector.
  SideMovementSelectAndRecord(a,w,true);return;
 }
 if(!side_gait.active)return;
 bool same=a&&w&&a==side_gait.actor&&w==side_gait.weapon&&LocalInfantryAccess::aliveAndControlled(a)&&field<u8>(w,0x1cc)&&ActionOwnerLive(side_gait.owner,a,w);
 if(same)SideMovementSelectAndRecord(a,w,false);
 ActionOwnerClear(side_gait.owner);side_gait.active=0;side_gait.actor=side_gait.weapon=0;
}
// Final local movement pass, not a claim that a requested scalar equals world
// motion. Positions are read only from the identified clean native WS cache.
extern "C" void __fastcall SideMovementPhysics(void* actor,void*,u32 motor,float strafe,void* right,float forward,void* front,float dt){
 typedef void (__thiscall* Move)(void*,u32,float,void*,float,void*,float);
 void* w=actor==local_actor()?inspect_weapon(actor):0;
 bool capture=w&&LocalInfantryAccess::aliveAndControlled(actor)&&!side_movement_frame_actor;
 if(capture){
  ++SideMovementFrameDebug.sequence;++SideMovementFrameDebug.samples;side_movement_frame_actor=actor;side_movement_frame_thread=__readfsdword(0x24);
  SideMovementFrameDebug.clock=clock_ms();SideMovementFrameDebug.actor=(u32)actor;SideMovementFrameDebug.weapon=(u32)w;
  SideMovementFrameDebug.stance=field<u32>(actor,0x230);SideMovementFrameDebug.rawGear=field<u32>(actor,0x2d8);SideMovementFrameDebug.selectedGear=SideMovementFrameDebug.rawGear;SideMovementFrameDebug.tableBits=SideMovementFrameDebug.rawGear<7?field<u32>(engine<void*>(0x9ec428),SideMovementFrameDebug.rawGear*4):0;SideMovementFrameDebug.speedBits=SideMovementFrameDebug.tableBits;
  SideMovementFrameDebug.adsMode=RuntimeConfig.adsMode;SideMovementFrameDebug.adsPercent=RuntimeConfig.adsPercent;
  void* z=field<void*>(w,0x18c);SideMovementFrameDebug.zoom=z?field<u32>(z,0xc):0;
  SideMovementFrameDebug.mode=SlideP1::state.mode==SlideP1::Active?3:DefaultSideHipConsumers(actor)?2:SideMovementFrameDebug.zoom?1:0;
  SideMovementFrameDebug.slideMode=SlideP1::state.mode;SideMovementFrameDebug.slideLease=slide_side.kind;SideMovementFrameDebug.slideReleasing=slide_side.releasing;SideMovementFrameDebug.sideIntent=DefaultSideCanonical()&&default_side.motion.side?1:0;
  SideMovementFrameDebug.motor=motor;SideMovementFrameDebug.specialTimerBits=field<u32>(actor,0x2a8);SideMovementFrameDebug.specialSpeedBits=field<u32>(actor,0x2ac);
  SideMovementFrameDebug.rightX=field<u32>(right,0);SideMovementFrameDebug.rightY=field<u32>(right,4);SideMovementFrameDebug.rightZ=field<u32>(right,8);SideMovementFrameDebug.frontX=field<u32>(front,0);SideMovementFrameDebug.frontY=field<u32>(front,4);SideMovementFrameDebug.frontZ=field<u32>(front,8);
  SideMovementFrameDebug.dtBits=*(u32*)&dt;SideMovementFrameDebug.strafeBits=*(u32*)&strafe;SideMovementFrameDebug.forwardBits=*(u32*)&forward;
  SideMovementFrameDebug.rampElapsedBits=field<u32>(actor,0x2dc);SideMovementFrameDebug.rampDurationBits=field<u32>(actor,0x2e0);SideMovementFrameDebug.rampFromBits=field<u32>(actor,0x2e4);
  SideMovementFrameDebug.factorSeen=SideMovementFrameDebug.finalSeen=SideMovementFrameDebug.positionValid=0;
  SideMovementFrameDebug.nativeFactorBits=SideMovementFrameDebug.factorBits=0x3f800000u;
 }
 engine<Move>(0x5a7c50)(actor,motor,strafe,right,forward,front,dt);
 if(capture){
  bool stillLocal=actor==local_actor()&&LocalInfantryAccess::aliveAndControlled(actor);
  if(stillLocal){SideMovementFrameDebug.finalGear=field<u32>(actor,0x2d8);SideMovementFrameDebug.smoothedStrafeBits=field<u32>(actor,0x22c);SideMovementFrameDebug.smoothedForwardBits=field<u32>(actor,0x228);}
  SideMovementFrameDebug.endClock=clock_ms();void* scale=*engine<void**>(0x9ec2f0);SideMovementFrameDebug.worldScaleBits=scale?field<u32>(scale,0):0;
  // 8E80F8+68 -> 71DB10 returns this+B8 after resolving the dirty WS cache.
  // Skip dirty caches rather than adding a resolver call or inventing position.
  if(stillLocal&&method<void*>(actor,0x68)==engine<void*>(0x71db10)&&(field<u32>(actor,4)&0x88000u)!=0x80000u){
   SideMovementFrameDebug.positionX=field<u32>(actor,0xb8);SideMovementFrameDebug.positionY=field<u32>(actor,0xbc);SideMovementFrameDebug.positionZ=field<u32>(actor,0xc0);SideMovementFrameDebug.positionValid=1;
  }
  side_movement_frame_actor=0;side_movement_frame_thread=0;++SideMovementFrameDebug.sequence;
 }
}
