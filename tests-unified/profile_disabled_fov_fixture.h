#pragma once
// Historical fixtures in this group do NOT exercise profile registration or
// MK47 admission. Keep the new dedicated path explicitly unavailable; current
// profile/current-context behavior is covered by mk47_aim_fov_u19.cpp instead.
#include "../work/native/action_core/WeaponProfileParser.h"
static u32 WeaponProfileSideZoomFovMilli(void*){return WeaponProfile::SideZoomFovUnconfigured;}
static int WeaponProfileContextIndex(void*){return -1;}
static bool WeaponProfileAimEnabled(void*,void*){return false;}
static bool McxProfileRejectedWeapon(void*){return false;}
