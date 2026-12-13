#pragma once
namespace WeaponProfile {
static const Reference& ExtraReference(const Profile& profile,Word declaration){
 return declaration<AlternateDeclarationStart?profile.inspect[declaration-InspectDeclarationStart]:profile.alternates[declaration-AlternateDeclarationStart];
}
template<class Lookup> static bool References(const Profile& profile,Lookup& lookup,Word& failedSlot,Word& failedVariant,bool checkCandidates=true){
 for(Word slot=0;slot<SlotCount;slot++){
  if(slot==Holster||NativeFireSlot(slot))continue;
  const Reference& ref=ActionSource(profile,slot);if(ref.mode!=Explicit)continue;
  if(ActionInherited(profile,slot))continue; // The same source slot is validated at its declaration.
  for(Word variant=0;variant<=ref.paired;variant++){
   const char* name=variant?ref.alt:ref.base;
   if(name[0]&&!lookup(slot==FirstDeploy,name)){failedSlot=slot;failedVariant=variant;return false;}
  }
 }
 if(checkCandidates)for(Word declaration=InspectDeclarationStart;declaration<DeclarationCount;declaration++){
  const Reference& ref=ExtraReference(profile,declaration);if(ref.mode!=Explicit)continue;
  // A direct inspect resource is checked against mounted files, not the Bundle table.
  if(declaration<AlternateDeclarationStart&&InspectBafName(ref.base))continue;
  for(Word variant=0;variant<=ref.paired;variant++){
   const char* name=variant?ref.alt:ref.base;
   if(name[0]&&!lookup(DeclarationSlot(declaration)==FirstDeploy,name)){failedSlot=declaration;failedVariant=variant;return false;}
  }
 }
 return true;
}
}
