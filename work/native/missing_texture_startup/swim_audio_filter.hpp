#pragma once

// Add a direct filter to the native 3D voices on software and emulated EAX
// providers. Native EAX still owns obstruction and its auxiliary sends.
namespace bf2oe_swim_audio_filter {
constexpr DWORD SampleCall=0x138c6;
constexpr DWORD ReleaseCall=0x13ddd;
constexpr DWORD ContextDestroyCall=0x1160a;
constexpr DWORD Is3D=0x15610;
constexpr DWORD SourceI=0x463a8;
constexpr DWORD SourceF=0x463ac;
constexpr DWORD GetSourceF=0x463b8;
constexpr DWORD SourceRewind=0x463c8;
constexpr DWORD ContextDestroy=0x463f4;
constexpr DWORD EaxAvailable=0x46430;
constexpr DWORD OpenALModule=0x4641c;
constexpr int DirectFilter=0x20005;
constexpr int AuxiliarySendFilter=0x20006;
constexpr int MaxAuxiliarySends=0x20003;
constexpr int FilterType=0x8001;
constexpr int LowPass=1;
constexpr int LowPassGainHF=2;
constexpr int Gain=0x100a;
constexpr int MaxGain=0x100e;
constexpr int GainLimitSoft=0x200e;
constexpr float WorldGainHF=.0045f;
constexpr float VoiceGainHF=.0065f;
constexpr float MaxVoiceGain=1.75f;

using ContextGetter=void* (__cdecl*)();
using DeviceGetter=void* (__cdecl*)(void*);
using HasExtension=char (__cdecl*)(void*,const char*);
using Proc=void* (__cdecl*)(const char*);
using FilterNames=void (__cdecl*)(int,unsigned*);
using FilterDelete=void (__cdecl*)(int,const unsigned*);
using IsFilter=char (__cdecl*)(unsigned);
using FilterTypeSetter=void (__cdecl*)(unsigned,int,int);
using FilterValueSetter=void (__cdecl*)(unsigned,int,float);
using SourceSetter=void (__cdecl*)(unsigned,int,int);
using SourceSendSetter=void (__cdecl*)(unsigned,int,int,int,int);
using DeviceIntegerGetter=void (__cdecl*)(void*,int,int,int*);
using GetAlError=int (__cdecl*)();
using SourceFloatSetter=void (__cdecl*)(unsigned,int,float);
using SourceFloatGetter=void (__cdecl*)(unsigned,int,float*);
using AlHasExtension=char (__cdecl*)(const char*);
using AlFloatGetter=float (__cdecl*)(int);
using Rewind=void (__cdecl*)(unsigned);
using ContextDestroyer=void (__cdecl*)(void*);
using SourceIs3D=bool (__thiscall*)(void*);

struct Filter {unsigned name,revision;float level;};
struct Source {
    unsigned name,filter,revision;
    void* sound;
    bool send;
    float nativeGain,gain,nativeMaxGain,maxGain;
    bool boosted,raisedMax;
};
struct VoiceReverb {
    unsigned effect,slot;
    FilterDelete deleteEffects,deleteSlots;
    FilterValueSetter gain;
    SourceSendSetter sourceSend;
    GetAlError getError;
    float level;
    bool failed;
};
struct State {
    HMODULE backend;
    void* alContext;
    ContextGetter currentContext;
    DeviceGetter contextDevice;
    HasExtension hasExtension;
    Proc alProc;
    FilterNames genFilters;
    FilterDelete deleteFilters;
    IsFilter isFilter;
    FilterTypeSetter filteri;
    FilterValueSetter filterf;
    Filter world,voice;
    VoiceReverb reverb;
    unsigned sourceCount;
    float voiceLevel,voiceGainLimit;
    void *death,*breath;
    bool eax,emulatedEax;
    Source sources[256];
};

static State state;
static BYTE* frontend;
static FARPROC (WINAPI* findExport)(HMODULE,LPCSTR);
static void* checkError;

template<class T> static T slot(DWORD offset){return *reinterpret_cast<T*>(frontend+offset);}

static bool sameGain(float value,float expected){
    return value>=expected-.002f&&value<=expected+.002f;
}

static void restoreVoiceGain(const Source& source){
    if(!source.boosted&&!source.raisedMax)return;
    const auto get=slot<SourceFloatGetter>(GetSourceF);
    const auto set=slot<SourceFloatSetter>(SourceF);
    if(!get||!set)return;
    float current=-1.f;
    if(source.boosted){
        get(source.name,Gain,&current);
        if(sameGain(current,source.gain))set(source.name,Gain,source.nativeGain);
    }
    if(source.raisedMax){
        current=-1.f;
        get(source.name,MaxGain,&current);
        if(sameGain(current,source.maxGain))set(source.name,MaxGain,source.nativeMaxGain);
    }
}

static void boostVoiceGain(Source& source){
    const auto get=slot<SourceFloatGetter>(GetSourceF);
    const auto set=slot<SourceFloatSetter>(SourceF);
    if(!get||!set)return;
    float nativeGain=-1.f,currentMax=-1.f;
    get(source.name,Gain,&nativeGain);
    get(source.name,MaxGain,&currentMax);
    if(!(nativeGain>=0.f&&nativeGain<=1.f&&currentMax>=0.f&&currentMax<=MaxVoiceGain))return;

    // BF2 writes AL_GAIN before each sample hook. Keep its slider and gain
    // automation, and lift only the two identified local voices above it.
    const float nativeMax=source.raisedMax&&sameGain(currentMax,source.maxGain)?
        source.nativeMaxGain:currentMax;
    const float target=nativeGain*(1.f+state.voiceLevel);
    const float limit=nativeMax>=.999f&&state.voiceGainLimit>nativeMax?state.voiceGainLimit:nativeMax;
    const float applied=target<limit?target:limit;
    const float maxGain=applied>nativeMax?applied:nativeMax;
    if(!sameGain(currentMax,maxGain))set(source.name,MaxGain,maxGain);
    if(applied>nativeGain)set(source.name,Gain,applied);
    source.nativeGain=nativeGain;
    source.gain=applied;
    source.boosted=applied>nativeGain;
    source.nativeMaxGain=nativeMax;
    source.maxGain=maxGain;
    source.raisedMax=!sameGain(maxGain,nativeMax);
}

static void detachAt(unsigned index){
    const auto& source=state.sources[index];
    restoreVoiceGain(source);
    if(source.send)state.reverb.sourceSend(source.name,AuxiliarySendFilter,0,0,0);
    if(source.filter)slot<SourceSetter>(SourceI)(source.name,DirectFilter,0);
    state.sources[index]=state.sources[--state.sourceCount];
}

static unsigned findSource(unsigned source){
    unsigned index=0;
    while(index<state.sourceCount&&state.sources[index].name!=source)++index;
    return index;
}

static bool isVoice(void* sound){return sound&&(sound==state.death||sound==state.breath);}

static void forgetContext(){
    state.alContext=nullptr;
    state.world={};state.voice={};state.reverb={};state.sourceCount=0;
    state.voiceGainLimit=1.f;
    state.emulatedEax=false;
}

static bool bindContext(){
    const HMODULE module=slot<HMODULE>(OpenALModule);
    if(module!=state.backend){
        // BF2Audio destroys the provider context on a device/backend change.
        forgetContext();
        state.backend=module;
        state.currentContext=module?reinterpret_cast<ContextGetter>(findExport(module,"alcGetCurrentContext")):nullptr;
        state.contextDevice=module?reinterpret_cast<DeviceGetter>(findExport(module,"alcGetContextsDevice")):nullptr;
        state.hasExtension=module?reinterpret_cast<HasExtension>(findExport(module,"alcIsExtensionPresent")):nullptr;
        state.alProc=module?reinterpret_cast<Proc>(findExport(module,"alGetProcAddress")):nullptr;
    }
    if(!state.currentContext||!state.contextDevice||!state.hasExtension||!state.alProc)return false;
    void* current=state.currentContext();
    if(!current)return false;
    if(current!=state.alContext){
        forgetContext();
        state.alContext=current;
        state.genFilters=nullptr;state.deleteFilters=nullptr;state.isFilter=nullptr;
        state.filteri=nullptr;state.filterf=nullptr;
        const auto alHasExtension=reinterpret_cast<AlHasExtension>(findExport(module,"alIsExtensionPresent"));
        const auto alFloat=reinterpret_cast<AlFloatGetter>(findExport(module,"alGetFloat"));
        state.emulatedEax=alHasExtension&&alHasExtension("EAX3.0Emulated")&&!alHasExtension("EAX3.0");
        if(alHasExtension&&alFloat&&alHasExtension("AL_SOFT_gain_clamp_ex")){
            const float limit=alFloat(GainLimitSoft);
            if(limit>=1.f)state.voiceGainLimit=limit<MaxVoiceGain?limit:MaxVoiceGain;
        }
        void* device=state.contextDevice(current);
        if(device&&state.hasExtension(device,"ALC_EXT_EFX")){
            state.genFilters=reinterpret_cast<FilterNames>(state.alProc("alGenFilters"));
            state.deleteFilters=reinterpret_cast<FilterDelete>(state.alProc("alDeleteFilters"));
            state.isFilter=reinterpret_cast<IsFilter>(state.alProc("alIsFilter"));
            state.filteri=reinterpret_cast<FilterTypeSetter>(state.alProc("alFilteri"));
            state.filterf=reinterpret_cast<FilterValueSetter>(state.alProc("alFilterf"));
        }
    }
    return true;
}

static void setFilter(Filter& filter,float amount,float fullDepthGainHF,bool steep){
    if(!(amount>0.f)){
        if(filter.name)state.deleteFilters(1,&filter.name);
        filter={};
        return;
    }
    if(!filter.name){
        state.genFilters(1,&filter.name);
        if(!filter.name||!state.isFilter(filter.name)){filter={};return;}
        state.filteri(filter.name,FilterType,LowPass);
    }
    if(amount!=filter.level){
        const float dry=1.f-amount;
        const float squared=dry*dry;
        const float fraction=steep?squared*squared:dry;
        state.filterf(filter.name,LowPassGainHF,fullDepthGainHF+(1.f-fullDepthGainHF)*fraction);
        filter.level=amount;
        ++filter.revision;
    }
}

static void clearReverb(){
    auto& reverb=state.reverb;
    for(unsigned i=0;i<state.sourceCount;++i){
        auto& source=state.sources[i];
        if(!source.send)continue;
        reverb.sourceSend(source.name,AuxiliarySendFilter,0,0,0);
        source.send=false;
    }
    if(reverb.slot)reverb.deleteSlots(1,&reverb.slot);
    if(reverb.effect)reverb.deleteEffects(1,&reverb.effect);
    reverb.slot=reverb.effect=0;
    reverb.level=0.f;
}

static bool createReverb(){
    auto& reverb=state.reverb;
    const auto deviceInteger=reinterpret_cast<DeviceIntegerGetter>(findExport(state.backend,"alcGetIntegerv"));
    const auto genEffects=reinterpret_cast<FilterNames>(state.alProc("alGenEffects"));
    const auto genSlots=reinterpret_cast<FilterNames>(state.alProc("alGenAuxiliaryEffectSlots"));
    const auto effecti=reinterpret_cast<FilterTypeSetter>(state.alProc("alEffecti"));
    const auto effectf=reinterpret_cast<FilterValueSetter>(state.alProc("alEffectf"));
    const auto sloti=reinterpret_cast<FilterTypeSetter>(state.alProc("alAuxiliaryEffectSloti"));
    reverb.deleteEffects=reinterpret_cast<FilterDelete>(state.alProc("alDeleteEffects"));
    reverb.deleteSlots=reinterpret_cast<FilterDelete>(state.alProc("alDeleteAuxiliaryEffectSlots"));
    reverb.sourceSend=reinterpret_cast<SourceSendSetter>(state.alProc("alSource3i"));
    if(!reverb.sourceSend)reverb.sourceSend=reinterpret_cast<SourceSendSetter>(findExport(state.backend,"alSource3i"));
    reverb.gain=reinterpret_cast<FilterValueSetter>(state.alProc("alAuxiliaryEffectSlotf"));
    reverb.getError=reinterpret_cast<GetAlError>(findExport(state.backend,"alGetError"));
    if(!deviceInteger||!genEffects||!genSlots||!effecti||!effectf||!sloti||!reverb.deleteEffects||
       !reverb.deleteSlots||!reverb.sourceSend||!reverb.gain||!reverb.getError)return false;
    void* device=state.contextDevice(state.alContext);
    int maxSends=0;
    if(device)deviceInteger(device,MaxAuxiliarySends,1,&maxSends);
    if(maxSends<1)return false;

    genEffects(1,&reverb.effect);
    genSlots(1,&reverb.slot);
    const int createError=reverb.getError();
    if(!reverb.effect||!reverb.slot||createError)return false;
    effecti(reverb.effect,0x8001,1); // AL_EFFECT_TYPE / AL_EFFECT_REVERB
    effectf(reverb.effect,0x0001,.72f); // DENSITY
    effectf(reverb.effect,0x0002,.70f); // DIFFUSION
    effectf(reverb.effect,0x0003,.48f); // GAIN
    effectf(reverb.effect,0x0004,.07f); // GAINHF
    effectf(reverb.effect,0x0005,.28f); // DECAY_TIME
    effectf(reverb.effect,0x0006,.33f); // DECAY_HFRATIO
    effectf(reverb.effect,0x0007,.025f); // REFLECTIONS_GAIN
    effectf(reverb.effect,0x0008,.005f); // REFLECTIONS_DELAY
    effectf(reverb.effect,0x0009,.30f); // LATE_REVERB_GAIN
    effectf(reverb.effect,0x000a,.011f); // LATE_REVERB_DELAY
    effectf(reverb.effect,0x000b,.92f); // AIR_ABSORPTION_GAINHF
    sloti(reverb.slot,0x0001,reverb.effect); // AL_EFFECTSLOT_EFFECT
    return reverb.getError()==0;
}

static void setReverb(float amount){
    auto& reverb=state.reverb;
    if(!(amount>0.f)){
        if(reverb.slot)clearReverb();
        return;
    }
    if(reverb.failed)return;
    if(!reverb.slot&&!createReverb()){
        clearReverb();
        reverb.failed=true;
        return;
    }
    if(amount!=reverb.level){
        reverb.gain(reverb.slot,0x0002,.20f*amount); // AL_EFFECTSLOT_GAIN
        if(reverb.getError()){
            clearReverb();
            reverb.failed=true;
            return;
        }
        reverb.level=amount;
    }
}

static int mix(float amount,void* death,float deathAmount,void* breath){
    state.death=death;
    state.breath=breath;
    state.voiceLevel=(death||breath)?(deathAmount>amount?deathAmount:amount):0.f;
    if(!frontend)return 0;
    state.eax=slot<BYTE>(EaxAvailable)!=0;
    const float voiceLevel=state.voiceLevel;
    if(!state.sourceCount&&!state.world.name&&!state.voice.name&&!(amount>0.f)&&!(voiceLevel>0.f))return 0;
    if(!slot<SourceSetter>(SourceI)||!bindContext())return 0;
    const float worldLevel=state.eax&&!state.emulatedEax?0.f:amount;
    for(unsigned i=0;i<state.sourceCount;){
        const auto& source=state.sources[i];
        const bool voiceSource=isVoice(source.sound)&&voiceLevel>0.f;
        const bool worldSource=state.world.name&&source.filter==state.world.name&&worldLevel>0.f;
        if(!voiceSource&&!worldSource)
            detachAt(i);
        else ++i;
    }
    if(state.genFilters&&state.deleteFilters&&state.isFilter&&state.filteri&&state.filterf){
        setFilter(state.world,worldLevel,WorldGainHF,true);
        setFilter(state.voice,voiceLevel,VoiceGainHF,false);
    }
    setReverb(!state.eax&&state.voice.name?voiceLevel:0.f);
    return state.world.name?(state.eax?2:1):0;
}

static void __cdecl filterSample(void* sample){
    if(!sample||(!state.world.name&&!state.voiceLevel))return;
    const auto* data=static_cast<const BYTE*>(sample);
    const unsigned source=*reinterpret_cast<const unsigned*>(data+0x30);
    if(!source)return;
    void* sound=*reinterpret_cast<void* const*>(data+4);
    const bool special=isVoice(sound);
    const bool sameContext=state.currentContext&&state.currentContext()==state.alContext;
    if(!sameContext)return;
    unsigned index=findSource(source);
    const Filter* filter=nullptr;
    if(special&&state.voice.name)filter=&state.voice;
    else if(state.world.name&&reinterpret_cast<SourceIs3D>(frontend+Is3D)(sample))filter=&state.world;
    if(index<state.sourceCount&&state.sources[index].sound!=sound){
        detachAt(index);
        index=state.sourceCount;
    }
    if(!filter&&!special){
        if(index<state.sourceCount)detachAt(index);
        return;
    }
    if(index==sizeof(state.sources)/sizeof(state.sources[0]))return;
    if(index==state.sourceCount){state.sources[index]={source,0,0,sound,false};++state.sourceCount;}
    auto& receipt=state.sources[index];
    if(special)boostVoiceGain(receipt);
    if(filter&&(receipt.filter!=filter->name||receipt.revision!=filter->revision||state.eax)){
        // EFX copies the current settings into the source at the time of binding.
        slot<SourceSetter>(SourceI)(source,DirectFilter,filter->name);
        receipt.filter=filter->name;
        receipt.revision=filter->revision;
        receipt.sound=sound;
    }
    const bool wantSend=special&&state.reverb.slot!=0;
    if(receipt.send!=wantSend){
        if(wantSend)receipt.send=true;
        state.reverb.sourceSend(source,AuxiliarySendFilter,wantSend?state.reverb.slot:0,0,0);
        if(state.reverb.getError()){
            clearReverb();
            state.reverb.failed=true;
        }else receipt.send=wantSend;
    }
}

static __declspec(naked) void sampleHook(){
    __asm {
        push esi
        call filterSample
        add esp,4
        jmp dword ptr [checkError]
    }
}

static void __cdecl releaseHook(unsigned source){
    if(state.sourceCount&&state.currentContext()==state.alContext){
        const unsigned index=findSource(source);
        if(index<state.sourceCount)detachAt(index);
    }
    slot<Rewind>(SourceRewind)(source);
}

static void __cdecl contextDestroyHook(void* audioContext){
    if(state.alContext==audioContext){
        // The native destroy releases all objects from that context. Even if
        // the next one gets the same address, its source names are unrelated.
        forgetContext();
        state.death=state.breath=nullptr;state.voiceLevel=0.f;
    }
    slot<ContextDestroyer>(ContextDestroy)(audioContext);
}

static bool matches(const BYTE* bytes,const BYTE* expected,DWORD size){
    for(DWORD i=0;i<size;++i)if(bytes[i]!=expected[i])return false;
    return true;
}

struct Site {BYTE* address;DWORD size;BYTE patch[6],original[6];DWORD originalProtect;};
static void prepare(Site& site,BYTE* address,DWORD size,const void* hook){
    site.address=address;site.size=size;
    for(DWORD i=0;i<size;++i)site.original[i]=address[i];
    const DWORD displacement=reinterpret_cast<DWORD>(hook)-reinterpret_cast<DWORD>(address+5);
    site.patch[0]=0xe8;
    for(unsigned i=0;i<4;++i)site.patch[1+i]=static_cast<BYTE>(displacement>>(i*8));
    site.patch[5]=0x90;
}

static bool attach(HMODULE module,bf2oe_renderer_image::ReadRange readRange,
                   const bf2oe_missing_texture::PlatformOps& platform,
                   FARPROC (WINAPI* getProc)(HMODULE,LPCSTR)){
    auto* base=reinterpret_cast<BYTE*>(module);
    if(!base||!readRange(module,base+SampleCall,8)||
       !readRange(module,base+ReleaseCall-1,21)||!readRange(module,base+Is3D,15)||
       !readRange(module,base+ContextDestroyCall-1,10)||
       !readRange(module,base+SourceI,EaxAvailable-SourceI+1))return false;
    const BYTE sampleBytes[]={0xe8,0x95,0xf6,0xfe,0xff,0x83,0xc4,0x04};
    const BYTE releaseBefore[]={0x56,0xff,0x15};
    const BYTE releaseAfter[]={0x6a,0x00,0x68,0x09,0x10,0x00,0x00,0x56,0xff,0x15};
    const BYTE destroyBefore[]={0x50,0xff,0x15};
    const BYTE destroyAfter[]={0x83,0xc4,0x04};
    const BYTE is3dBytes[]={0x8b,0x49,0x04,0xe8,0x38,0x04,0x00,0x00,0x8b,0x10,0x8b,0xc8,0xff,0x62,0x6c};
    Site sites[3]{};
    prepare(sites[0],base+SampleCall,5,reinterpret_cast<const void*>(&sampleHook));
    prepare(sites[1],base+ReleaseCall,6,reinterpret_cast<const void*>(&releaseHook));
    prepare(sites[2],base+ContextDestroyCall,6,reinterpret_cast<const void*>(&contextDestroyHook));
    bool installed=frontend==base;
    for(const auto& site:sites)installed=installed&&matches(site.address,site.patch,site.size);
    if(installed)return true;
    if(!matches(base+SampleCall,sampleBytes,sizeof(sampleBytes))||
       !matches(base+ReleaseCall-1,releaseBefore,sizeof(releaseBefore))||
       !matches(base+ReleaseCall+6,releaseAfter,sizeof(releaseAfter))||
       !matches(base+ContextDestroyCall-1,destroyBefore,sizeof(destroyBefore))||
       !matches(base+ContextDestroyCall+6,destroyAfter,sizeof(destroyAfter))||
       !matches(base+Is3D,is3dBytes,sizeof(is3dBytes))||
       *reinterpret_cast<BYTE* const*>(base+ReleaseCall+2)!=base+SourceRewind||
       *reinterpret_cast<BYTE* const*>(base+ReleaseCall+16)!=base+SourceI||
       *reinterpret_cast<BYTE* const*>(base+ContextDestroyCall+2)!=base+ContextDestroy)return false;

    unsigned writable=0;
    DWORD ignored=0;
    for(auto& site:sites){
        if(!platform.VirtualProtect(site.address,site.size,PAGE_EXECUTE_READWRITE,&site.originalProtect))break;
        ++writable;
    }
    bool published=writable==sizeof(sites)/sizeof(sites[0]);
    if(published){
        frontend=base;findExport=getProc;checkError=base+0x2f60;
        state={};
        for(const auto& site:sites)for(DWORD i=0;i<site.size;++i)site.address[i]=site.patch[i];
        const auto process=platform.GetCurrentProcess();
        for(const auto& site:sites)if(!platform.FlushInstructionCache(process,site.address,site.size))published=false;
        if(!published){
            for(const auto& site:sites){
                for(DWORD i=0;i<site.size;++i)site.address[i]=site.original[i];
                platform.FlushInstructionCache(process,site.address,site.size);
            }
            frontend=nullptr;
        }
    }
    // The sample and release windows share an executable page.
    while(writable){
        const auto& site=sites[--writable];
        platform.VirtualProtect(site.address,site.size,site.originalProtect,&ignored);
    }
    return published;
}
}
