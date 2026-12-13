#pragma once

// B420 creates these instances at 7F7A64. The assembler extends that
// allocation and routes its sole constructor call through this owner.
// Leave the resource and the existing 76-byte instance prefix intact.
struct WeaponActionInstanceFades {
    u32 mask;
    float fadeIn;
    float fadeOut;
    float fadeOutSource;
};
enum { WeaponActionRetimed=4,WeaponActionFreshInstance=0x80 };
static constexpr float WeaponActionPlaybackRateLimit=60000.0f;
static_assert(sizeof(WeaponActionInstanceFades)==16 && WeaponProfile::FadeIn==1 &&
              WeaponProfile::FadeOut==2 && WeaponActionRetimed==4 && WeaponActionFreshInstance==0x80,
              "B420 fade operands use the instance tail at 0x4c");

static WeaponActionInstanceFades& WeaponActionFadeState(void* instance) {
    return *reinterpret_cast<WeaponActionInstanceFades*>(static_cast<u8*>(instance)+0x4c);
}

static bool WeaponActionSetRateForLength(void* bundle,float seconds,float& rate){
    if(!(seconds>0&&seconds<=60)||!bundle||!rate||field<u8>(bundle,0x29))return false;
    const float source=field<float>(bundle,0x1c);
    if(!(source>0&&source<=60))return false;
    const float speed=source/seconds;
    if(!(speed>0&&speed<=WeaponActionPlaybackRateLimit))return false;
    rate=rate<0?-speed:speed;
    return true;
}

static void WeaponActionSetFades(void* instance,void* bundle,void* trigger,
                                 const WeaponProfile::ActionFades& fades,bool retimed=false) {
    if(!instance||field<void*>(instance,8)!=bundle||field<void*>(instance,0xc)!=trigger)return;
    auto& state=WeaponActionFadeState(instance);
    const u32 fresh=state.mask&WeaponActionFreshInstance;
    if(retimed){
        const float rate=field<float>(instance,0x38);
        const float speed=rate<0?-rate:rate;
        if(speed>0&&speed<=WeaponActionPlaybackRateLimit){
            const bool authoredOut=(fades.mask&WeaponProfile::FadeOut)!=0;
            state.fadeIn=(fades.mask&WeaponProfile::FadeIn)?fades.fadeIn:field<float>(bundle,0x20)/speed;
            state.fadeOutSource=authoredOut?fades.fadeOut*speed:field<float>(bundle,0x24);
            state.fadeOut=authoredOut?fades.fadeOut:state.fadeOutSource/speed;
            state.mask=fresh|WeaponProfile::FadeIn|WeaponProfile::FadeOut|WeaponActionRetimed;
            return;
        }
    }
    if(fades.mask&WeaponProfile::FadeIn)state.fadeIn=fades.fadeIn;
    if(fades.mask&WeaponProfile::FadeOut)state.fadeOut=fades.fadeOut;
    state.mask=fresh|fades.mask;
}

extern "C" void* __fastcall WeaponActionConstruct(void* instance,void*,void* bundle,void* trigger) {
    using Construct=void* (__thiscall*)(void*,void*,void*);
    WeaponActionFadeState(instance).mask=WeaponActionFreshInstance;
    return engine<Construct>(0x7fe390)(instance,bundle,trigger);
}

// Native Play can restart an existing instance by Bundle alone, retaining
// its old trigger. Clear the previous declaration before attaching a new one.
extern "C" void __fastcall WeaponActionPreparePlay(void* instance,void*,float start,float speed){
    using Prepare=void (__thiscall*)(void*,float,float);
    WeaponActionFadeState(instance).mask&=WeaponActionFreshInstance;
    engine<Prepare>(0x7fdf40)(instance,start,speed);
}

// Native compares the fade-out window to the source cursor, then integrates
// the blend weight in real update seconds. Keep those values separate.
extern "C" __declspec(naked) void WeaponActionFadeUpdate(){
    __asm {
        push ebp
        mov ebp,esp
        sub esp,10h
        push ebx
        push esi
        mov esi,ecx
        mov eax,[esi+8]
        mov ecx,[esi+4ch]
        mov edx,[eax+20h]
        test cl,1
        jz stock_in
        mov edx,[esi+50h]
        test cl,80h
        jz stock_in
        test edx,7fffffffh
        jz stock_in
        // Stock zero fade-in initializes this weight to full. Start a fresh
        // positive override at zero, leaving the weight of reused clips intact.
        mov dword ptr [esi+28h],0
    stock_in:
        test cl,80h
        jz initialized
        and byte ptr [esi+4ch],7fh
    initialized:
        mov [ebp-8],edx
        mov edx,[eax+24h]
        test cl,2
        jz stock_out
        mov edx,[esi+54h]
    stock_out:
        mov [ebp-10h],edx
        test cl,4
        jz fade_boundary
        mov edx,[esi+58h]
    fade_boundary:
        mov [ebp-0ch],edx
        push eax
        mov eax,fs:[30h]
        mov eax,[eax+8]
        add eax,03fe3cbh
        xchg eax,[esp]
        ret
    }
}

// Three native fade-out branches can return "finished" at zero contribution.
// A configured visual fade cannot retire an active finite clip before its
// native cursor reaches the end. Explicit stops still take the stock exit.
extern "C" __declspec(naked) void WeaponActionFadeOutEnd(){
    __asm {
        test byte ptr [esi+4ch],7
        jz stock_end
        cmp byte ptr [esi+34h],0
        je stock_end
        test dword ptr [esi+38h],7fffffffh
        jz stock_end
        mov edx,[esi+8]
        cmp byte ptr [edx+29h],0
        jne stock_end
        cmp byte ptr [edx+2bh],0
        jne stock_end
        cmp byte ptr [edx+2dh],0
        jne stock_end
        mov [esi+1ch],ebx
        mov [esi+28h],ebx
        mov al,1
        pop edi
        pop esi
        pop ebx
        mov esp,ebp
        pop ebp
        ret 8
    stock_end:
        push eax
        mov eax,fs:[30h]
        mov eax,[eax+8]
        add eax,03fe528h
        xchg eax,[esp]
        ret
    }
}
