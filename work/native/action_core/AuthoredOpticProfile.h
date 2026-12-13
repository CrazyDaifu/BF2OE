#pragma once
#include "WeaponProfileParser.h"

namespace WeaponProfile {
struct AuthoredOptic {
 char names[2][sizeof(Reference::base)]; // Opening to BASE, then closing to ALT.
 SoundReference sounds[2];
 ActionFades fades[2];
 float lengths[2];

 bool Empty() const {return !names[0][0]||!names[1][0];}
};

inline bool ReadAuthoredOptic(const Profile& profile,AuthoredOptic& out){
 out={};
 const Reference& opening=profile.actions[OpticHipBase];
 const Reference& closing=profile.actions[OpticHipAlt];
 if(opening.mode!=Explicit||closing.mode!=Explicit||opening.paired||closing.paired||
    !opening.base[0]||!closing.base[0]||Equal(opening.base,closing.base))return false;
 for(Word i=0;i+1<sizeof(out.names[0])&&opening.base[i];++i)out.names[0][i]=opening.base[i];
 for(Word i=0;i+1<sizeof(out.names[1])&&closing.base[i];++i)out.names[1][i]=closing.base[i];
 out.sounds[0]=profile.opticSounds[1];
 out.sounds[1]=profile.opticSounds[0];
 out.fades[0]=profile.fades[OpticHipBase];
 out.fades[1]=profile.fades[OpticHipAlt];
 out.lengths[0]=profile.actionLengths[OpticHipBase];
 out.lengths[1]=profile.actionLengths[OpticHipAlt];
 return true;
}

inline bool SameAuthoredOptic(const AuthoredOptic& a,const AuthoredOptic& b){
 for(Word i=0;i<2;++i)
  if(!Equal(a.names[i],b.names[i])||a.sounds[i].mode!=b.sounds[i].mode||
     !Equal(a.sounds[i].name,b.sounds[i].name)||!SameActionFades(a.fades[i],b.fades[i])||
     a.lengths[i]!=b.lengths[i])return false;
 return true;
}
}
