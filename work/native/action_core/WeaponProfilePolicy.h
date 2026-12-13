#pragma once
#include "WeaponProfileRegistration.h"
namespace WeaponProfile {
static bool Supported(Word index,const Profile& p,Word& failedSlot){
 failedSlot=SlotCount;
 if(index>=WeaponProfileCount)return false;
 // Retained enum position is not a public action capability. Generic holster
 // owns its display motion independently of weapon references.
 if(p.actions[Holster].mode!=Base){failedSlot=Holster;return false;}
 const WeaponProfileRegistration& registration=WeaponProfileRegistrations[index];
 if(index==WeaponProfileIdMcx&&registration.adapter==WeaponProfileAdapterMcxPrivate)return true;
 if(index!=WeaponProfileIdMk47||registration.adapter!=WeaponProfileAdapterMk47Native)return false;
 for(Word i=0;i<2;i++)if(p.opticSounds[i].mode==Explicit){failedSlot=i==0?OpticHipAlt:OpticHipBase;return false;}
 for(Word slot=0;slot<SlotCount;slot++){
  if(slot==Holster||NativeFireSlot(slot))continue;
  const Reference& ref=p.actions[slot];if(ref.mode!=Explicit)continue;
  bool supported=slot==Deploy||slot==FirstDeploy||(slot>=IdleHip&&slot<=MoveSide)||slot==MainIn||slot==SideIn||slot==MainToSide||(slot>=ReloadNormal&&slot<=ReloadFast);
  if(!supported||ref.paired){failedSlot=slot;return false;}
 }
 for(Word i=0;i<AlternateCount;i++)if(p.alternates[i].mode==Explicit&&(p.alternates[i].paired||AlternateActions[i].slot>=OpticHipAlt)){
  failedSlot=AlternateDeclarationStart+i;return false;
 }
 return true;
}
}
