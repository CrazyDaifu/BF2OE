#pragma once
// These historical ordinary-weapon fixtures do not admit registered families.
// The production provider remains compiled, with its external registry, graph
// binding and selection adapters explicitly unavailable. Family admission and
// current generation are covered by slide_provider_independence_u493.cpp.
#include "../work/native/action_core/WeaponProfileParser.h"
#include "../work/native/action_core/WeaponProfileRegistration.h"
struct DisabledSlideProfileRecord {WeaponProfile::Profile profile;u32 generation;};
static DisabledSlideProfileRecord WeaponProfiles[WeaponProfileCount]={};
static int WeaponProfileIndex(void*){return -1;}
static int WeaponProfileBinding(void*,void*){return -1;}
static void* WeaponProfileBundle(void*,u32,u32,const char*){return 0;}
static bool aim_mode_contract_impl(void*,AimModeContract&,bool){return false;}
static bool mcx_template(void*){return false;}
