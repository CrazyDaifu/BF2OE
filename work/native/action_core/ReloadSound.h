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
 return imageSize==0x55000||imageSize==0x4d000||imageSize==0x67000?module:0;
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
    u32 generation,selectionSerial,modes[ReloadSoundNative];
    void* selected;
    void* originalEnvelope[ReloadSoundNative+1];
    void* originalTime[ReloadSoundNative+1];
    void* activeEnvelope[ReloadSoundNative+1];
    void* activeTime[ReloadSoundNative+1];
    u32 pitchCaptured[ReloadSoundNative+1];
    float selectedRate;
};
static ReloadSoundCache reload_sounds[32];
static u32 reload_sound_serial;
static ReloadSoundCache* reload_sound_find(void* component) {
    for(u32 i=0;i<32;i++)if(reload_sounds[i].component==component)return &reload_sounds[i];
    return 0;
}
static void reload_sound_restore(ReloadSoundCache* c) {
    if(!c)return;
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
static ReloadSoundCache* reload_sound_create(void* component,void* weapon) {
    ReloadSoundCache* c=reload_sound_find(component);if(c)return c->weapon==weapon?c:0;
    int profileIndex=ReloadSoundProfile(weapon);
    if(WeaponProfileIndex(weapon)>=0&&profileIndex<0)return 0;
    for(u32 i=0;i<32;i++)if(!reload_sounds[i].component){c=&reload_sounds[i];break;}
    if(!c)return 0;
    void* objectTemplate=field<void*>(weapon,0x14);if(!objectTemplate)return 0;
    c->component=component;c->weapon=weapon;c->original=field<void*>(component,0x28);
    c->profileIndex=profileIndex;c->generation=profileIndex>=0?WeaponProfiles[profileIndex].generation:0;
    const char* tags[WeaponProfile::SoundCount]={"ACReloadNormal",nullptr,"ACReloadFast"};
    typedef void (__thiscall* StringCreate)(void*,const char*);
    typedef void (__thiscall* StringDestroy)(void*);
    typedef void* (__thiscall* MakeSound)(void*,void*,void*);
    typedef void (__thiscall* Provider)(void*,void*);
    const auto* profile=profileIndex>=0?&WeaponProfiles[profileIndex].profile:0;
    for(u32 i=0;i<ReloadSoundNative;i++){
        if(i%WeaponProfile::SoundCount==WeaponProfile::SoundReloadEmpty)continue; // retired slot
        const bool alternate=i>=ReloadSoundAlternateFirst;
        const auto* reference=profile?&ReloadSoundReference(*profile,i):0;
        c->modes[i]=reference?reference->mode:WeaponProfile::Base;
        if(c->modes[i]==WeaponProfile::Explicit)c->sounds[i]=ReloadSoundExplicit(weapon,reference->name);
        else if(!alternate&&c->modes[i]==WeaponProfile::Base){
            u32 text[7];(*engine<StringCreate*>(0x87f46c))(text,tags[i]);
            c->sounds[i]=engine<MakeSound>(0x624a20)(objectTemplate,text,weapon);
            (*engine<StringDestroy*>(0x87f228))(text);
        }
        if(c->sounds[i])method<Provider>(c->sounds[i],0x3c)(c->sounds[i],field<void*>(component,0x3c));
    }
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
 ReloadSoundCache* c=reload_sound_find(component);if(!c)c=reload_sound_create(component,weapon);
 if(!c||c->weapon!=weapon||c->profileIndex!=profileIndex||c->generation!=WeaponProfiles[profileIndex].generation)return false;
 if(!alternate&&reference.mode==WeaponProfile::Explicit)requested=profileSlot;
 u32 index=requested;
 // Only omitted/Base slots may fall back. A failed explicit binding is an
 // admission failure, never a successful ordinary/native sound selection.
 if(index<ReloadSoundNative&&!c->sounds[index]){
  if(c->modes[index]==WeaponProfile::Explicit){McxReloadAdmissionDebug.capabilityReason=712;return false;}
  if(index==WeaponProfile::SoundReloadFast)index=ordinaryIndex;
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
 if(!++reload_sound_serial)++reload_sound_serial;
 c->selectionSerial=reload_sound_serial;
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
 ReloadSoundCache* c=component?reload_sound_find(component):0;
 if(c&&c->weapon==weapon)reload_sound_restore(c);
}
extern "C" void __fastcall ModernReloadSound(void* component,void*,u32 state) {
    ReloadSoundCache* cache=reload_sound_find(component);
    void* actor=local_actor();void* w=actor?inspect_weapon(actor):0;
    void* a=reload_ammo(w);bool empty=false;
    bool fast=reload_fast_actor==actor&&reload_fast_weapon==w&&clock_ms()-reload_fast_at<350;
    bool owned=RuntimeConfig.modernReload&&a&&field<void*>(w,0x190)==component&&
        field<void*>(component,0)==engine<void*>(0x8f5f30)&&field<void*>(component,-4)==w;
    if(McxTacticalSoundTicket(component)&&state!=2){
        if(cache&&cache->selected){
            *(void**)((u8*)component+0x28)=cache->selected;++McxReloadDebug.soundSelections;
        }else reload_sound_restore(cache);
        engine<EventMethod>(0x608470)(component,state);return;
    }
    // Native pending state 2 is silent. Select only at an accepted magazine reload.
    if(owned&&state!=2&&field<u32>(a,0x3c)==3&&reload_empty(a,empty)){
        ReloadTicketNative& t=ModernReloadState;ReloadPathNative path={0};
        bool ticket=t.actor==actor&&t.weapon==w&&t.ammo==a&&(field<u32>(a,0x20)==t.end || (t.applied&&field<u32>(a,0x20)==t.start+t.ticks));
        if(ticket){empty=t.empty!=0;fast=t.fast!=0;}
        bool supported=!empty&&(ticket||(WeaponProfileIndex(w)<0&&reload_path(w,empty,fast,path)));
        if(supported){
            if(!cache)cache=reload_sound_create(component,w);
            if(cache){
                reload_sound_restore(cache);
                void* selected=cache->sounds[ReloadProfileSlot(fast)];
                if(selected)*(void**)((u8*)component+0x28)=selected;
            }
        }else reload_sound_restore(cache);
    }else if(state!=2)reload_sound_restore(cache);
    engine<EventMethod>(0x608470)(component,state);
}
extern "C" void __fastcall ModernReloadSoundStop(void* component,void*) {
    // The engine stops the selected handle before its original binding is restored.
    engine<VoidMethod>(0x6087d0)(component);
    EquipmentDeploySoundCancel(component);
    reload_sound_restore(reload_sound_find(component));
}
extern "C" void __fastcall ModernReloadSoundDestroy(void* complete,void*) {
    void* component=(u8*)complete+0x10;
    EquipmentDeploySoundCancel(component);
    ReloadSoundCache* c=reload_sound_find(component);
    if(c){
        reload_sound_restore(c);
        for(u32 i=0;i<ReloadSoundNative;i++)if(c->sounds[i]){
            method<VoidMethod>(c->sounds[i],0x34)(c->sounds[i]);
            method<VoidMethod>(c->sounds[i],4)(c->sounds[i]);c->sounds[i]=0;
        }
        c->component=0;c->weapon=0;c->original=0;c->selected=0;c->profileIndex=-1;c->generation=0;
        for(u32 i=0;i<ReloadSoundNative;i++)c->modes[i]=WeaponProfile::Base;
    }
    engine<VoidMethod>(0x608160)(complete);
}
