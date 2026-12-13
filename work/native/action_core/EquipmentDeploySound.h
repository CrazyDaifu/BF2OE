#pragma once
// The stock first-person deploy cue is issued by DefaultSoundComp activation,
// before the animation context starts its startup trigger. Defer that one cue
// until the real Play returns. Native activation, 3P audio and click cooldowns
// remain at their existing call sites.
struct EquipmentDeploySoundPending {
 ActionOwnerSession owner;
 void *component,*nativeSound,*factory;
 int profile;
 u32 generation,thread,started;
};
static EquipmentDeploySoundPending equipment_deploy_pending={0};
static struct EquipmentDeploySoundActive {void *component,*sound;u32 thread;} equipment_deploy_active={0};

static void* EquipmentDeploySoundTable(){
 auto* module=static_cast<u8*>(ReloadSoundBackendModule());if(!module)return 0;
 void* table=module+0x3b128;
 return field<void*>(table,0x20)==module+0x171e0&&field<void*>(table,0x34)==module+0x160d0&&
        field<void*>(table,4)==module+0x16b30&&field<void*>(table,0x3c)==module+0x158f0?table:0;
}
static void EquipmentDeploySoundRelease(void* sound,bool stop){
 void* table=sound?EquipmentDeploySoundTable():0;
 if(!table||field<void*>(sound,0)!=table)return;
 if(stop)method<VoidMethod>(sound,0x34)(sound);
 method<VoidMethod>(sound,4)(sound);
}
static void EquipmentDeploySoundCancel(void* component){
 const u32 thread=DisplayPoseThread();
 auto& pending=equipment_deploy_pending;
 if(pending.component==component&&pending.thread==thread){
  pending.component=0;ActionOwnerClear(pending.owner);
 }
 auto& active=equipment_deploy_active;
 if(active.component==component&&active.thread==thread){
  void* sound=active.sound;active={};EquipmentDeploySoundRelease(sound,true);
 }
}
static void EquipmentDeploySoundPlayNative(void* sound){if(sound)method<VoidMethod>(sound,0x14)(sound);}
static bool EquipmentDeploySoundLive(const EquipmentDeploySoundPending& pending){
 void* actor=pending.owner.actor.object;void* weapon=pending.owner.weapon.object;
 return pending.component&&actor==local_actor()&&ActionOwnerLive(pending.owner,actor,weapon)&&
        field<void*>(weapon,0x190)==pending.component&&field<void*>(pending.component,-4)==weapon&&
        field<void*>(pending.component,0)==engine<void*>(0x8f5f30)&&field<u8>(pending.component,0x49)&&
        field<void*>(pending.component,0x30)==pending.nativeSound;
}
static bool EquipmentDeploySoundCurrent(const EquipmentDeploySoundPending& pending){
 return EquipmentDeploySoundLive(pending)&&LocalInfantryAccess::aliveAndControlled(pending.owner.actor.object)&&
        inspect_weapon(pending.owner.actor.object)==pending.owner.weapon.object;
}
static const AmmoProfile::DeploySounds* EquipmentGenericDeploySounds(void* weapon){
 u32 length=0;const char* name=WeaponProfileTemplateName(weapon,length);
 const auto match=name?AmmoProfile::FindWeapon(name,length):AmmoProfile::Match{};
 return match.source?&match.source->deploySounds:0;
}
static const WeaponProfile::SoundReference* EquipmentDeploySoundReference(const EquipmentDeploySoundPending& pending,u32 choice){
 if(choice>2||field<void*>(pending.owner.context,0x48)!=pending.factory)return 0;
 if(pending.profile<0){
  const auto* sounds=EquipmentGenericDeploySounds(pending.owner.weapon.object);
  if(!sounds||sounds->revision!=pending.generation||choice==1)return 0;
  const auto& ref=choice==2?sounds->first:sounds->ordinary;
  return ref.mode==WeaponProfile::Explicit?&ref:0;
 }
 const auto& r=WeaponProfiles[pending.profile];
 if(r.generation!=pending.generation||r.status!=1||!r.issued||r.factory!=pending.factory)return 0;
 const auto& ref=choice==2?r.profile.firstDeploySound:r.profile.deploySounds[choice];
 return ref.mode==WeaponProfile::Explicit?&ref:0;
}
static bool EquipmentDeploySoundReplace(const EquipmentDeploySoundPending& pending,u32 choice,const char* name){
 void* table=EquipmentDeploySoundTable();if(!table)return false;
 void* sound=NativeSoundExplicit(pending.owner.weapon.object,name);if(!sound)return false;
 if(field<void*>(sound,0)!=table){method<VoidMethod>(sound,4)(sound);return false;}
 void* definition=field<void*>(sound,0xc);
 u32 samples=definition?field<u32>(definition,0x7c):0;
 if(!definition||field<void*>(definition,0)!=(u8*)table+0x78||field<u32>(definition,8)!=1||
    !samples||field<u32>(definition,0x80)-samples!=4||!EquipmentDeploySoundCurrent(pending)||
    !EquipmentDeploySoundReference(pending,choice)){
  EquipmentDeploySoundRelease(sound,false);return false;
 }
 typedef void (__thiscall* Provider)(void*,void*);
 method<Provider>(sound,0x3c)(sound,field<void*>(pending.component,0x3c));
 typedef bool (__thiscall* PlaySample)(void*,int,int);
 if(!method<PlaySample>(sound,0x20)(sound,0,1)){EquipmentDeploySoundRelease(sound,false);return false;}
 auto& active=equipment_deploy_active;
 if(active.sound&&active.thread==pending.thread){void* previous=active.sound;active={};EquipmentDeploySoundRelease(previous,true);}
 active={pending.component,sound,pending.thread};return true;
}
static void EquipmentDeploySoundFinish(void* context,u32 choice=3){
 auto& source=equipment_deploy_pending;
 if(!source.component||source.thread!=DisplayPoseThread()||(context&&source.owner.context!=context))return;
 // Consume before audio creation, which can re-enter engine callbacks. Move
 // the retained identities into this synchronous call until it finishes.
 EquipmentDeploySoundPending pending=source;source={};
 if(EquipmentDeploySoundCurrent(pending)){
  const auto* ref=EquipmentDeploySoundReference(pending,choice);
  char name[96];if(ref)for(u32 i=0;i<96;i++)name[i]=ref->name[i];
  if((!ref||!EquipmentDeploySoundReplace(pending,choice,name))&&EquipmentDeploySoundCurrent(pending))
   EquipmentDeploySoundPlayNative(pending.nativeSound);
 }
 ActionOwnerClear(pending.owner);
}
static void EquipmentDeploySoundAccepted(void* context,void* trigger,void* bundle,void* instance,u32 choice){
 const auto& pending=equipment_deploy_pending;
 if(!pending.component||pending.thread!=DisplayPoseThread()||pending.owner.context!=context)return;
 // The native startup Trigger owns ordinary draw. Its Bundle name and its
 // candidate selection belong to the weapon's animation graph.
 const bool nativeStartup=choice==3&&pending.profile<0&&trigger&&trigger==RootNamedTrigger(context,"startup");
 if(choice>2&&!nativeStartup)return;
 void* actual=0;
 if(!RootPlayedMember(context,bundle,instance,actual)||actual!=trigger)return;
 if(nativeStartup){
  choice=0;
  if(EquipmentDeploySoundCurrent(pending)){
   const auto* sounds=EquipmentGenericDeploySounds(pending.owner.weapon.object);
   if(sounds&&sounds->revision==pending.generation&&sounds->nativeFirst&&
      EquipmentClaimNativeFirstDraw(pending.owner.actor.object,pending.owner.weapon.object))choice=2;
  }
 }
 EquipmentDeploySoundFinish(context,choice);
}
static void EquipmentDeploySoundTick(){
 auto& pending=equipment_deploy_pending;
 if(pending.component&&pending.thread==DisplayPoseThread()&&clock_ms()-pending.started>=150)
  EquipmentDeploySoundFinish(0);
}
static bool EquipmentDeploySoundDefer(void* component,void* nativeSound){
 if(!component||field<void*>(component,0)!=engine<void*>(0x8f5f30))return false;
 void* actor=local_actor();void* weapon=field<void*>(component,-4);
 if(!actor||!weapon||!LocalInfantryAccess::aliveAndControlled(actor)||field<void*>(weapon,0x190)!=component)return false;
 const int index=WeaponProfileIndex(weapon);
 u32 generation=0;
 void* requiredFactory=0;
 if(index<0){
  const auto* sounds=EquipmentGenericDeploySounds(weapon);
  if(!sounds||(sounds->ordinary.mode!=WeaponProfile::Explicit&&sounds->first.mode!=WeaponProfile::Explicit))return false;
  generation=sounds->revision;
 }else{
  const auto& r=WeaponProfiles[index];
  if(r.status!=1||!r.issued||!r.factory||
     (r.profile.firstDeploySound.mode!=WeaponProfile::Explicit&&r.profile.deploySounds[0].mode!=WeaponProfile::Explicit&&
      r.profile.deploySounds[1].mode!=WeaponProfile::Explicit))return false;
  generation=r.generation;requiredFactory=r.factory;
 }
 if(!EquipmentDeploySoundTable())return false;
 const u32 thread=DisplayPoseThread();auto& source=equipment_deploy_pending;
 if((source.component&&source.thread!=thread)||(equipment_deploy_active.sound&&equipment_deploy_active.thread!=thread))return false;
 EquipmentDeploySoundPending pending={};
 if(!ActionOwnerCapture(pending.owner,actor,weapon)||!pending.owner.context){ActionOwnerClear(pending.owner);return false;}
 pending.factory=field<void*>(pending.owner.context,0x48);
 if(!pending.factory||(index<0?field<void*>(pending.factory,0)!=engine<void*>(0x940c74):pending.factory!=requiredFactory)){
  ActionOwnerClear(pending.owner);return false;
 }
 pending.component=component;pending.nativeSound=nativeSound;pending.profile=index;pending.generation=generation;
 pending.thread=thread;pending.started=clock_ms();
 EquipmentDeploySoundFinish(0);
 if(source.component||!EquipmentDeploySoundLive(pending)){ActionOwnerClear(pending.owner);return false;}
 source=pending;return true;
}
extern "C" u32 __fastcall EquipmentDeploySoundDispatch(void* component,void*,u32 slot){
 void* original=field<void*>(component,slot==8?0x30:0x34);
 if(slot!=8||!EquipmentDeploySoundDefer(component,original))EquipmentDeploySoundPlayNative(original);
 return image_base()+0x208732u;
}
#ifndef BF2OE_DEPLOY_SOUND_FIXTURE
extern "C" __declspec(naked) void EquipmentDeploySoundHook(){
 __asm { push eax
         mov ecx,esi
         call EquipmentDeploySoundDispatch
         jmp eax }
}
#endif
