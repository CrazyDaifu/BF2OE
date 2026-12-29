#pragma once
// Per-component native sound handles. No shared Sound template changes.
// The verified frontend exposes a per-Sound pitch-envelope override. Immutable
// envelopes remain alive for the payload lifetime, including queued audio work.
struct ReloadPitchEnvelope {void** table;void* source;float factor;};
static float __fastcall ReloadPitchEvaluate(ReloadPitchEnvelope* self,void*,float time,int seed){
 typedef float (__thiscall* Evaluate)(void*,float,int);
 float original=self->source?method<Evaluate>(self->source,0)(self->source,time,seed):1.0f;
 return original*self->factor;
}
static void* reload_pitch_table[1]={(void*)&ReloadPitchEvaluate};
static ReloadPitchEnvelope reload_pitch_envelopes[128];static u32 reload_pitch_count;
static ReloadPitchEnvelope* ReloadPitchIntern(void* source,float factor){
 for(u32 i=0;i<reload_pitch_count;i++)if(reload_pitch_envelopes[i].source==source&&reload_pitch_envelopes[i].factor==factor)return &reload_pitch_envelopes[i];
 if(reload_pitch_count>=128)return 0;
 ReloadPitchEnvelope& e=reload_pitch_envelopes[reload_pitch_count++];e.table=reload_pitch_table;e.source=source;e.factor=factor;return &e;
}
static void* ReloadSoundBackendModule() {
 typedef void* (__stdcall* Module)(const char*);
 void* module=(*engine<Module*>(0x87f148))("BF2Audio.dll");if(!module)return 0;
 // B420-compatible frontend only. Do not guess another audio provider's ABI.
 if(field<unsigned short>(module,0)!=0x5a4d||field<u32>(module,0x3c)!=0xf0||field<u32>(module,0xf0)!=0x4550||
    field<u32>(module,0xf8)!=0x49d09828)return 0;
 // The stock B420 DLL and its AudioRedux variant retain the same audio
 // interface and pitch setter, though their mapped image sizes differ.
 const u32 imageSize=field<u32>(module,0x140);
 return imageSize==0x55000||imageSize==0x4d000||imageSize==0x67000||imageSize==0x6b000?module:0;
}
static bool ReloadSoundBackend(void* sound){
 if(!sound)return false;
 void* module=ReloadSoundBackendModule();if(!module)return false;
 void* table=field<void*>(sound,0);
 if(table!=(u8*)module+0x3b128||field<void*>(table,0x4c)!=(u8*)module+0x15950||
    field<void*>(table,0x50)!=(u8*)module+0x15970||field<void*>(table,0x6c)!=(u8*)module+0x16dd0||field<void*>(table,0x70)!=(u8*)module+0x15a00)return false;
 void* definition=field<void*>(sound,0xc);if(!definition||field<void*>(definition,0)!=(u8*)module+0x3b1a0)return false;
 const u8 bytes[19]={0x55,0x8b,0xec,0x8b,0x45,0x08,0x8b,0x55,0x0c,0x89,0x41,0x1c,0x89,0x51,0x20,0x5d,0xc2,0x08,0x00};
 for(u32 i=0;i<19;i++)if(field<u8>(module,0x15950+i)!=bytes[i])return false;
 return true;
}
struct ReloadSoundCache {
    void *component,*weapon,*original,*sounds[ReloadSoundNative];
    int profileIndex;
    u32 generation,incarnation,selectionSerial,resolving,modes[ReloadSoundNative];
    bool retiring;
    void *selected,*playing;
    void* originalEnvelope[ReloadSoundNative+1];
    void* originalTime[ReloadSoundNative+1];
    void* activeEnvelope[ReloadSoundNative+1];
    void* activeTime[ReloadSoundNative+1];
    u32 pitchCaptured[ReloadSoundNative+1];
    float selectedRate;
};
static ReloadSoundCache reload_sounds[32];
static u32 reload_sound_serial;
static u32 reload_sound_next_serial(){
    if(!++reload_sound_serial)++reload_sound_serial;
    return reload_sound_serial;
}
struct ReloadSoundMute {
    ReloadSoundMute* previous;
    void* component;
    void* slots[2];
};
static ReloadSoundMute* reload_sound_mute;
static ReloadSoundMute* reload_sound_mute_for(void* component){
    for(auto* scope=reload_sound_mute;scope;scope=scope->previous)
        if(scope->component==component)return scope;
    return 0;
}
static void reload_sound_return_slots(ReloadSoundMute& scope){
    void* component=scope.component;
    if(!component)return;
    scope.component=0;
    auto** slots=(void**)((u8*)component+0x28);
    for(u32 i=0;i<2;++i)if(!slots[i])slots[i]=scope.slots[i];
}
static void reload_sound_return_slots(void* component){
    if(auto* mute=reload_sound_mute_for(component))reload_sound_return_slots(*mute);
}
static void reload_sound_silent_event(void* component,u32 state){
    // B420 chooses +28 or +2C, then advances its own audio state even
    // with no cue. Stop, destruction, and a new Start return this borrow.
    auto** slots=(void**)((u8*)component+0x28);
    ReloadSoundMute scope={reload_sound_mute,component,{slots[0],slots[1]}};
    reload_sound_mute=&scope;
    slots[0]=slots[1]=0;
    engine<EventMethod>(0x608470)(component,state);
    reload_sound_return_slots(scope);
    reload_sound_mute=scope.previous;
}
static ReloadSoundCache* reload_sound_find(void* component) {
    for(u32 i=0;i<32;i++)if(reload_sounds[i].component==component)return &reload_sounds[i];
    return 0;
}
static bool reload_sound_can_stop(void* sound){
    auto* module=static_cast<u8*>(ReloadSoundBackendModule());
    void* table=sound?field<void*>(sound,0):0;
    return module&&table==module+0x3b128&&field<void*>(table,0x34)==module+0x160d0;
}
static void reload_sound_bind(ReloadSoundCache* c,void* sound){
    *(void**)((u8*)c->component+0x28)=sound;
    // The native event owns the actual Play. Only remember our own handle
    // published to it, never the borrowed native cue.
    if(sound!=c->original)c->playing=sound;
}
static void reload_sound_restore(ReloadSoundCache* c,bool stopPlaying=true) {
    if(!c)return;
    void* playing=stopPlaying?c->playing:0;
    if(stopPlaying)c->playing=0;
    // Restore only our instance-owned overrides; never edit a SoundTemplate.
    for(u32 n=0;n<=ReloadSoundNative;n++)if(c->pitchCaptured[n]){
        void* sound=n<ReloadSoundNative?c->sounds[n]:c->original;
        if(c->activeEnvelope[n]&&ReloadSoundBackend(sound)&&field<void*>(sound,0x1c)==c->activeEnvelope[n]&&field<void*>(sound,0x20)==c->activeTime[n]){
            typedef void (__thiscall* SetPitch)(void*,void*,void*);
            method<SetPitch>(sound,0x4c)(sound,c->originalEnvelope[n],c->originalTime[n]);
        }
        // Capture belongs to this override, not to the lifetime of the cache.
        c->originalEnvelope[n]=c->originalTime[n]=c->activeEnvelope[n]=c->activeTime[n]=0;c->pitchCaptured[n]=0;
    }
    c->selected=0;c->selectedRate=1;c->selectionSerial=0;
    void* current=field<void*>(c->component,0x28);
    for(u32 i=0;i<ReloadSoundNative;i++)if(c->sounds[i]&&current==c->sounds[i]){
        *(void**)((u8*)c->component+0x28)=c->original;break;
    }
    // The cache is already returned. A reentrant Stop can now start a
    // different selection without an old restore writing back after it.
    if(playing&&reload_sound_can_stop(playing))method<VoidMethod>(playing,0x34)(playing);
}
// Mirror the verified 1.50 typed lookup/creation chain at 624a43..624ac5,
// but use the author's COMPLETE template name, never 624880's S_<weapon>_<tag>.
// This resolves a registered Sound template, not a WAV filename or a child walk.
static void* NativeSoundExplicit(void* owner,const char* name){
 if(!name||!name[0])return 0;
 void* manager=*engine<void**>(0xa08f5c);void* audio=*engine<void**>(0xa23dc0);
 if(!manager||!audio||!field<void*>(manager,0)||!field<void*>(audio,0)||
    !field<void*>(field<void*>(manager,0),0x30)||!field<void*>(field<void*>(audio,0),0x1c))return 0;
 typedef void (__thiscall* StringCreate)(void*,const char*);
 typedef void (__thiscall* StringDestroy)(void*);
 typedef void* (__thiscall* FindTyped)(void*,void*,u32);
 typedef u32 (__thiscall* Type)(void*);
 u32 text[7];(*engine<StringCreate*>(0x87f46c))(text,name);
 void* object=method<FindTyped>(manager,0x30)(manager,text,engine<u32>(0x985fd1));
 (*engine<StringDestroy*>(0x87f228))(text);
 if(!object||!field<void*>(object,0)||!field<void*>(field<void*>(object,0),0x10)||
    method<Type>(object,0x10)(object)!=engine<u32>(0x985fd1))return 0;
 typedef void* (__thiscall* Definition)(void*);
 void* soundTemplate=(u8*)object+0x60;void* table=field<void*>(soundTemplate,0);
 if(!table||!field<void*>(table,0x78))return 0;
 void* definition=method<Definition>(soundTemplate,0x78)(soundTemplate);
 if(!definition||!field<void*>(definition,0)||!field<void*>(field<void*>(definition,0),0xc))return 0;
 typedef const char* (__thiscall* Resource)(void*);
 const char* resource=method<Resource>(definition,0xc)(definition);if(!resource||!resource[0])return 0;
 typedef void* (__thiscall* Create)(void*,void*,void*);
 return method<Create>(audio,0x1c)(audio,definition,owner);
}
static void* ReloadSoundExplicit(void* weapon,const char* name){return weapon?NativeSoundExplicit(weapon,name):0;}
static int ReloadSoundProfile(void* weapon){
 void* component=weapon?field<void*>(weapon,0x1a4):0;
 return component?WeaponProfileBinding(weapon,field<void*>(component,4)):-1;
}
static bool reload_sound_resolve(ReloadSoundCache* c,u32 index,const WeaponProfile::Profile* profile){
    if(index>=ReloadSoundNative||index%WeaponProfile::SoundCount==WeaponProfile::SoundReloadEmpty||
       c->sounds[index]||(c->resolving&(1u<<index)))return true;
    const auto mode=c->modes[index];
    if(mode!=WeaponProfile::Explicit&&(mode!=WeaponProfile::Base||index>=ReloadSoundAlternateFirst))return true;
    const u32 incarnation=c->incarnation;
    void* component=c->component;
    void* weapon=c->weapon;
    c->resolving|=1u<<index;
    void* sound=0;
    if(mode==WeaponProfile::Explicit)sound=ReloadSoundExplicit(weapon,ReloadSoundReference(*profile,index).name);
    else {
        const char* tags[WeaponProfile::SoundCount]={"ACReloadNormal",nullptr,"ACReloadFast"};
        typedef void (__thiscall* StringCreate)(void*,const char*);
        typedef void (__thiscall* StringDestroy)(void*);
        typedef void* (__thiscall* MakeSound)(void*,void*,void*);
        u32 text[7];(*engine<StringCreate*>(0x87f46c))(text,tags[index]);
        sound=engine<MakeSound>(0x624a20)(field<void*>(weapon,0x14),text,weapon);
        (*engine<StringDestroy*>(0x87f228))(text);
    }
    if(sound&&c->incarnation==incarnation&&!c->retiring){
        typedef void (__thiscall* Provider)(void*,void*);
        method<Provider>(sound,0x3c)(sound,field<void*>(component,0x3c));
    }
    if(c->incarnation!=incarnation||c->retiring){
        if(sound)method<VoidMethod>(sound,4)(sound);
        return false;
    }
    c->resolving&=~(1u<<index);
    c->sounds[index]=sound;
    return true;
}
static ReloadSoundCache* reload_sound_create(void* component,void* weapon) {
    ReloadSoundCache* c=reload_sound_find(component);if(c)return c->weapon==weapon&&!c->retiring?c:0;
    int profileIndex=ReloadSoundProfile(weapon);
    if(WeaponProfileIndex(weapon)>=0&&profileIndex<0)return 0;
    for(u32 i=0;i<32;i++)if(!reload_sounds[i].component){c=&reload_sounds[i];break;}
    if(!c||!field<void*>(weapon,0x14))return 0;
    c->component=component;c->weapon=weapon;c->original=field<void*>(component,0x28);
    c->incarnation=reload_sound_next_serial();
    c->profileIndex=profileIndex;c->generation=profileIndex>=0?WeaponProfiles[profileIndex].generation:0;
    const auto* profile=profileIndex>=0?&WeaponProfiles[profileIndex].profile:0;
    for(u32 i=0;i<ReloadSoundNative;i++)
        c->modes[i]=profile?ReloadSoundReference(*profile,i).mode:WeaponProfile::Base;
    for(u32 i=0;i<ReloadSoundNative;i++)if(!reload_sound_resolve(c,i,profile))return 0;
    return c;
}
// Select dedicated sound when present; otherwise reuse the corresponding
// nonempty sound, finally the component's actual native reload sound.
static bool ReloadSoundPrepare(void* weapon,u32 profileSlot,u32 requested,u32 ordinaryIndex,float seconds,float soundSourceSeconds,float ordinarySeconds,float nativeSeconds,u32& selectedIndex,float& selectedRate,ReloadSoundReceipt& receipt){
 McxReloadAdmissionDebug.capabilityReason=711;
 if(profileSlot>=WeaponProfile::SoundCount||requested>ReloadSoundNative||ordinaryIndex>ReloadSoundNative)return false;
 int profileIndex=ReloadSoundProfile(weapon);if(profileIndex<0)return false;
 const WeaponProfile::Profile& profile=WeaponProfiles[profileIndex].profile;
 const bool alternate=requested>=ReloadSoundAlternateFirst&&requested<ReloadSoundNative;
 const auto& reference=ReloadSoundReference(profile,alternate?requested:profileSlot);
 void* component=weapon?field<void*>(weapon,0x190):0;
 // An explicit opt-out leaves native audio (including its pitch) intact. It
 // intentionally does not opt out of independently authored animation timing.
 if(reference.mode==WeaponProfile::Off){
  ReloadSoundCache* previous=component?reload_sound_find(component):0;
  if(previous&&previous->weapon==weapon)reload_sound_restore(previous);
  selectedIndex=ReloadSoundOff;selectedRate=1;McxReloadAdmissionDebug.capabilityReason=0;return true;
 }
 McxReloadAdmissionDebug.capabilityReason=701;
 if(!component||field<void*>(component,0)!=engine<void*>(0x8f5f30)||field<void*>(component,-4)!=weapon||!(seconds>0&&seconds<=60))return false;
 McxReloadAdmissionDebug.capabilityReason=702;
 ReloadSoundCache* c=reload_sound_find(component);
 const bool retry=c!=0;
 if(!c)c=reload_sound_create(component,weapon);
 if(!c||c->retiring||c->weapon!=weapon||c->profileIndex!=profileIndex||c->generation!=WeaponProfiles[profileIndex].generation)return false;
 if(!alternate&&reference.mode==WeaponProfile::Explicit)requested=profileSlot;
 u32 index=requested;
 // An earlier lookup may have run before the sound was registered.
 // Retry only the candidates for this accepted reload, not every cache slot.
 if(retry&&!reload_sound_resolve(c,index,&profile))return false;
 // Only omitted/Base slots may fall back. A failed explicit binding is an
 // admission failure, never a successful ordinary/native sound selection.
 if(index<ReloadSoundNative&&!c->sounds[index]){
  if(c->modes[index]==WeaponProfile::Explicit){McxReloadAdmissionDebug.capabilityReason=712;return false;}
  if(index==WeaponProfile::SoundReloadFast){
   index=ordinaryIndex;
   if(retry&&index!=requested&&!reload_sound_resolve(c,index,&profile))return false;
  }
 }
 if(index<ReloadSoundNative&&c->modes[index]==WeaponProfile::Off){
  reload_sound_restore(c);selectedIndex=ReloadSoundOff;selectedRate=1;McxReloadAdmissionDebug.capabilityReason=0;return true;
 }
 if(index<ReloadSoundNative&&!c->sounds[index]){
  if(c->modes[index]==WeaponProfile::Explicit){McxReloadAdmissionDebug.capabilityReason=712;return false;}
  index=ReloadSoundNative;
 }
 void* sound=index<ReloadSoundNative?c->sounds[index]:c->original;
 McxReloadAdmissionDebug.capabilityReason=703;
 if(!ReloadSoundBackend(sound))return false;
 McxReloadAdmissionDebug.capabilityReason=704;
 typedef void* (__thiscall* Definition)(void*);
 void* definition=method<Definition>(sound,0x70)(sound);if(!definition)return false;
 // A random multi-WAV/looping sound has no single deterministic duration.
 u32 begin=field<u32>(definition,0x7c),end=field<u32>(definition,0x80);
 if(!begin||end-begin!=4||field<u32>(definition,8)!=1)return false;
 McxReloadAdmissionDebug.capabilityReason=705;
 float basePitch=field<float>(definition,0x2c);if(!(basePitch>=.3f&&basePitch<=2.0f))return false;
 McxReloadAdmissionDebug.capabilityReason=706;
 // The envelope and time source form one owned override. Never revive stale
 // capture state or overwrite a newer owner that changed only its clock.
 bool active=c->activeEnvelope[index]!=0;
 void* currentEnvelope=field<void*>(sound,0x1c);void* currentTime=field<void*>(sound,0x20);
 if(active&&(!c->pitchCaptured[index]||currentEnvelope!=c->activeEnvelope[index]||currentTime!=c->activeTime[index]))return false;
 void* originalEnvelope=active?c->originalEnvelope[index]:currentEnvelope;
 void* originalTime=active?c->originalTime[index]:currentTime;
 void* original=originalEnvelope;
 if(!original){
  // The getter falls back to the template envelope. A varying authored curve
  // cannot guarantee a fixed speed and clamp-free timing, so retain native.
  typedef void* (__thiscall* TemplateEnvelope)(void*);
  original=method<TemplateEnvelope>(definition,0x44)(definition);
 }
 McxReloadAdmissionDebug.capabilityReason=707;if(original)return false;
 // Native WAVs may intentionally finish before the reload animation. Preserve
 // that silence ratio instead of stretching the file to fill the whole action.
 float source=index==ReloadSoundNative?nativeSeconds:index==requested?soundSourceSeconds:ordinarySeconds;
 McxReloadAdmissionDebug.capabilityReason=708;
 if(!ReloadTiming::Duration(source))return false;
 float rate=source/seconds;
 float effective=rate*basePitch;
 McxReloadAdmissionDebug.capabilityReason=709;
 if(!(rate>0&&effective>=.3f&&effective<=2.0f))return false;
 McxReloadAdmissionDebug.capabilityReason=710;
 ReloadPitchEnvelope* envelope=ReloadPitchIntern(0,rate);if(!envelope)return false;
 typedef void (__thiscall* SetPitch)(void*,void*,void*);
 c->originalEnvelope[index]=originalEnvelope;c->originalTime[index]=originalTime;c->pitchCaptured[index]=1;
 method<SetPitch>(sound,0x4c)(sound,envelope,originalTime);c->activeEnvelope[index]=envelope;c->activeTime[index]=originalTime;
 c->selected=sound;c->selectedRate=rate;selectedIndex=index;selectedRate=rate;
 c->selectionSerial=reload_sound_next_serial();
 receipt={component,c->selectionSerial};
 McxReloadDebug.soundComponent=(u32)component;McxReloadDebug.fastSoundHandle=(u32)sound;McxReloadAdmissionDebug.capabilityReason=0;return true;
}
static void ReloadSoundAbandon(const ReloadSoundReceipt& receipt){
 // The destructor clears the cache before destroying the component. Match
 // the prepared selection as well, so recycled addresses cannot restore a
 // newer override. Neither the current nor the retired weapon is needed.
 if(!receipt.component||!receipt.serial)return;
 ReloadSoundCache* c=reload_sound_find(receipt.component);
 if(c&&c->selectionSerial==receipt.serial)reload_sound_restore(c);
}
static void ReloadSoundAbandonCurrent(void* weapon){
 void* component=field<void*>(weapon,0x190);
 if(component)reload_sound_return_slots(component);
 ReloadSoundCache* c=component?reload_sound_find(component):0;
 if(c&&c->weapon==weapon)reload_sound_restore(c);
}
extern "C" void __fastcall ModernReloadSound(void* component,void*,u32 state) {
    if(state==2||reload_sound_mute_for(component)){
        engine<EventMethod>(0x608470)(component,state);return;
    }
    ReloadSoundCache* cache=reload_sound_find(component);
    if(cache&&cache->retiring){engine<EventMethod>(0x608470)(component,state);return;}
    void* actor=local_actor();void* w=actor?inspect_weapon(actor):0;
    void* a=reload_ammo(w);bool empty=false;
    bool fast=reload_fast_actor==actor&&reload_fast_weapon==w&&clock_ms()-reload_fast_at<350;
    bool owned=RuntimeConfig.modernReload&&a&&field<void*>(w,0x190)==component&&
        field<void*>(component,0)==engine<void*>(0x8f5f30)&&field<void*>(component,-4)==w;
    if(owned&&McxTacticalSoundTicket(component)){
        if(mcx_reload.soundIndex==ReloadSoundSilent){
            reload_sound_silent_event(component,state);return;
        }
        if(cache&&mcx_reload.audio.serial&&cache->selectionSerial==mcx_reload.audio.serial&&cache->selected){
            reload_sound_bind(cache,cache->selected);++McxReloadDebug.soundSelections;
        }else if(cache&&!mcx_reload.audio.serial)reload_sound_restore(cache);
        engine<EventMethod>(0x608470)(component,state);return;
    }
    // Select only at an accepted magazine reload.
    if(owned&&field<u32>(a,0x3c)==3&&reload_empty(a,empty)){
        ReloadTicketNative& t=ModernReloadState;ReloadPathNative path={0};
        bool ticket=t.actor==actor&&t.weapon==w&&t.ammo==a&&(field<u32>(a,0x20)==t.end || (t.applied&&field<u32>(a,0x20)==t.start+t.ticks));
        if(ticket){empty=t.empty!=0;fast=t.fast!=0;}
        bool supported=!empty&&(ticket||(WeaponProfileIndex(w)<0&&reload_path(w,empty,fast,path)));
        if(supported){
            const bool retry=cache!=0;
            if(!cache)cache=reload_sound_create(component,w);
            if(cache){
                const u32 slot=ReloadProfileSlot(fast);
                const u32 incarnation=cache->incarnation;
                const auto* profile=cache->profileIndex>=0?&WeaponProfiles[cache->profileIndex].profile:0;
                if(!retry||reload_sound_resolve(cache,slot,profile)){
                    void* selected=cache->sounds[slot];
                    reload_sound_restore(cache,cache->playing!=selected);
                    if(selected&&cache->incarnation==incarnation&&!cache->retiring&&!cache->selectionSerial){
                        cache->selectionSerial=reload_sound_next_serial();
                        reload_sound_bind(cache,selected);
                    }
                }
            }
        }else reload_sound_restore(cache);
    }else reload_sound_restore(cache);
    engine<EventMethod>(0x608470)(component,state);
}
static void reload_sound_retire_ticket(void* component){
    if(mcx_reload.audio.component==component)mcx_reload.audio={};
}
extern "C" void __fastcall ModernReloadSoundStop(void* component,void*) {
    reload_sound_return_slots(component);
    reload_sound_retire_ticket(component);
    ReloadSoundCache* c=reload_sound_find(component);
    const u32 incarnation=c?c->incarnation:0,serial=c?c->selectionSerial:0;
    // B420 stops the bound slots only when +49 is set. Let this path
    // handle its own cue, and explicitly stop an unbound old cue instead.
    if(c&&c->playing&&field<u8>(component,0x49)&&
       (field<void*>(component,0x28)==c->playing||field<void*>(component,0x2c)==c->playing))c->playing=0;
    engine<VoidMethod>(0x6087d0)(component);
    EquipmentDeploySoundCancel(component);
    if(c&&c->incarnation==incarnation&&c->selectionSerial==serial&&!c->retiring)reload_sound_restore(c);
}
extern "C" void __fastcall ModernReloadSoundDestroy(void* complete,void*) {
    void* component=(u8*)complete+0x10;
    reload_sound_return_slots(component);
    reload_sound_retire_ticket(component);
    ReloadSoundCache* c=reload_sound_find(component);
    if(c)c->retiring=true;
    EquipmentDeploySoundCancel(component);
    if(c){
        c->playing=0; // The destruction loop below stops all owned handles.
        reload_sound_restore(c);
        for(u32 i=0;i<ReloadSoundNative;i++)if(c->sounds[i]){
            void* sound=c->sounds[i];c->sounds[i]=0;
            method<VoidMethod>(sound,0x34)(sound);
            method<VoidMethod>(sound,4)(sound);
        }
    }
    engine<VoidMethod>(0x608160)(complete);
    if(c){*c={};c->profileIndex=-1;}
}
