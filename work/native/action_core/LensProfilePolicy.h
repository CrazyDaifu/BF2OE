#pragma once
#include "AmmoProfilePolicy.h"

namespace LensProfile {
static constexpr const unsigned& count=AmmoProfile::count;

static unsigned Lookup(const char* name,unsigned length){
 const auto match=AmmoProfile::FindWeapon(name,length);
 return match.source&&!match.conflict?match.source->settings.effects:bf2oe_lens_effect::Magnification;
}
}
