#pragma once

struct AuthoredOpticFrame {
 void* animation;
 u32 bone;
 float phase;
 void* previous;
 float previousWeight,endpointWeight;
};
struct AuthoredOpticGesture {
 bool held,armed;
 u32 began;
};
enum AuthoredOpticEdge {OpticNoEdge,OpticSideEdge,OpticFlipEdge};

static AuthoredOpticEdge AuthoredOpticGestureStep(AuthoredOpticGesture& g,bool held,bool ready,bool canFlip,bool nativeEdge,u32 now){
 const bool pressed=held&&!g.held,released=!held&&g.held;
 g.held=held;
 if(!ready){g.armed=false;return OpticNoEdge;}
 if(pressed){g.armed=nativeEdge;g.began=now;}
 if(!g.armed)return OpticNoEdge;
 if(now-g.began>=400){
  g.armed=false;
  return canFlip?OpticFlipEdge:OpticNoEdge;
 }
 if(!released)return OpticNoEdge;
 g.armed=false;
 return OpticSideEdge;
}

struct AuthoredOpticState {
 ActionOwnerSession owner;
 void* factory;
 void* clips[2];
 void* sound;
 WeaponProfile::SoundReference sounds[2];
 u32 revision,sideRevision,bone,duration[2],started;
 u32 fadeInMs[2],fadeOutMs[2];
 bool closed,moving;
 AuthoredOpticGesture gesture;
};
static AuthoredOpticState authored_optic={};

static void AuthoredOpticClear(){
 auto& state=authored_optic;
 void* sound=state.sound;
 ActionOwnerClear(state.owner);
 state={};
 StopLocalActionSound(sound);
}

static bool AuthoredOpticReadClip(void* bundles,const char* name,float authoredLength,
                                void*& animation,u32& bone,u32& duration){
 void* bundle=aim_mode_named_object(bundles,name);
 if(!WeaponProfileAimBundleReady(bundle,60))return false;
 void* record=McxSharedClipRecord(bundle);
 void* clip=record?field<void*>(record,0xc):0;
 if(!WeaponFireAsset(clip)||field<u8>(clip,1)||field<u32>(clip,0x28)!=1)return false;
 const u32 id=field<unsigned short*>(clip,0x2c)[0];
 if(id<55||id>69||id>field<u32>(clip,0x34)||field<unsigned short*>(clip,0x30)[id]!=0)return false;
 animation=clip;
 bone=id;
 // The validated 60 s limit fits signed milliseconds. Match the payload's
 // existing signed conversion to avoid the CRT float-to-unsigned helper.
 const float length=authoredLength>0.0f?authoredLength:field<float>(bundle,0x1c);
 duration=(u32)(int)(length*1000.0f+.5f);
 return duration!=0;
}

static u32 AuthoredOpticFadeMilliseconds(float seconds,u32 duration){
 const u32 milliseconds=(u32)(int)(seconds*1000.0f+.5f);
 return milliseconds<duration?milliseconds:duration;
}

static bool AuthoredOpticOwnerLive(void* actor,void* weapon,void* context){
 const auto& s=authored_optic;
 return actor&&weapon&&context&&s.owner.context==context&&s.revision==AmmoProfile::authoredOpticRevision&&
  s.sideRevision==AmmoProfile::authoredSideRevision&&
  actor==local_actor()&&LocalInfantryAccess::aliveAndControlled(actor)&&ActionOwnerLive(s.owner,actor,weapon)&&
  inspect_weapon(actor)==weapon&&field<u8>(weapon,0x1cc)&&field<void*>(context,0x48)==s.factory;
}

