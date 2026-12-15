#pragma once
#include "LensFovEpisode.h"
#include "LensFovPolicy.h"
// Value-only qualification shared by current movement and target entry. All fields
// are borrowed scalar values; this creates no history, camera or FOV ticket.
namespace LensMovementQualification {
inline unsigned bits(float v){union B{float f;unsigned u;}b;b.f=v;return b.u;}
inline float value(unsigned v){union B{float f;unsigned u;}b;b.u=v;return b.f;}
enum Source : unsigned {None=0,Dive=1,Slide=2};
struct Snapshot {Source source;unsigned active,engaged,player,actor,actorSerial,rawWasZero,rawTarget,percent,expectedTarget;};
inline bool same(const Snapshot&a,const Snapshot&b){return a.source==b.source&&a.active==b.active&&a.engaged==b.engaged&&a.player==b.player&&a.actor==b.actor&&a.actorSerial==b.actorSerial&&a.rawWasZero==b.rawWasZero&&a.rawTarget==b.rawTarget&&a.percent==b.percent&&a.expectedTarget==b.expectedTarget;}
// One checked lookup shared by action expansion and current-target entry.
// It returns the same factor/gain calculations as the accepted LP4 paths.
inline bool confirmedTargetGain(const LensFovEpisode::State& h,const LensFovEpisode::Identity& id,
                                const LensFovEpisode::Policy& p,unsigned target,float& a,float& gain){
 if(h.mode!=1||!id.level||!id.player||!id.actor||!id.weapon||!id.zoom||!id.templ)return false;
 for(unsigned i=0;i<4;++i){const auto& e=h.entries[i];
  if(e.qualification!=LensFovEpisode::Confirmed||!LensFovEpisode::same(e.id,id)||
     !LensFovEpisode::samePolicy(e.policy,p)||e.target!=target)continue;
  const float optical=value(e.target);
  return LensFovPolicy::angle(optical)&&LensFovPolicy::factor(value(p.scale),a)&&
    LensFovPolicy::magnification(value(p.nativeDefault),optical,a,gain)&&
    LensFovPolicy::thresholdQualified(gain,value(p.threshold));
 }
 return false;
}
inline bool exactOverlay(const LensFovEpisode::Identity& id,const Snapshot& s,float actual){
 if((s.source!=Dive&&s.source!=Slide)||!s.active||!s.engaged||s.rawWasZero||!s.percent||s.percent>50||
    s.player!=id.player||s.actor!=id.actor||s.actorSerial!=id.actorSerial||
    s.expectedTarget!=bits(actual)||s.expectedTarget==s.rawTarget)return false;
 return true;
}
inline bool permits(const LensFovEpisode::State& h,const LensFovEpisode::Identity& id,const LensFovEpisode::Policy& p,const Snapshot& s,float actual){
 float a,gain;return exactOverlay(id,s,actual)&&confirmedTargetGain(h,id,p,s.rawTarget,a,gain);
}
inline bool permitsAuthored(const LensFovEpisode::Identity& id,const LensFovEpisode::Policy& p,const Snapshot& s,float actual,unsigned authored){
 if(!authored||authored!=s.rawTarget||!exactOverlay(id,s,actual))return false;
 float a,gain;
 return LensFovPolicy::factor(value(p.scale),a)&&LensFovPolicy::magnification(value(p.nativeDefault),value(authored),a,gain)&&
     LensFovPolicy::thresholdQualified(gain,value(p.threshold));
}
// Event-free handoff: the current native target itself must be the exact
// Confirmed optical target and the current camera must still be converging
// between HIP and that target. No action latch, timeout, or old camera ticket.
inline bool permitsSettling(const LensFovEpisode::State& h,const LensFovEpisode::Identity& id,
                           const LensFovEpisode::Policy& p,float target,float current){
 if(!LensFovPolicy::angle(target)||!LensFovPolicy::angle(current)||
    !(target<current&&current<value(p.nativeDefault)))return false;
 float a,gain,currentGain;
 return confirmedTargetGain(h,id,p,bits(target),a,gain)&&
   LensFovPolicy::magnification(value(p.nativeDefault),current,a,currentGain)&&
   currentGain>1.0f&&currentGain<gain;
}

}
