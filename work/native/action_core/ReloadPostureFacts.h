#pragma once
// Read-only facts for the prone transition consumer only. These are not an
// ammo-busy, ADS-reentry or aim-switch permission query. Existing receipts prove
// admission; never classify arbitrary RandomTrigger playback by its vtable.
static bool ReloadPostureOwnerMatches(const ActionOwnerSession& owner,void* actor,void* weapon,void* ammo,void* context,u32 end,bool segmented,bool staged=false){
 if(!ammo||!context||!ActionOwnerLive(owner,actor,weapon)||!field<u8>(weapon,0x1cc)||reload_ammo(weapon)!=ammo)return false;
 void* ac=field<void*>(weapon,0x1a4);
 if(!ac||field<void*>(ac,0)!=engine<void*>(0x8f6ca0)||field<void*>(ac,4)!=context)return false;
 u32 state=field<u32>(ammo,0x3c);
 return (segmented?(state<=1||(staged&&state==2)||(state>=4&&state<=6)):(state<=1||state==3))&&
  (segmented||field<u32>(ammo,0x20)==end);
}
static bool ReloadPostureMemberPlaying(void* context,void* bundle,void* instance,void* trigger,float lastElapsed,const RootReloadSession* staged=nullptr){
 // RootPlayedMember bounds and closes the live list and proves unique exact
 // membership before any retained instance/bundle is dereferenced. Play may
 // reuse a member with its original trigger; use the actual accepted identity.
 void* actual=0;
 if(!trigger||!RootPlayedMember(context,bundle,instance,actual)||actual!=trigger)return false;
 float elapsed=field<float>(instance,0x10),length=field<float>(bundle,0x1c),weight=field<float>(instance,0x28);
 // Match the legacy prone guard's unfinished, positive-contribution contract.
 // Zero weight is not a statement that ammo completed; no receipt is retired.
 return !field<u8>(bundle,0x29)&&!field<u8>(bundle,0x2b)&&length>0&&length<=60&&
  elapsed>=0&&elapsed<length&&weight>0&&weight<=1.01f&&
  (elapsed+.05f>=lastElapsed||(staged&&RootSegmentWrap(staged->cycle,field<u32>(staged->ammo,0x3c),lastElapsed,elapsed)));
}
static bool ReloadPostureAcceptedPlaying(void* context){
 if(!context)return false;
 void* actor=local_actor();
 if(!actor||!LocalInfantryAccess::aliveAndControlled(actor))return false;
 void* weapon=inspect_weapon(actor);
 if(!weapon||local_actor()!=actor)return false;
 // Native owner getters finish before reading any receipt/cell. From here on
 // only read live facts, with no native getter, Play, timer write or cancellation.
 // Presentation switches do not redefine an already accepted body's identity;
 // ProneReloadPose always applies its independently validated posture rule.
 const RootReloadSession& root=root_reload;
 const bool staged=root.segmented&&root.cycle.begin>0;
 if(root.actor==actor&&root.weapon==weapon&&root.context==context&&!root.exiting&&
    ReloadPostureOwnerMatches(root_reload_owner,actor,weapon,root.ammo,context,root.end,root.segmented!=0,staged)&&
    ReloadPostureMemberPlaying(context,root.bundle,root.instance,root.trigger,root.lastElapsed,staged?&root:nullptr))return true;
 const ReloadTicketNative& modern=ModernReloadState;
 if(modern.actor==actor&&modern.weapon==weapon&&modern.context==context&&modern.applied&&
    ReloadPostureOwnerMatches(modern_reload_owner,actor,weapon,modern.ammo,context,modern.start+modern.ticks,false)&&
    ReloadPostureMemberPlaying(context,modern.body,modern.instance,modern.bodyTrigger,modern.lastElapsed))return true;
 // MCX may use RootDispatch with ADS presentation disabled. Its accepted Play
 // receipt already records the actual member and owner; do not enable ADS here.
 const McxReloadReceipt& mcx=mcx_reload;
 return mcx.actor==actor&&mcx.weapon==weapon&&mcx.context==context&&mcx.accepted&&mcx.applied&&
  ReloadPostureOwnerMatches(mcx_reload_owner,actor,weapon,mcx.ammo,context,mcx.end,false)&&
  ReloadPostureMemberPlaying(context,mcx.bundle,mcx.instance,mcx.trigger,0);
}
