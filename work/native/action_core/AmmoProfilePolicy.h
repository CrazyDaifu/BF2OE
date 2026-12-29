#pragma once
#include "WeaponProfileParser.h"
#include "AuthoredSideProfile.h"
#include "AuthoredInspectProfile.h"
#include "AuthoredOpticProfile.h"
#include "../../../lens-mvp/source/lens_effect_policy.hpp"

// Bounded metadata shared by the per-weapon consumers. A source is a
// mounted configuration path; a weapon is the live ObjectTemplate name.
namespace AmmoProfile {
static constexpr unsigned PathBytes=192;
static constexpr unsigned Limit=512;
static constexpr char HandheldRoot[]="Objects/Weapons/Handheld/";
static constexpr char ProfileDirectory[]="/BF2OE/";
static bool Same(const char* a,const char* b){return WeaponProfile::EqualCommand(a,b);}
static bool Slash(char c){return c=='/'||c=='\\';}
static bool DirectoryChar(char c){
 return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-';
}
static bool TakePrefix(const char*& source,const char* prefix){
 const char* end=source;
 for(;*prefix;++prefix,++end){
  char c=Slash(*end)?'/':*end;
  if(WeaponProfile::Fold(c)!=WeaponProfile::Fold(*prefix))return false;
 }
 source=end;
 return true;
}
static unsigned WriteHandheldDirectory(char* path,const char* directory,unsigned length){
 unsigned n=0;
 for(const char* s=HandheldRoot;*s;++s)path[n++]=*s;
 for(unsigned i=0;i<length;++i)path[n++]=directory[i];
 return n;
}
static bool ScriptName(const char* name,unsigned length){
 if(!length)return false;
 for(unsigned i=0;i<length;++i){
  const char c=name[i];
  if(Slash(c)||c==':'||static_cast<unsigned char>(c)<33u||
     (c=='.'&&i+1<length&&name[i+1]=='.'))return false;
 }
 return true;
}
static bool WriteIni(const char* directory,unsigned length,const char* stem,unsigned stemLength,char* output){
 constexpr char extension[]=".ini";
 if(!ScriptName(stem,stemLength)||
    sizeof(HandheldRoot)-1+length+sizeof(ProfileDirectory)-1+stemLength+sizeof(extension)>PathBytes)return false;
 unsigned n=WriteHandheldDirectory(output,directory,length);
 for(const char* s=ProfileDirectory;*s;++s)output[n++]=*s;
 for(unsigned i=0;i<stemLength;++i)output[n++]=stem[i];
 for(unsigned i=0;i<sizeof(extension);++i)output[n++]=extension[i];
 return true;
}

// Only the native .tweak or its same-stem .con wrapper can select an INI.
static bool Path(const char* source,char* ini,char* native=nullptr){
 ini[0]=0;
 if(!source)return false;
 unsigned size=0;
 while(size<PathBytes&&source[size])++size;
 if(size==PathBytes)return false;
 const char* path=source;
 if(Slash(*path))++path;
 TakePrefix(path,"Objects/");
 if(!TakePrefix(path,"Weapons/Handheld/"))return false;
 unsigned length=0;
 while(length<95&&DirectoryChar(path[length]))++length;
 if(!length||!Slash(path[length]))return false;
 const char* name=path+length+1;
 const unsigned nameLength=size-static_cast<unsigned>(name-source);
 if(nameLength<5||!ScriptName(name,nameLength))return false;
 unsigned stemLength=0;
 if(Same(name+nameLength-4,".con"))stemLength=nameLength-4;
 else if(nameLength>6&&Same(name+nameLength-6,".tweak"))stemLength=nameLength-6;
 else return false;
 if(!WriteIni(path,length,name,stemLength,ini))return false;
 if(native){
  // The native path is shorter than this INI path, even when a wrapper
  // changes its extension from .con to .tweak during identity resolution.
  unsigned n=WriteHandheldDirectory(native,path,length);
  native[n++]='/';
  for(unsigned i=0;i<=nameLength;++i)native[n++]=name[i];
 }
 return true;
}

static bool Eligible(bool global,unsigned mode,unsigned capacity,unsigned threshold,unsigned maximum){
 if(!global||!capacity||capacity>10000||mode==WeaponProfile::ChamberOff)return false;
 if(mode==WeaponProfile::ChamberOn)return true;
 if(threshold>1000)threshold=6;
 if(!maximum||maximum>10000)maximum=75;
 return capacity>threshold&&capacity<=maximum;
}

// thermalPalette stores WeaponProfile::LensThermalPaletteMode; zero inherits the modifier default.
// thermalFullScreen stores Lens.FullScreenThermal (0/1); zero keeps the fallback disabled.
 struct Metadata {unsigned chamber,effects,crawl,sideHudIndex,adsReload,sideZoomFovMilli,sprintFire,jumpFire,thermalPalette,thermalFullScreen;};
struct DeploySounds {
 WeaponProfile::SoundReference ordinary,first;
 unsigned revision;
 bool nativeFirst;
};
struct Record {
 char source[PathBytes],weapon[96];
 Metadata settings;
 WeaponProfile::AuthoredSide authoredSide;
 WeaponProfile::AuthoredInspect authoredInspect;
 WeaponProfile::AuthoredOptic authoredOptic;
 char firstDeploy[sizeof(WeaponProfile::Reference::base)];
 WeaponProfile::ActionPlayback firstDeployPlayback;
 DeploySounds deploySounds;
};
static Record records[Limit];
static unsigned count=0,crawlOverrides=0,adsReloadDisabled=0,sprintFireOverrides=0,jumpFireOverrides=0;
static unsigned deploySoundRevision=0;
static unsigned authoredSideRevision=1;
static unsigned authoredInspectRevision=1;
static unsigned authoredOpticRevision=1;
struct Diagnostics {unsigned reads,missing,accepted,rejected,conflicts,overflow,lastError;};
static Diagnostics debug={0};

template<unsigned N> static void Copy(char (&to)[N],const char* from){
 unsigned k=0;
 for(;k+1<N&&from[k];++k)to[k]=from[k];
 to[k]=0;
}
static unsigned FindSource(const char* source){
 unsigned i=0;
 while(i<count&&!Same(source,records[i].source))++i;
 return i;
}
static bool HasAuthoredSide(const char* weapon){
 for(unsigned i=0;i<count;++i)
  if(!records[i].authoredSide.Empty()&&Same(records[i].weapon,weapon))return true;
 return false;
}
static void BumpAuthoredSideRevision(){
 if(++authoredSideRevision==0)++authoredSideRevision;
}
static bool HasAuthoredInspect(const char* weapon){
 for(unsigned i=0;i<count;++i)
  if(!records[i].authoredInspect.Empty()&&Same(records[i].weapon,weapon))return true;
 return false;
}
static void BumpAuthoredInspectRevision(){
 if(++authoredInspectRevision==0)++authoredInspectRevision;
}
static bool HasAuthoredOptic(const char* weapon){
 for(unsigned i=0;i<count;++i)
  if(!records[i].authoredOptic.Empty()&&Same(records[i].weapon,weapon))return true;
 return false;
}
static void BumpAuthoredOpticRevision(){
 if(++authoredOpticRevision==0)++authoredOpticRevision;
}
static void SetMetadata(Record& record,const Metadata& next){
 crawlOverrides+=next.crawl!=WeaponProfile::CrawlInherit;
 crawlOverrides-=record.settings.crawl!=WeaponProfile::CrawlInherit;
 adsReloadDisabled+=next.adsReload==WeaponProfile::ToggleOff;
 adsReloadDisabled-=record.settings.adsReload==WeaponProfile::ToggleOff;
 sprintFireOverrides+=next.sprintFire!=WeaponProfile::ToggleDefault;
 sprintFireOverrides-=record.settings.sprintFire!=WeaponProfile::ToggleDefault;
 jumpFireOverrides+=next.jumpFire!=WeaponProfile::ToggleDefault;
 jumpFireOverrides-=record.settings.jumpFire!=WeaponProfile::ToggleDefault;
 record.settings=next;
}
static void Remove(const char* source){
 const unsigned i=FindSource(source);
 if(i==count)return;
 if(HasAuthoredSide(records[i].weapon))BumpAuthoredSideRevision();
 if(HasAuthoredInspect(records[i].weapon))BumpAuthoredInspectRevision();
 if(HasAuthoredOptic(records[i].weapon))BumpAuthoredOpticRevision();
 SetMetadata(records[i],{});
 --count;
 if(i!=count)records[i]=records[count];
}
static bool StoreProfile(const char* source,const WeaponProfile::Profile& profile){
 const unsigned i=FindSource(source);
 if(i==count){
  if(count==Limit){++debug.overflow;return false;}
  ++count;
  Copy(records[i].source,source);
  records[i].weapon[0]=0;
  records[i].settings={};
  records[i].authoredSide={};
  records[i].authoredInspect={};
  records[i].authoredOptic={};
 }
 Record& record=records[i];
 const bool renamed=!Same(record.weapon,profile.weapon);
 WeaponProfile::AuthoredSide next;
 WeaponProfile::ReadAuthoredSide(profile,next);
 // A source with only metadata can still shadow an authored declaration by
 // claiming the same live weapon name. Changing that claim invalidates SIDE.
 if(!WeaponProfile::SameAuthoredSide(record.authoredSide,next)||
    (renamed&&(HasAuthoredSide(record.weapon)||HasAuthoredSide(profile.weapon))))
  BumpAuthoredSideRevision();
 record.authoredSide=next;
 WeaponProfile::AuthoredInspect inspect;
 WeaponProfile::ReadAuthoredInspect(profile,inspect);
 if(!WeaponProfile::SameAuthoredInspect(record.authoredInspect,inspect)||
    (renamed&&(HasAuthoredInspect(record.weapon)||HasAuthoredInspect(profile.weapon))))
  BumpAuthoredInspectRevision();
 record.authoredInspect=inspect;
 WeaponProfile::AuthoredOptic optic;
 WeaponProfile::ReadAuthoredOptic(profile,optic);
 if(!WeaponProfile::SameAuthoredOptic(record.authoredOptic,optic)||
    (renamed&&(HasAuthoredOptic(record.weapon)||HasAuthoredOptic(profile.weapon))))
  BumpAuthoredOpticRevision();
 record.authoredOptic=optic;
 const auto& first=profile.actions[WeaponProfile::FirstDeploy];
 Copy(record.firstDeploy,first.mode==WeaponProfile::Explicit&&!first.paired?first.base:"");
 record.firstDeployPlayback=record.firstDeploy[0]?WeaponProfile::PlaybackSettings(profile,WeaponProfile::FirstDeploy):WeaponProfile::ActionPlayback{};
 if(++deploySoundRevision==0)++deploySoundRevision;
 record.deploySounds={profile.actions[WeaponProfile::Deploy].mode==WeaponProfile::Base?profile.deploySounds[0]:WeaponProfile::SoundReference{},
                      first.mode!=WeaponProfile::Off?profile.firstDeploySound:WeaponProfile::SoundReference{},
                      deploySoundRevision,first.mode==WeaponProfile::Base};
 Copy(record.weapon,profile.weapon);
 const unsigned postProcess=profile.lensPostProcess==WeaponProfile::LensPostProcessEnemyHighlight?bf2oe_lens_effect::EnemyHighlight:
                            profile.lensPostProcess==WeaponProfile::LensPostProcessThermal?bf2oe_lens_effect::Thermal:0u;
 const unsigned magnification=profile.lensMagnification==WeaponProfile::LensMagnificationOff?0u:
     bf2oe_lens_effect::Magnification|
         (profile.lensMagnification==WeaponProfile::LensMagnificationBypass?bf2oe_lens_effect::BypassMagnificationThreshold:0u);
 const unsigned effects=magnification|postProcess;
 SetMetadata(record,{profile.chamber,effects,profile.crawlMode,profile.sideHudIndex,profile.adsReload,
                     profile.sideZoomFovMilli,profile.sprintFire,profile.jumpFire,
                     profile.lensThermalPalette,profile.lensFullScreenThermal});
 return true;
}

// A malformed replacement clears the active effects of that source.
static void Reject(const char* source){
 const unsigned i=FindSource(source);
 if(i==count)return;
 if(!records[i].authoredSide.Empty()){
  records[i].authoredSide={};
  BumpAuthoredSideRevision();
 }
 if(!records[i].authoredInspect.Empty()){
  records[i].authoredInspect={};
  BumpAuthoredInspectRevision();
 }
 if(!records[i].authoredOptic.Empty()){
  records[i].authoredOptic={};
  BumpAuthoredOpticRevision();
 }
 records[i].firstDeploy[0]=0;
 records[i].deploySounds={};
 SetMetadata(records[i],{WeaponProfile::ChamberOff,bf2oe_lens_effect::Magnification,WeaponProfile::CrawlInherit,
                        WeaponProfile::HudNoOverride,WeaponProfile::ToggleDefault,WeaponProfile::SideZoomFovUnconfigured,
                        WeaponProfile::ToggleDefault,WeaponProfile::ToggleDefault,
                        WeaponProfile::LensThermalPaletteInherit,0});
}

struct Match {const Record* source;bool conflict;};
static Match FindWeapon(const char* name,unsigned length){
 Match match{};
 for(unsigned i=0;i<count;++i){
  const Record& record=records[i];
  unsigned k=0;
  while(k<length&&record.weapon[k]&&WeaponProfile::Fold(name[k])==WeaponProfile::Fold(record.weapon[k]))++k;
  if(k!=length||record.weapon[k])continue;
  if(match.source)return {nullptr,true};
  match.source=&record;
 }
 return match;
}
static const WeaponProfile::AuthoredSide* LookupAuthoredSide(const char* name,unsigned length){
 const auto match=FindWeapon(name,length);
 return match.source&&!match.source->authoredSide.Empty()?&match.source->authoredSide:nullptr;
}
static const WeaponProfile::AuthoredOptic* LookupAuthoredOptic(const char* name,unsigned length){
 const auto match=FindWeapon(name,length);
 return match.source&&!match.source->authoredOptic.Empty()?&match.source->authoredOptic:nullptr;
}
static const char* LookupAuthoredFirstDeploy(const char* name,unsigned length,WeaponProfile::ActionPlayback* playback=nullptr){
 const auto match=FindWeapon(name,length);
 if(!match.source||!match.source->firstDeploy[0])return nullptr;
 if(playback)*playback=match.source->firstDeployPlayback;
 return match.source->firstDeploy;
}
static unsigned Lookup(const char* name,unsigned length){
 const auto match=FindWeapon(name,length);
 if(match.conflict){++debug.conflicts;return WeaponProfile::ChamberOff;}
 return match.source?match.source->settings.chamber:WeaponProfile::ChamberDefault;
}
static unsigned LookupCrawl(const char* name,unsigned length){
 const auto match=FindWeapon(name,length);
 return match.source?match.source->settings.crawl:WeaponProfile::CrawlInherit;
}
static bool AdsReloadAllowed(const char* name,unsigned length){
 const auto match=FindWeapon(name,length);
 return !match.source||match.source->settings.adsReload!=WeaponProfile::ToggleOff;
}
static unsigned LookupSideZoomFovMilli(const char* name,unsigned length){
 const auto match=FindWeapon(name,length);
 return match.source?match.source->settings.sideZoomFovMilli:WeaponProfile::SideZoomFovUnconfigured;
}
static bool LookupSideHud(const char* name,unsigned length,unsigned& index){
 const auto match=FindWeapon(name,length);
 if(!match.source||match.source->settings.sideHudIndex==WeaponProfile::HudNoOverride)return false;
 index=match.source->settings.sideHudIndex;
 return true;
}
}
