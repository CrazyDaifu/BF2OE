#pragma once
#include "WeaponProfileParser.h"
#include "AmmoProfilePolicy.h"
#include "LensProfilePolicy.h"
#include "WeaponProfileRegistration.h"
// Registered source graphs only; metadata does not enable new adapters.
// Metadata lives for one observed graph-load generation; no per-frame I/O.
struct WeaponProfileRecord {WeaponProfile::Profile profile;unsigned int status,generation,issued,validated;void* factory;};
static WeaponProfileRecord WeaponProfiles[WeaponProfileCount];
#define McxWeaponProfile (WeaponProfiles[WeaponProfileIdMcx].profile)
#define McxWeaponProfileStatus (WeaponProfiles[WeaponProfileIdMcx].status)
#define McxWeaponProfileGeneration (WeaponProfiles[WeaponProfileIdMcx].generation)
struct WeaponProfileDebugData {unsigned int index,generation,status,reason,reads,missing,accepted,rejected,resolved,off,lastSlot;};
extern "C" __declspec(dllexport) WeaponProfileDebugData WeaponProfileDebug={0};
// Companion diagnostic, preserving the existing counter layout.
struct WeaponProfileLocationData {unsigned int stage,byteOffset,line,column,slot,variant;};
extern "C" __declspec(dllexport) WeaponProfileLocationData WeaponProfileLocation={0};
static void WeaponProfileInvalidate(unsigned int index){
 if(index>=WeaponProfileCount)return;
 WeaponProfileLocation=WeaponProfileLocationData();
 WeaponProfileRecord& r=WeaponProfiles[index];++r.generation;if(!r.generation)++r.generation;r.status=r.issued=r.validated=0;r.factory=0;
 WeaponProfileDebug.index=index;WeaponProfileDebug.generation=r.generation;WeaponProfileDebug.status=0;WeaponProfileDebug.reason=0;
}
static bool WeaponProfileReject(unsigned int index,unsigned int why){if(index>=WeaponProfileCount)return false;WeaponProfiles[index].status=2;WeaponProfiles[index].issued=0;WeaponProfiles[index].factory=0;WeaponProfileDebug.index=index;WeaponProfileDebug.status=2;WeaponProfileDebug.reason=why;++WeaponProfileDebug.rejected;return false;}
