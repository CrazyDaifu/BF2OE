#pragma once

namespace HandheldLaserLifetime {

static bool isLaserBundle(void* bundle) {
    void* definition=field<void*>(bundle,0x14);
    if(!definition||!field<u8>(definition,0x3c4)||
       field<u32>(definition,0x3e8)||field<u32>(definition,0x3ec)||
       !(field<float>(definition,0x388)<0.0f)||
       method<IntMethod>(definition,0x10)(definition)!=*engine<u32*>(0x91c1e4))
        return false;
    u32 length=0;
    const char* name=WeaponProfileTemplateName(bundle,length);
    const char marker[]="e_laser+";
    if(!name||length!=sizeof(marker)-1)return false;
    for(u32 i=0;i<length;++i) {
        const char c=name[i];
        if((c>='A'&&c<='Z'?c+('a'-'A'):c)!=marker[i])return false;
    }
    return true;
}

static bool isFirearm(void* parent) {
    if(!parent)return false;
    typedef void* (__thiscall* Query)(void*,u32);
    return method<Query>(parent,0xc)(parent,*engine<u32*>(0x91c3dc))==(u8*)parent+0x170;
}

static bool isHeldLocally(void* weapon) {
    if(!field<u8>(weapon,0x1cc))return false;
    void* actor=local_actor();
    return actor&&LocalInfantryAccess::aliveAndControlled(actor)&&inspect_weapon(actor)==weapon;
}

}

extern "C" void __cdecl HandheldLaserBeforeUpdate(void* bundle,u32 flags) {
    using namespace HandheldLaserLifetime;
    if(flags&4)return;
    void* weapon=field<void*>(bundle,0x28);
    if(field<float>(bundle,0x164)!=-1.0f||!isLaserBundle(bundle)||!isFirearm(weapon))return;
    // Consume BF2's queued creation message only for this persistent effect.
    // Use the existing keepUpdating flag so a stowed weapon can start again when selected.
    *((u8*)bundle+0x15c)=0;
    *((u8*)bundle+0x15d)=1;
    const bool hasInstances=field<void*>(bundle,0x174)!=field<void*>(bundle,0x178);
    if(isHeldLocally(weapon)) {
        if(!hasInstances) {
            typedef void (__thiscall* Message)(void*,u32,void*,bool);
            engine<Message>(0x643140)(bundle,64,0,false);
        }
    }else if(hasInstances) {
        typedef void (__thiscall* Stop)(void*);
        engine<Stop>(0x642bc0)(bundle);
    }
}

extern "C" void __cdecl HandheldLaserBeforeRemove(void* bundle) {
    void** begin=field<void**>(bundle,0x174);
    void** end=field<void**>(bundle,0x178);
    if(begin==end||!field<u8>(bundle,0x15d)||!HandheldLaserLifetime::isLaserBundle(bundle))return;
    // The particle manager normally leaves detached sprites to expire. Clear
    // only instances that still point to this bundle's IEffectController.
    typedef void* (__thiscall* Owner)(void*);
    typedef void (__thiscall* Clear)(void*);
    for(void** at=begin;at!=end;++at) {
        void* instance=*at;
        if(method<Owner>(instance,0xc4)(instance)==(u8*)bundle+0x158)
            method<Clear>(instance,0x08)(instance);
    }
}

extern "C" __declspec(naked) void HandheldLaserUpdateHook() {
    __asm {
        pushfd
        pushad
        push dword ptr [esp+44]
        push ecx
        call HandheldLaserBeforeUpdate
        add esp,8
        popad
        popfd
        push ebp
        mov ebp,esp
        push ecx
        push ecx
        mov ecx,fs:[30h]
        mov ecx,[ecx+8]
        lea ecx,[ecx+243408h]
        xchg ecx,[esp]
        test byte ptr [ebp+0ch],4
        ret
    }
}

extern "C" __declspec(naked) void HandheldLaserRemoveHook() {
    __asm {
        pushfd
        pushad
        push ecx
        call HandheldLaserBeforeRemove
        add esp,4
        popad
        popfd
        push ebp
        mov ebp,esp
        sub esp,1ch
        push ecx
        mov ecx,fs:[30h]
        mov ecx,[ecx+8]
        lea ecx,[ecx+242b46h]
        xchg ecx,[esp]
        ret
    }
}
