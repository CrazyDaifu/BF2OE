#pragma once
// Uses the existing accepted zoom-out and live completion facts. The caller
// retains source/target identities in EquipmentPhase; no input pointer or clock
// is kept here, and no Play / Ammo operation is issued.
namespace AdsFovTiming {static bool exitPhase(void*,void*,void*,void*,void*,float&);}
static bool EquipmentAdsNear(float a,float b){float d=a-b;return d>=-.00002f&&d<=.00002f;}
static bool EquipmentAdsAngle(float value){return value==value&&value>0&&value<3.2f;}
static bool EquipmentAdsBinding(void* actor,void* weapon,void* context,void*& zoom,void*& player,void*& view,float& hip){
 zoom=player=view=0;hip=0;
 if(!actor||actor!=local_actor()||!LocalInfantryAccess::aliveAndControlled(actor)||inspect_weapon(actor)!=weapon||
    !weapon||!field<u8>(weapon,0x1cc)||GenericHolsterEquipmentContext(weapon)!=context||field<void*>(actor,0x1f4))return false;
 zoom=field<void*>(weapon,0x18c);
 if(!zoom||field<void*>(zoom,0)!=engine<void*>(0x8f58f8)||field<void*>(zoom,-4)!=weapon)return false;
 player=LocalInfantryAccess::currentLocalPlayer();if(!PlayerFovAccess::validPlayerFovPath(player))return false;
 if(method<PtrMethod>(player,0x44)(player)!=actor)return false;
 view=method<PtrMethod>(player,0x17c)(player);if(!view)return false;
 hip=PlayerFovAccess::resolveNativeFov(player,0);
 return EquipmentAdsAngle(hip)&&EquipmentAdsAngle(field<float>(player,0xc0))&&EquipmentAdsAngle(field<float>(player,0xc4));
}
// -1 is an unsupported ADS binding: preserve native switching, never turn it
// into a direct cosmetic holster while claiming the exit was observed.
static int EquipmentAdsNeedsExit(void* actor,void* weapon,void* context){
 void* candidate=field<void*>(weapon,0x18c);if(!candidate)return 0;
 if(field<void*>(candidate,0)!=engine<void*>(0x8f58f8))return -1;
 void *zoom,*player,*view;float hip;
 if(!EquipmentAdsBinding(actor,weapon,context,zoom,player,view,hip))return field<u32>(candidate,0xc)?-1:0;
 // Also finish a previously requested manual exit before holstering. A FOV
 // owned by another target does not grant an ADS transaction at level zero.
 return field<u32>(zoom,0xc)!=0||(EquipmentAdsNear(field<float>(player,0xc0),hip)&&!EquipmentAdsNear(field<float>(player,0xc4),hip));
}
static int EquipmentAdsFinitePlayback(void* context){
 void* head=field<void*>(context,0x60);u32 count=field<u32>(context,0x64);
 if(count>256||(!head&&count))return -1;if(!head)return 0;
 void* node=field<void*>(head,0);bool pending=false;
 for(u32 i=0;i<count;++i){
  if(!node||node==head)return -1;void* instance=field<void*>(node,8);node=field<void*>(node,0);
  if(!instance||!field<u8>(instance,0x34)||!(field<float>(instance,0x28)>0))continue;
  void* trigger=field<void*>(instance,0xc);if(!trigger||field<void*>(trigger,0)!=engine<void*>(0x941610)||field<u32>(trigger,0x30)!=4)continue;
  void* bundle=field<void*>(instance,8);if(!bundle||field<u8>(bundle,0x29)||field<u8>(bundle,0x2b))continue;
  float time=field<float>(instance,0x10),length=field<float>(bundle,0x1c);
  if(!(time==time&&length>0&&length<=60))return -1;
  // Forward and reverse endpoints both complete. Inactive/looping old roots
  // and stale context message bits cannot keep a selection pending forever.
  if(time>0&&time<length)pending=true;
 }
 return node==head?(pending?1:0):-1;
}
static void EquipmentAdsSilence(){
 raw_aim=aim_held=0;aim_cycle_zoom=0;reset(&aim_state,0,clock_ms(),RuntimeConfig.aimMs);
}
static bool EquipmentAdsBegin(EquipmentPhase& phase){
 void* actor=equipment_lifecycle.actor;void *zoom,*player,*view;float hip;
 if(!EquipmentPhaseLive(phase)||!EquipmentAdsBinding(actor,phase.weapon,phase.context,zoom,player,view,hip))return false;
 phase.adsExit=1;phase.adsHeld=raw_aim!=0;phase.adsHolster=phase.adsProgressKind=0;phase.adsZoom=zoom;phase.adsPlayer=player;phase.adsView=view;phase.adsHip=hip;
 // The later holster may start with zoom already at zero. Keep the departing sight.
 phase.adsSide=(field<u32>(phase.context,8)&16)!=0;
 phase.adsFromFov=field<float>(player,0xc4);phase.adsStartPhase=0;
 EquipmentAdsSilence();
 // Reconcile is the existing user-release path: normal setter/FOV/LOD and
 // animation notification, including the accepted reload keep-intent cancel.
 if(field<u32>(zoom,0xc))reconcile(zoom,true);else ReloadZoomUserExit(zoom);
 // Native notification can invalidate the retained equipment. Revalidate the
 // proxy cells before following its component or Player pointers again.
 if(!EquipmentPhaseLive(phase))return false;
 void *actualZoom,*actualPlayer,*actualView;float actualHip;
 const bool accepted=EquipmentAdsBinding(actor,phase.weapon,phase.context,actualZoom,actualPlayer,actualView,actualHip)&&
  actualZoom==zoom&&actualPlayer==player&&actualView==view&&EquipmentAdsNear(actualHip,hip)&&
  field<u32>(zoom,0xc)==0&&EquipmentAdsNear(field<float>(player,0xc0),hip);
 if(accepted){float start=0;if(AdsFovTiming::exitPhase(actor,phase.weapon,player,view,zoom,start)&&start>0){phase.adsProgressKind=1;phase.adsStartPhase=start;}}
 return accepted;
}
static bool EquipmentAdsHalfReady(const EquipmentPhase& phase){
 if(phase.adsProgressKind){float current=0;
  // Half of this actual remaining exit, including an entry reversed midway.
  // A lost phase receipt falls back to the full safe gate, never another clock.
  return AdsFovTiming::exitPhase(equipment_lifecycle.actor,phase.weapon,phase.adsPlayer,phase.adsView,phase.adsZoom,current)&&
   current<=phase.adsStartPhase*.5f;
 }
 // Native/unsupported curve: measure actual angular expansion from the
 // observed exit start to HIP. No authored animation duration is guessed.
 const float range=phase.adsHip-phase.adsFromFov;
 if(!(range>.00002f))return false;
 const float current=field<float>(phase.adsPlayer,0xc4);
 return current>=phase.adsFromFov+range*.5f&&current<=phase.adsHip+.00002f;
}
// -1 means cancellation, 0 is still exiting, 1 is the actual HIP endpoint.
static int EquipmentAdsPoll(EquipmentPhase& phase){
 if(!EquipmentPhaseLive(phase))return -1;
 void *zoom,*player,*view;float hip;
 if(!EquipmentAdsBinding(equipment_lifecycle.actor,phase.weapon,phase.context,zoom,player,view,hip)||
    zoom!=phase.adsZoom||player!=phase.adsPlayer||view!=phase.adsView||!EquipmentAdsNear(hip,phase.adsHip)||
    field<void*>(equipment_lifecycle.actor,0x1f0)!=equipment_lifecycle.kit||field<u32>(zoom,0xc)!=0||
    !EquipmentAdsNear(field<float>(player,0xc0),hip))return -1;
 const int playback=EquipmentAdsFinitePlayback(phase.context);if(playback<0)return -1;
 if(!EquipmentAdsNear(field<float>(player,0xc4),hip)||playback)return 0;
 return 1;
}
static bool EquipmentAdsInput(EquipmentPhase& phase,void* packet){
 if(!packet||(ActionCoreFrame.captures&&ActionCoreFrame.facts.inputBlocked))return false;
 const bool down=raw_aim!=0;
 if(down&&!phase.adsHeld)return false; // a new ADS press cancels selection
 phase.adsHeld=down;EquipmentAdsSilence();*(float*)((u8*)packet+31*4)=0;return true;
}
static bool EquipmentAdsSwitchBlocks(void* zoom){
 EquipmentPhase& phase=equipment_lifecycle.holster;
 return GenericHolsterEnabled()&&phase.adsExit&&phase.adsZoom==zoom&&EquipmentPhaseLive(phase)&&
  NativeIdentityLive(equipment_lifecycle.targetOwner,equipment_lifecycle.target)&&field<void*>(phase.weapon,0x18c)==zoom;
}
