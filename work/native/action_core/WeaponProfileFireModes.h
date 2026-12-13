#pragma once

static bool WeaponProfileFireMode(void* actor,bool global,unsigned overrides,
                                  unsigned AmmoProfile::Metadata::*policy){
    if(!overrides||!actor||actor!=local_actor()||field<void*>(actor,0x1f4)||
       !LocalInfantryAccess::aliveAndControlled(actor))return global;
    const u32 slot=field<u32>(actor,0x1e0);
    if(slot==0xffffffffu)return global;
    void* items=(u8*)actor+0x158;
    if(field<void*>(items,0)!=engine<void*>(0x8e7f50))return global;
    typedef void* (__thiscall* Selected)(void*,u32);
    void* item=method<Selected>(items,0x14)(items,slot);
    if(!item||(field<u8>(item,4)&1))return global;
    u32 length=0;
    const char* name=WeaponProfileTemplateName(item,length);
    const auto match=name?AmmoProfile::FindWeapon(name,length):AmmoProfile::Match{};
    const unsigned mode=match.source?match.source->settings.*policy:WeaponProfile::ToggleDefault;
    return mode==WeaponProfile::ToggleDefault?global:mode==WeaponProfile::ToggleOn;
}

static bool WeaponProfileSprintFireEnabled(void* actor){
    return WeaponProfileFireMode(actor,RuntimeConfig.sprintFireEnabled!=0,
                                 AmmoProfile::sprintFireOverrides,&AmmoProfile::Metadata::sprintFire);
}

static bool WeaponProfileJumpFireEnabled(void* actor){
    return WeaponProfileFireMode(actor,RuntimeConfig.jumpFireEnabled!=0,
                                 AmmoProfile::jumpFireOverrides,&AmmoProfile::Metadata::jumpFire);
}