static bool AuthoredOpticBind(void* actor,void* weapon,void* context,bool held){
 auto& s=authored_optic;
 if(!AuthoredAimCurrent(weapon,context)){
  if(s.owner.weapon.object)AuthoredOpticClear();
  return false;
 }
 if(AuthoredOpticOwnerLive(actor,weapon,context))return s.bone!=0;

 AuthoredOpticClear();
 s.gesture.held=held;
 if(!ActionOwnerCapture(s.owner,actor,weapon)||s.owner.context!=context){ActionOwnerClear(s.owner);return false;}
 s.factory=field<void*>(context,0x48);
 s.revision=AmmoProfile::authoredOpticRevision;
 s.sideRevision=AmmoProfile::authoredSideRevision;
 u32 length=0;
 const char* name=WeaponProfileTemplateName(weapon,length);
 const auto* profile=name?AmmoProfile::LookupAuthoredOptic(name,length):0;
 if(!profile||!s.factory||field<void*>(s.factory,0)!=engine<void*>(0x940c74))return false;
 void* bundles=field<void*>(s.factory,8);
 u32 openingBone=0,closingBone=0;
 if(!AuthoredOpticReadClip(bundles,profile->names[0],profile->lengths[0],s.clips[0],openingBone,s.duration[0])||
    !AuthoredOpticReadClip(bundles,profile->names[1],profile->lengths[1],s.clips[1],closingBone,s.duration[1])||
    s.clips[0]==s.clips[1]||openingBone!=closingBone)return false;
 s.bone=openingBone;
 for(u32 i=0;i<2;++i){
  s.sounds[i]=profile->sounds[i];
  const auto& fades=profile->fades[i];
  s.fadeInMs[i]=(fades.mask&WeaponProfile::FadeIn)?AuthoredOpticFadeMilliseconds(fades.fadeIn,s.duration[i]):0;
  s.fadeOutMs[i]=(fades.mask&WeaponProfile::FadeOut)?AuthoredOpticFadeMilliseconds(fades.fadeOut,s.duration[i]):0;
 }
 if(const AimModeMemorySlot* slot=aim_memory_find(weapon))s.closed=slot->variant!=0;
 return true;
}

static void AuthoredOpticCancelGesture(bool held){
 authored_optic.gesture={held,false,0};
 StopLocalActionSound(authored_optic.sound);
}

// Used by the existing input reader to observe a held melee bind alongside
// its original one-shot packet value. This also works with Quick Melee off.
static bool authored_optic_binding_enabled(void* map){
 const auto& s=authored_optic;
 if(!s.bone||!infantry_map(map))return false;
 void* actor=local_actor();void* weapon=actor?inspect_weapon(actor):0;
 if(!AuthoredOpticOwnerLive(actor,weapon,s.owner.context))return false;
 void* zoom=field<void*>(weapon,0x18c);
 return zoom&&field<void*>(zoom,0)==engine<void*>(0x8f58f8)&&field<u32>(zoom,0xc)!=0;
}

static bool AuthoredOpticMeleeEdge(void* actor,void* weapon,void* packet,bool held,bool nativeEdge){
 auto& s=authored_optic;
 const u32 now=clock_ms();
 if(s.moving&&now-s.started>=s.duration[!s.closed]){
  s.moving=false;s.closed=!s.closed;
  if(AimModeMemorySlot* slot=aim_memory_store_slot(weapon))slot->variant=s.closed?1:0;
  StopLocalActionSound(s.sound);
 }
 if(!held&&!s.gesture.held)return nativeEdge; // A packet-only selection still has its native SIDE edge.
 const bool ready=aim_mode_input_allowed(actor,weapon,packet)&&!EquipmentReloadBlockedFor(actor,weapon)&&
                  !aim_mode_deferred_conflict(packet)&&!quick_movement_active(actor);
 const bool canFlip=ready&&!s.moving&&!aim_mode_deferred.pending&&aim_mode_entry_barrier()==0;
 const auto edge=AuthoredOpticGestureStep(s.gesture,held,ready,canFlip,nativeEdge,now);
 if(edge==OpticFlipEdge){
  s.started=now;s.moving=true;
  StartLocalActionSound(s.sounds[!s.closed],s.sound);
 }
 return edge==OpticSideEdge;
}

static bool AuthoredOpticGetFrame(void* actor,void* weapon,void* context,AuthoredOpticFrame& out){
 const auto& s=authored_optic;
 if(!s.bone||!AuthoredOpticOwnerLive(actor,weapon,context))return false;
 const u32 selected=s.moving?!s.closed:s.closed;
 const u32 duration=s.duration[selected];
 const u32 elapsed=s.moving?clock_ms()-s.started:duration;
 out={s.clips[selected],s.bone,elapsed>=duration?1.0f:float(elapsed)/duration,nullptr,0.0f,0.0f};
 if(elapsed<duration){
  const u32 fadeIn=s.fadeInMs[selected],fadeOut=s.fadeOutMs[selected];
  if(elapsed<fadeIn){
   out.previous=s.clips[s.closed];
   out.previousWeight=1.0f-float(elapsed)/fadeIn;
  }
  if(duration-elapsed<fadeOut)out.endpointWeight=1.0f-float(duration-elapsed)/fadeOut;
 }
 return true;
}
