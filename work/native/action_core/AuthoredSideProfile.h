#pragma once
#include "WeaponProfileParser.h"

namespace WeaponProfile {
enum AuthoredSideSlot { AuthoredSideIdle, AuthoredSideIn, AuthoredSideTransition, AuthoredSideCount };

struct AuthoredSide {
 char names[AuthoredSideCount][sizeof(Reference::base)];
 ActionPlayback playback[AuthoredSideCount];

 bool Empty() const {
  return !names[AuthoredSideIdle][0]&&!names[AuthoredSideIn][0]&&!names[AuthoredSideTransition][0];
 }
};

inline bool ReadAuthoredSide(const Profile& profile,AuthoredSide& out){
 out={};
 if(profile.actions[SideIn].mode==Off||profile.actions[MainToSide].mode==Off)return false;
 const Slot slots[AuthoredSideCount]={IdleSide,SideIn,MainToSide};
 for(const Slot slot:slots){
  const Reference& ref=profile.actions[slot];
  if(ref.mode==Explicit&&(ref.paired||!ref.base[0]))return false;
 }
 for(Word i=0;i<AuthoredSideCount;++i){
  const Reference& ref=profile.actions[slots[i]];
  if(ref.mode!=Explicit)continue;
  for(Word n=0;n+1<sizeof(out.names[i])&&ref.base[n];++n)out.names[i][n]=ref.base[n];
  out.playback[i]=PlaybackSettings(profile,slots[i]);
 }
 return !out.Empty();
}

inline bool SameAuthoredSide(const AuthoredSide& a,const AuthoredSide& b){
 for(Word i=0;i<AuthoredSideCount;++i)
  if(!Equal(a.names[i],b.names[i])||a.playback[i].seconds!=b.playback[i].seconds||
     !SameActionFades(a.playback[i].fades,b.playback[i].fades))return false;
 return true;
}
}
