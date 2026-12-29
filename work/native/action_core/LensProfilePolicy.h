#pragma once
#include "AmmoProfilePolicy.h"

namespace LensProfile {
static constexpr const unsigned& count=AmmoProfile::count;

static unsigned Lookup(const char* name,unsigned length){
 const auto match=AmmoProfile::FindWeapon(name,length);
 return match.source&&!match.conflict?match.source->settings.effects:bf2oe_lens_effect::Magnification;
}

// Per-weapon Lens.ThermalPalette(): WeaponProfile::LensThermalPaletteMode values,
// where LensThermalPaletteInherit(0) means "omit" or "fall back to the default".
// A missing, conflicting or unnamed template inherits as well.
static unsigned LookupThermalPalette(const char* name,unsigned length){
 if(!name||!length)return WeaponProfile::LensThermalPaletteInherit;
 const auto match=AmmoProfile::FindWeapon(name,length);
 return match.source&&!match.conflict?match.source->settings.thermalPalette:WeaponProfile::LensThermalPaletteInherit;
}

// Per-weapon Lens.FullScreenThermal(): 1 enables the full-screen thermal fallback.
// A missing, conflicting or unnamed template stays disabled as well.
static unsigned LookupFullScreenThermal(const char* name,unsigned length){
 if(!name||!length)return 0;
 const auto match=AmmoProfile::FindWeapon(name,length);
 return match.source&&!match.conflict?match.source->settings.thermalFullScreen:0;
}
}
