#pragma once
// Current-weapon read-only telemetry. No engine pointers are dereferenced here,
// no camera authorization is created, and no float-to-integer cast is used.
namespace bf2oe_weapon_zoom {
static const unsigned Capacity=64,RefreshMs=250,ExpiryMs=1000;
inline unsigned bits(float f){union B{float f;unsigned u;}b;b.f=f;return b.u;}
inline bool angle(float f){return f>0.f&&f<3.14159265f;}
struct Identity {unsigned player=0,actor=0,weapon=0,zoom=0,templ=0;};
inline bool same(const Identity&a,const Identity&b){return a.player==b.player&&a.actor==b.actor&&a.weapon==b.weapon&&a.zoom==b.zoom&&a.templ==b.templ;}
inline bool valid(const Identity& a){return a.player&&a.actor&&a.weapon&&a.zoom&&a.templ;}
struct Entry {float raw=0,target=0,nativeDefault=0,scale=0;unsigned status=0;};
struct State {
 unsigned revision=1;
 void changed(){if(revision!=0xffffffffu)++revision;}
 Identity owner;unsigned count=0,copiedAt=0,defaultBits=0,scaleBits=0,level=0;
 bool ready=false,scaleKnown=false;float nativeDefault=0,scale=0;
 float raw[Capacity]{};unsigned verified[Capacity]{};
 void clear(){if(ready||scaleKnown)changed();ready=false;scaleKnown=false;count=0;level=0;owner=Identity{};}
 bool due(const Identity& id,float hip,unsigned now)const {
  return !ready||!same(owner,id)||defaultBits!=bits(hip)||unsigned(now-copiedAt)>=RefreshMs;
 }
 // Caller first copies/rechecks the live vector and owner before committing.
 bool publish(const Identity& id,float hip,const float* values,unsigned n,unsigned now){
  if(!valid(id)||!angle(hip)||!values||!n||n>Capacity){clear();return false;}
  bool different=count!=n;
  const bool identityChanged=!ready||!same(owner,id)||defaultBits!=bits(hip);
  different=different||identityChanged;
  if(identityChanged){for(unsigned i=0;i<Capacity;++i)verified[i]=0;scaleKnown=false;scale=0;scaleBits=0;level=0;}
  for(unsigned i=0;i<n;++i){if(identityChanged||i>=count||bits(raw[i])!=bits(values[i])){verified[i]=0;different=true;}raw[i]=values[i];}
  for(unsigned i=n;i<Capacity;++i)verified[i]=0;
  if(different)changed();
  owner=id;nativeDefault=hip;defaultBits=bits(hip);count=n;copiedAt=now;ready=true;return true;
 }
 bool target(unsigned index,float& output)const {
  output=0;if(!ready||index>=count)return false;
  const float value=raw[index]==0.f?nativeDefault:raw[index];
  if(!angle(value))return false;output=value;return true;
 }
 // One small scalar snapshot copied under the caller's lock; gain math outside.
 unsigned epoch(unsigned now)const{return ready&&revision!=0xffffffffu&&unsigned(now-copiedAt)<ExpiryMs?revision:0u;}
 Entry entry(unsigned index,unsigned now)const {
  Entry e;if(!epoch(now))return e;
  e.status=0x55000000u|(count&127u)|((level&127u)<<7)|(scaleKnown?0x8000u:0u);
  e.nativeDefault=nativeDefault;e.scale=scale;
  if(index<count){e.raw=raw[index];e.status|=0x20000u;
   if(target(index,e.target))e.status|=0x10000u;
   if(verified[index])e.status|=0x4000u;
  }
  return e;
 }
 // Called only with a fresh verified actual camera/owner, never a stored pointer.
 // Matching target establishes this level's observed agreement, not authorization.
 bool observe(const Identity& id,float hip,float receiverScale,unsigned currentLevel,
              float actualTarget,bool ads){
  if(!ready||!same(owner,id)||defaultBits!=bits(hip)){clear();return false;}
  if(!(receiverScale>0.f&&receiverScale<=3.4028234e38f)){if(scaleKnown)changed();scaleKnown=false;for(unsigned i=0;i<Capacity;++i)verified[i]=0;return false;}
  const unsigned reportedLevel=currentLevel<count?currentLevel:127u;
  if(!scaleKnown||scaleBits!=bits(receiverScale)||level!=reportedLevel)changed();
  if(!scaleKnown||scaleBits!=bits(receiverScale)){for(unsigned i=0;i<Capacity;++i)verified[i]=0;}
  scaleKnown=true;scale=receiverScale;scaleBits=bits(receiverScale);level=reportedLevel;
  if(!ads||!currentLevel||currentLevel>=count)return false;
  float predicted;if(!target(currentLevel,predicted)){if(verified[currentLevel])changed();verified[currentLevel]=0;return false;}
  const bool equal=bits(predicted)==bits(actualTarget);
  if(verified[currentLevel]!=(equal?1u:0u))changed();
  verified[currentLevel]=equal?1u:0u;return equal;
 }
};
}
