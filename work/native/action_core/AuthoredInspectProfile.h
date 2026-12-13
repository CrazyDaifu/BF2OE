#pragma once
#include "WeaponProfileParser.h"

namespace WeaponProfile {
struct AuthoredInspect {
 char names[InspectCount][sizeof(Reference::base)];
 SoundReference sounds[InspectCount];
 float length[InspectCount]; // Seconds, or zero for the selected resource's default.
 ActionFades fades[InspectCount];

 bool Empty() const {
  for(const auto& name:names)if(name[0])return false;
  return true;
 }
};

inline bool ReadAuthoredInspect(const Profile& profile,AuthoredInspect& out){
 out={};
 for(Word i=0;i<InspectCount;++i){
  const Reference& ref=profile.inspect[i];
  if(ref.mode!=Explicit||ref.paired||!ref.base[0])continue;
  for(Word j=0;j+1<sizeof(out.names[i])&&ref.base[j];++j)out.names[i][j]=ref.base[j];
  out.sounds[i]=profile.inspectSounds[i];
  out.length[i]=profile.actionLengths[InspectDeclarationStart+i];
  out.fades[i]=profile.fades[InspectDeclarationStart+i];
 }
 return !out.Empty();
}

inline bool SameAuthoredInspect(const AuthoredInspect& a,const AuthoredInspect& b){
 for(Word i=0;i<InspectCount;++i)
  if(!Equal(a.names[i],b.names[i])||a.sounds[i].mode!=b.sounds[i].mode||
      !Equal(a.sounds[i].name,b.sounds[i].name)||a.length[i]!=b.length[i]||
      !SameActionFades(a.fades[i],b.fades[i]))return false;
 return true;
}
}
