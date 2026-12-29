#pragma once
#include "WeaponCrawlMode.h"
// BF2OE v2 author text. One bounded parser shared by runtime and preflight.
// These are modifier-owned declarations, NOT commands executed by stock BF2.
// No CRT, heap, file I/O, engine pointers or animation/event interpretation.
// The caller binds the template identity from the registered resource or .tweak.
namespace WeaponProfile {
typedef unsigned int Word;
enum Slot { Deploy, FirstDeploy, Holster, IdleHip, MoveHip, FireHip,
 IdleMain, MoveMain, FireMain, IdleSide, MoveSide, FireSide,
 MainIn, MainOut, SideIn, SideOut, MainToSide, SideToMain,
 ReloadNormal, ReloadEmpty, ReloadFast,
 OpticHipAlt, OpticHipBase, OpticMainAlt, OpticMainBase, SlotCount };
static const char* const SlotNames[SlotCount]={"deploy","deploy.first","holster",
 "idle.hip","move.hip","fire.hip","idle.main","move.main","fire.main",
 "idle.sidezoom","move.side","fire.side","aim.main.in","aim.main.out",
 "aim.side.in","aim.side.out","aim.mainToSide","aim.sideToMain",
 "reload.normal","reload.empty","reload.fast",
 "optic.hip.toAlt","optic.hip.toBase","optic.main.toAlt","optic.main.toBase"};
enum {InspectCount=2};
static const char* const InspectNames[InspectCount]={"inspect.1","inspect.2"};
static const struct AlternateDeclaration {Word slot;const char* name;} AlternateActions[]={
 {Deploy,"deploy.2"},{ReloadNormal,"reload.normal.2"},{ReloadFast,"reload.fast.2"}
};
enum {AlternateCount=sizeof(AlternateActions)/sizeof(AlternateActions[0]),
 InspectDeclarationStart=SlotCount,AlternateDeclarationStart=InspectDeclarationStart+InspectCount,
 DeclarationCount=AlternateDeclarationStart+AlternateCount};
static const char* DeclarationName(Word declaration){
 if(declaration<SlotCount)return SlotNames[declaration];
 if(declaration<AlternateDeclarationStart)return InspectNames[declaration-InspectDeclarationStart];
 return AlternateActions[declaration-AlternateDeclarationStart].name;
}
static Word DeclarationSlot(Word declaration){
 return declaration<SlotCount?declaration:declaration>=AlternateDeclarationStart?AlternateActions[declaration-AlternateDeclarationStart].slot:(Word)SlotCount;
}
inline bool InspectDeclaration(Word declaration){
 return declaration>=InspectDeclarationStart&&declaration<AlternateDeclarationStart;
}
inline bool ActionLengthDeclaration(Word declaration){
 if(declaration>=DeclarationCount)return false;
 if(InspectDeclaration(declaration))return true;
 switch(DeclarationSlot(declaration)){
 case FirstDeploy: case IdleSide: case MainToSide:
 case OpticHipAlt: case OpticHipBase: case ReloadNormal: case ReloadFast:
  return true;
 default:
  return false;
 }
}
enum Mode { Base, Off, Explicit };
enum : Word { FadeIn=1u, FadeOut=2u };
struct ActionFades {float fadeIn,fadeOut;Word mask;};
struct ActionPlayback {ActionFades fades;float seconds;};
inline bool SameActionFades(const ActionFades& a,const ActionFades& b){
 return a.mask==b.mask&&(!(a.mask&FadeIn)||a.fadeIn==b.fadeIn)&&(!(a.mask&FadeOut)||a.fadeOut==b.fadeOut);
}
static bool NativeFireSlot(Word slot){return slot==FireHip||slot==FireMain||slot==FireSide;}
// Existing reason numbers stay stable; obsolete JSON reasons are never emitted.
enum Error { Okay, TooLarge, Syntax, Depth, TokenLimit, Duplicate, UnknownField,
 MissingField, UnsupportedValue, WrongReferenceType, BadIdentity,
 LegacyFormat, IncompleteVariant, RetiredAction, RetiredFireAction, InvalidInspectPath };
struct Reference {Word mode,paired;char base[96],alt[96];};
enum SoundSlot {SoundReloadNormal,SoundReloadEmpty,SoundReloadFast,SoundCount};
static const char* const ReloadNames[SoundCount]={"normal","empty","fast"};
static const char* const ReloadSoundNames[SoundCount]={"reload.normal","reload.empty","reload.fast"};
struct SoundReference {Word mode;char name[96];};
enum ChamberMode {ChamberDefault,ChamberOff,ChamberOn};
enum Toggle {ToggleDefault,ToggleOff,ToggleOn};
enum LensMagnificationMode {LensMagnificationOff,LensMagnificationInherit,LensMagnificationBypass};
enum LensPostProcessMode {LensPostProcessOff,LensPostProcessThermal,LensPostProcessEnemyHighlight};
// Internal palette code: zero means "not declared" (inherit the modifier default).
enum LensThermalPaletteMode {LensThermalPaletteInherit,LensThermalPaletteWhiteHot,LensThermalPaletteBlackHot,LensThermalPaletteIronBow};
static constexpr Word HudNoOverride=0xffffffffu;
static constexpr Word HudMaximumIndex=0x7fffffffu;
static constexpr Word SideZoomFovInherit=0xffffffffu;
static constexpr Word SideZoomFovUnconfigured=0xfffffffeu;
struct Profile {
 Word chamber,actionDeclarations;
 char weapon[96];
 Reference actions[SlotCount];
 SoundReference sounds[SoundCount];
 Word sharedPoseMask,dedicatedAim,sideHudIndex;
 Reference inspect[InspectCount],alternates[AlternateCount];
 SoundReference inspectSounds[InspectCount],alternateReloadSounds[SoundCount];
 SoundReference deploySounds[2],firstDeploySound;
 SoundReference opticSounds[2]; // toAlt, toBase
 Word lensMagnification,lensPostProcess,lensDeclarations,lensThermalPalette,lensFullScreenThermal;
 Word crawlMode,adsReload,sideZoomFovMilli,sprintFire,jumpFire;
 ActionFades fades[DeclarationCount];
 float actionLengths[DeclarationCount]; // Playback seconds for each action declaration; zero inherits.
};
static const Reference& DeclaredAction(const Profile& p,Word declaration){
 if(declaration<SlotCount)return p.actions[declaration];
 if(declaration<AlternateDeclarationStart)return p.inspect[declaration-InspectDeclarationStart];
 return p.alternates[declaration-AlternateDeclarationStart];
}
inline ActionPlayback PlaybackSettings(const Profile& p,Word declaration){
 return {p.fades[declaration],p.actionLengths[declaration]};
}
static const Reference* AlternateAction(const Profile& p,Word slot){
 for(Word i=0;i<AlternateCount;i++)if(AlternateActions[i].slot==slot)return &p.alternates[i];
 return 0;
}
inline ActionFades AlternateActionFades(const Profile& p,Word slot){
 for(Word i=0;i<AlternateCount;i++)
  if(AlternateActions[i].slot==slot)return p.fades[AlternateDeclarationStart+i];
 return {};
}
inline float AlternateActionLength(const Profile& p,Word slot){
 for(Word i=0;i<AlternateCount;++i)
  if(AlternateActions[i].slot==slot)return p.actionLengths[AlternateDeclarationStart+i];
 return 0;
}
static const char* SelectAlternate(const Profile& p,Word slot,Word variant){
 const Reference* ref=AlternateAction(p,slot);
 if(!ref||ref->mode!=Explicit)return 0;
 const char* name=ref->paired&&variant?ref->alt:ref->base;
 return name[0]?name:0;
}
static bool SharedPose(const Profile& p,Word slot){return slot<SlotCount&&(p.sharedPoseMask&(1u<<slot))!=0;}
static const Word MaxBytes=16384;
static bool Equal(const char* a,const char* b){for(Word i=0;;++i){if(a[i]!=b[i])return false;if(!a[i])return true;}}
static char Fold(char c){return c>='A'&&c<='Z'?(char)(c+32):c;}
static bool EqualCommand(const char* a,const char* b){for(Word i=0;;++i){if(Fold(a[i])!=Fold(b[i]))return false;if(!a[i])return true;}}
static bool InspectBafName(const char* name){
 Word length=0;
 while(name[length])++length;
 return length>=4&&EqualCommand(name+length-4,".baf");
}
// A direct inspect file is relative to this weapon's Animations/1p directory.
// Keep VFS spelling/case and normalize only the path separators.
static bool NormalizeInspectBaf(char* name){
 char* segment=name;
 for(char* p=name;;++p){
  if(*p=='\\')*p='/';
  const unsigned char c=static_cast<unsigned char>(*p);
  if(!c||c=='/'){
   if(p==segment||p[-1]=='.'||p[-1]==' '||segment[0]==' ')return false;
   if(!c)return p-segment>4; // Require a nonempty name before ".baf".
   segment=p+1;
  }else if(c<32||c==127||c==':'||c=='*'||c=='?'||c=='"'||c=='<'||c=='>'||c=='|')return false;
 }
}
static Word NumberedCandidate(const char* key,const char* stem){
 while(*stem)if(Fold(*key++)!=Fold(*stem++))return 0;
 return key[0]=='.'&&(key[1]=='1'||key[1]=='2')&&!key[2]?Word(key[1]-'0'):0;
}
static void Clear(void* p,Word n){volatile unsigned char* b=(volatile unsigned char*)p;for(Word i=0;i<n;i++)b[i]=0;}
static const char* ErrorText(Word error){
 switch(error){case Okay:return "OK";case TooLarge:return "empty/too large (max 16384 bytes)";
 case Syntax:return "invalid text syntax/UTF-8; expected one value, a BASE/ALT pair or a candidate with optional | Sound";
 case Duplicate:return "duplicate or conflicting declaration";case UnknownField:return "unknown command/action";
 case MissingField:return "weapon template name could not be resolved";
 case UnsupportedValue:return "unsupported value/type/range";case WrongReferenceType:return "wrong reference kind";
 case BadIdentity:return "identity mismatch";case LegacyFormat:return "legacy JSON profiles are not supported; use BF2OE v2 text";
 case IncompleteVariant:return "paired action requires both .base and .alt";
 case RetiredAction:return "holster is a generic display motion, not a profile reference";
 case RetiredFireAction:return "remove Action.fire.*; the native animation graph selects and plays fire animations";
 case InvalidInspectPath:return "inspect BAF path must be relative to the weapon's Animations/1p directory";
 default:return "profile error";}
}
struct Token {Word start,length;}; // A numeric source span, not a second format.
struct Parser {
 const char* data;Word size,at,error,errorAt,errorLine,errorColumn,commandAt,valueAt;
 char command[96];
 static bool Space(char c){return c==' '||c=='\t';}
 static bool Prefix(const char* text,const char* prefix){for(Word n=0;prefix[n];n++)if(Fold(text[n])!=Fold(prefix[n]))return false;return true;}
 void FailAt(Word why,Word where){if(error)return;error=why;errorAt=where<=size?where:size;errorLine=errorColumn=1;
  for(Word n=0;n<errorAt;n++){if(data[n]=='\r'){if(n+1<errorAt&&data[n+1]=='\n')++n;++errorLine;errorColumn=1;}else if(data[n]=='\n'){++errorLine;errorColumn=1;}else ++errorColumn;}}
 void Fail(Word why){FailAt(why,valueAt);}
 // Validate UTF-8 even in comments, rejecting NUL and overlong/surrogate encodings.
 bool Encoding(){for(Word p=0;p<size;){Word start=p;unsigned char c=(unsigned char)data[p++];
   if(c<128){if(!c||(c<32&&c!='\t'&&c!='\r'&&c!='\n')){FailAt(Syntax,start);return false;}continue;}
   Word cp,more,minimum;if(c>=0xc2&&c<=0xdf){cp=c&31;more=1;minimum=0x80;}else if(c>=0xe0&&c<=0xef){cp=c&15;more=2;minimum=0x800;}else if(c>=0xf0&&c<=0xf4){cp=c&7;more=3;minimum=0x10000;}else{FailAt(Syntax,start);return false;}
   if(size-p<more){FailAt(Syntax,start);return false;}for(Word k=0;k<more;k++){c=(unsigned char)data[p++];if((c&0xc0)!=0x80){FailAt(Syntax,p-1);return false;}cp=(cp<<6)|(c&63);}
   if(cp<minimum||cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff)){FailAt(Syntax,start);return false;}
  }return true;}
 bool Name(Word begin,Word end,bool quoted,char* out){Word n=0;
  for(Word p=begin;p<end;p++){char c=data[p];if(quoted&&c=='\\'){if(++p>=end||(data[p]!='\\'&&data[p]!='"')){FailAt(Syntax,p-1);return false;}c=data[p];}
   if((unsigned char)c<32||(!quoted&&c=='"')){FailAt(Syntax,p);return false;}if(n>=95){Fail(UnsupportedValue);return false;}out[n++]=c;
  }out[n]=0;if(!n){Fail(UnsupportedValue);return false;}return true;}
 bool ReadValue(Word& p,Word lineEnd,Token& token,bool& quoted){
  quoted=p<lineEnd&&data[p]=='"';Word begin=p,end=p;
  if(quoted){begin=++p;bool closed=false;while(p<lineEnd){if(data[p]=='"'){end=p++;closed=true;break;}if(data[p]=='\\'){++p;if(p>=lineEnd||(data[p]!='\\'&&data[p]!='"')){FailAt(Syntax,p-1);return false;}}++p;}
   if(!closed){Fail(Syntax);return false;}
  }else{while(p<lineEnd&&!Space(data[p]))++p;end=p;}
  token={begin,end-begin};return true;
 }
 bool SetSound(SoundReference& ref,const Token& token,bool quoted){
  if(ref.mode!=Base){FailAt(Duplicate,commandAt);return false;}
  if(!Name(token.start,token.start+token.length,quoted,ref.name))return false;
  ref.mode=!quoted&&EqualCommand(ref.name,"off")?Off:Explicit;
  return true;
 }
 // Read a name in an action or sound declaration, leaving p on the next token.
 bool ReadName(Word& p,Word lineEnd,Token& token,bool& quoted){
  valueAt=p;
  if(!ReadValue(p,lineEnd,token,quoted))return false;
  if(p<lineEnd&&!Space(data[p])){FailAt(Syntax,p);return false;}
  if(!quoted)for(Word i=0;i<token.length;i++)if(data[token.start+i]=='|'){
   FailAt(Syntax,token.start+i);return false;
  }
  while(p<lineEnd&&Space(data[p]))++p;
  return true;
 }
 bool BundleName(const Token& token,bool quoted,char* out){
  if(!quoted&&token.length==1&&data[token.start]=='-'){Fail(UnsupportedValue);return false;}
  return Name(token.start,token.start+token.length,quoted,out);
 }
 bool ReadActionValue(Word p,Word lineEnd,Profile& out,Reference& action,
                      bool allowPair,bool allowOff,SoundReference* sound=0){
  if(p==lineEnd)return true;
  if(action.mode!=Base){FailAt(Duplicate,commandAt);return false;}
  Token first;bool quoted;
  if(!ReadName(p,lineEnd,first,quoted)||!BundleName(first,quoted,action.base))return false;
  const bool off=!quoted&&EqualCommand(action.base,"off");
  if(off&&!allowOff){Fail(UnsupportedValue);return false;}
  if(p<lineEnd&&data[p]!='|'){
   if(off){FailAt(UnsupportedValue,p);return false;}
   if(!allowPair){FailAt(WrongReferenceType,p);return false;}
   Token second;bool secondQuoted;
   if(!ReadName(p,lineEnd,second,secondQuoted)||!BundleName(second,secondQuoted,action.alt))return false;
   if(!secondQuoted&&EqualCommand(action.alt,"off")){Fail(UnsupportedValue);return false;}
   action.paired=1;
  }
  if(p<lineEnd){
   if(data[p]!='|'||p+1==lineEnd||!Space(data[p+1])){FailAt(Syntax,p);return false;}
   if(!sound){FailAt(WrongReferenceType,p);return false;}
   do{++p;}while(p<lineEnd&&Space(data[p]));
   if(p==lineEnd){FailAt(Syntax,p);return false;}
   Token soundName;bool soundQuoted;
   if(!ReadName(p,lineEnd,soundName,soundQuoted))return false;
   if(p!=lineEnd){FailAt(Syntax,p);return false;}
   if(!SetSound(*sound,soundName,soundQuoted))return false;
  }
  action.mode=off?Off:Explicit;
  out.actionDeclarations=1;
  return true;
 }
 bool ReadCandidate(Word p,Word lineEnd,Profile& out,Word& declaration){
  const char* key=command+10;
  for(Word i=0;i<InspectCount;i++)if(EqualCommand(key,InspectNames[i])){
   declaration=InspectDeclarationStart+i;
   auto& action=out.inspect[i];
   if(!ReadActionValue(p,lineEnd,out,action,false,false,&out.inspectSounds[i]))return false;
   if(action.mode==Explicit&&InspectBafName(action.base)&&!NormalizeInspectBaf(action.base)){
    FailAt(InvalidInspectPath,commandAt);return false;
   }
   return true;
  }
  for(Word i=0;i<AlternateCount;i++){
   const Word slot=AlternateActions[i].slot;
   const Word candidate=NumberedCandidate(key,SlotNames[slot]);
   if(!candidate)continue;
   declaration=candidate==1?slot:AlternateDeclarationStart+i;
   auto& action=candidate==1?out.actions[slot]:out.alternates[i];
   SoundReference* sound=0;
   if(slot==ReloadNormal||slot==ReloadFast){
    const Word soundSlot=slot==ReloadNormal?SoundReloadNormal:SoundReloadFast;
    sound=candidate==1?&out.sounds[soundSlot]:&out.alternateReloadSounds[soundSlot];
   }
   return ReadActionValue(p,lineEnd,out,action,true,true,sound);
  }
  FailAt(UnknownField,commandAt);return false;
 }
 bool ReadAction(Word p,Word lineEnd,Profile& out,Word& declaration){
  const char* key=command+7;
  if(EqualCommand(key,"holster")){FailAt(RetiredAction,commandAt);return false;}
  if(Prefix(key,"fire.")){FailAt(RetiredFireAction,commandAt);return false;}
  const Word slots[]={FirstDeploy,IdleSide,SideIn,MainToSide,OpticHipAlt,OpticHipBase};
  for(Word slot:slots)if(EqualCommand(key,SlotNames[slot])){
   declaration=slot;
   const bool paired=slot==IdleSide||slot==SideIn||slot==MainToSide;
   return ReadActionValue(p,lineEnd,out,out.actions[slot],paired,false);
  }
  FailAt(UnknownField,commandAt);return false;
 }
 static SoundReference* SoundFor(const char* name,Profile& out){
  if(EqualCommand(name,"deploy.first"))return &out.firstDeploySound;
  if(Word candidate=NumberedCandidate(name,"deploy"))return &out.deploySounds[candidate-1];
  if(EqualCommand(name,"optic.hip.toAlt"))return &out.opticSounds[0];
  if(EqualCommand(name,"optic.hip.toBase"))return &out.opticSounds[1];
  const Word reloadSlots[]={SoundReloadNormal,SoundReloadFast};
  for(Word slot:reloadSlots){
   const Word candidate=NumberedCandidate(name,ReloadSoundNames[slot]);
   if(candidate)return candidate==1?&out.sounds[slot]:&out.alternateReloadSounds[slot];
  }
  for(Word i=0;i<InspectCount;i++)if(EqualCommand(name,InspectNames[i]))return &out.inspectSounds[i];
  return 0;
 }
 bool ReadSideZoomFov(const Token& token,Word& milli){
  Word p=token.start,end=p+token.length,whole=0,fraction=0,place=100;
  const Word integerStart=p;
  while(p<end&&data[p]>='0'&&data[p]<='9'){
   whole=whole*10u+Word(data[p++]-'0');
   if(whole>3)return false;
  }
  if(p==integerStart)return false;
  if(p<end&&data[p]=='.'){
   const Word fractionStart=++p;
   while(p<end&&place&&data[p]>='0'&&data[p]<='9'){
    fraction+=place*Word(data[p++]-'0');place/=10;
   }
   if(p==fractionStart)return false;
  }
  if(p!=end||whole*1000u+fraction>3000u)return false;
  milli=whole*1000u+fraction;return true;
 }
 bool ReadDuration(Word p,Word lineEnd,double minimum,double maximum,bool allowZero,float& seconds){
  if(p==lineEnd)return true;
  Token token;bool quoted;
  if(!ReadName(p,lineEnd,token,quoted))return false;
  if(p!=lineEnd){FailAt(Syntax,p);return false;}
  if(quoted){Fail(UnsupportedValue);return false;}
  double value=0,place=0.1;
  bool dot=false,digits=false;
  for(Word i=0;i<token.length;++i){
   char ch=data[token.start+i];
   if(ch=='.'&&!dot){dot=true;continue;}
   if(ch<'0'||ch>'9'){Fail(UnsupportedValue);return false;}
   digits=true;
   if(dot){value+=place*(ch-'0');place*=0.1;}
   else {value=value*10+(ch-'0');if(value>maximum){Fail(UnsupportedValue);return false;}}
  }
  if(!digits||(!allowZero&&value==0)||value<minimum||value>maximum){Fail(UnsupportedValue);return false;}
  const float length=static_cast<float>(value);
  if(value>0&&length==0){Fail(UnsupportedValue);return false;}
  seconds=length;return true;
 }
 bool Read(const char* bytes,Word length,Profile& out){
  Clear(&out,sizeof(out));out.lensMagnification=LensMagnificationInherit;out.lensThermalPalette=LensThermalPaletteInherit;out.lensFullScreenThermal=0;out.sideZoomFovMilli=SideZoomFovInherit;out.sideHudIndex=HudNoOverride;
  data=bytes;size=length;at=error=errorAt=commandAt=valueAt=0;errorLine=errorColumn=1;command[0]=0;
  if(!bytes||!length||length>MaxBytes){error=TooLarge;return false;}if(!Encoding())return false;
  if(size>=3&&(unsigned char)data[0]==0xef&&(unsigned char)data[1]==0xbb&&(unsigned char)data[2]==0xbf)at=3;
  Word fields=0,adjacentLength=DeclarationCount,fadeDeclaration=DeclarationCount,fadeFields=0;
  bool applyPlaybackSettings=false;
  while(at<size){
   Word lineEnd=at;while(lineEnd<size&&data[lineEnd]!='\r'&&data[lineEnd]!='\n')++lineEnd;
   Word p=at;at=lineEnd;if(at<size&&data[at]=='\r')++at;if(at<size&&data[at]=='\n')++at;
   const Word lengthCandidate=adjacentLength;adjacentLength=DeclarationCount;
   while(p<lineEnd&&Space(data[p]))++p;if(p==lineEnd)continue;
   commandAt=p;valueAt=p;command[0]=0;
   if(data[p]=='{'||data[p]=='['){FailAt(LegacyFormat,p);return false;}
   Word commandEnd=p;while(commandEnd<lineEnd&&!Space(data[commandEnd]))++commandEnd;
   if(commandEnd-p==3&&Fold(data[p])=='r'&&Fold(data[p+1])=='e'&&Fold(data[p+2])=='m')continue;
   if(commandEnd-p>95){FailAt(UnknownField,p);return false;}
   Word c=0;for(;p<commandEnd;p++)command[c++]=data[p];command[c]=0;
   while(p<lineEnd&&Space(data[p]))++p;valueAt=p;
   const bool candidate=Prefix(command,"Candidate.");
   if(candidate||Prefix(command,"Action.")){
    if(!(candidate?ReadCandidate(p,lineEnd,out,fadeDeclaration):ReadAction(p,lineEnd,out,fadeDeclaration)))return false;
    applyPlaybackSettings=p!=lineEnd&&DeclaredAction(out,fadeDeclaration).mode==Explicit;
    fadeFields=0;
    if(ActionLengthDeclaration(fadeDeclaration))adjacentLength=fadeDeclaration;
    continue;
   }
   if(EqualCommand(command,"animationManager.length")){
    if(lengthCandidate==DeclarationCount){FailAt(UnknownField,commandAt);return false;}
    const bool inspect=InspectDeclaration(lengthCandidate);
    float seconds=0;
    if(!ReadDuration(p,lineEnd,inspect?0.0:.001,inspect?3.4028234663852886e38:60.0,false,seconds))return false;
    if(applyPlaybackSettings)out.actionLengths[lengthCandidate]=seconds;
    continue;
   }
   const bool fadeIn=EqualCommand(command,"animationBundle.fadeInTime");
   if(fadeIn||EqualCommand(command,"animationBundle.fadeOutTime")){
    if(fadeDeclaration==DeclarationCount){FailAt(UnknownField,commandAt);return false;}
    const Word bit=fadeIn?FadeIn:FadeOut;
    if(fadeFields&bit){FailAt(Duplicate,commandAt);return false;}
    fadeFields|=bit;
    float seconds=0;
    if(!ReadDuration(p,lineEnd,0,60,true,seconds))return false;
    if(applyPlaybackSettings&&p!=lineEnd){
     ActionFades& fades=out.fades[fadeDeclaration];
     (fadeIn?fades.fadeIn:fades.fadeOut)=seconds;
     fades.mask|=bit;
    }
    continue;
   }
   fadeDeclaration=DeclarationCount;
   const bool ammo=EqualCommand(command,"Ammo.chamber");
   const bool magnification=EqualCommand(command,"Lens.Magnification");
   const bool postProcess=EqualCommand(command,"Lens.PostProcess");
   const bool thermalPalette=EqualCommand(command,"Lens.ThermalPalette");
   const bool fullScreenThermal=EqualCommand(command,"Lens.FullScreenThermal");
   const bool crawl=EqualCommand(command,"Crawl.mode");
   const bool hud=EqualCommand(command,"Hud.crosshair.side");
   const bool adsReload=EqualCommand(command,"Reload.ads");
   const bool sideZoomFov=EqualCommand(command,"Aim.side.zoomFov");
   const bool sprintFire=EqualCommand(command,"Fire.sprint");
   const bool jumpFire=EqualCommand(command,"Fire.jump");
   SoundReference* sound=Prefix(command,"Sound.")?SoundFor(command+6,out):0;
   if(!ammo&&!magnification&&!postProcess&&!thermalPalette&&!fullScreenThermal&&!crawl&&!hud&&!adsReload&&!sideZoomFov&&!sprintFire&&!jumpFire&&!sound){FailAt(UnknownField,commandAt);return false;}
   // An explicit blank HUD line hides SIDE. Omitting the command keeps the native choice.
   if(p==lineEnd){
    if(hud){
     if(fields&8u){FailAt(Duplicate,commandAt);return false;}
     fields|=8u;out.sideHudIndex=0;
    }
    continue;
   }
   Token token;bool quoted;
   if(!ReadName(p,lineEnd,token,quoted))return false;
   if(p!=lineEnd){FailAt(Syntax,p);return false;}
   if(sound){if(!SetSound(*sound,token,quoted))return false;out.actionDeclarations=1;continue;}
   if(quoted){Fail(UnsupportedValue);return false;}
   const Word bit=ammo?1u:magnification?2u:postProcess?4u:hud?8u:crawl?16u:adsReload?32u:sideZoomFov?64u:sprintFire?128u:jumpFire?256u:thermalPalette?512u:1024u;
   if(fields&bit){FailAt(Duplicate,commandAt);return false;}fields|=bit;
   if(sideZoomFov){if(!ReadSideZoomFov(token,out.sideZoomFovMilli)){Fail(UnsupportedValue);return false;}continue;}
   if(crawl){
    if(token.length!=1||data[token.start]<'0'||data[token.start]>'2'){Fail(UnsupportedValue);return false;}
    out.crawlMode=Word(data[token.start]-'0')+CrawlOff;
    continue;
   }
   if(magnification||postProcess){
    const char maximum=magnification?'1':'2';
    if(token.length!=1||data[token.start]<'0'||data[token.start]>maximum){Fail(UnsupportedValue);return false;}
    if(magnification)out.lensMagnification=data[token.start]=='1'?LensMagnificationBypass:LensMagnificationOff;
    else out.lensPostProcess=Word(data[token.start]-'0');
    out.lensDeclarations=1;
    continue;
   }
   if(thermalPalette){
    if(token.length!=1||data[token.start]<'0'||data[token.start]>'2'){Fail(UnsupportedValue);return false;}
    out.lensThermalPalette=Word(data[token.start]-'0')+LensThermalPaletteWhiteHot;
    out.lensDeclarations=1;
    continue;
   }
   if(fullScreenThermal){
    if(token.length!=1||(data[token.start]!='0'&&data[token.start]!='1')){Fail(UnsupportedValue);return false;}
    out.lensFullScreenThermal=Word(data[token.start]-'0');
    out.lensDeclarations=1;
    continue;
   }
   char value[96];
   if(!Name(token.start,token.start+token.length,false,value))return false;
   if(ammo||adsReload||sprintFire||jumpFire){
    const bool on=EqualCommand(value,"on");
    if(!on&&!EqualCommand(value,"off")){Fail(UnsupportedValue);return false;}
    if(ammo)out.chamber=on?ChamberOn:ChamberOff;
    else (adsReload?out.adsReload:sprintFire?out.sprintFire:out.jumpFire)=on?ToggleOn:ToggleOff;
   }else{
    Word index=0;
    if(!EqualCommand(value,"off"))for(const char* digit=value;*digit;++digit){
     if(*digit<'0'||*digit>'9'||index>(HudMaximumIndex-Word(*digit-'0'))/10u){Fail(UnsupportedValue);return false;}
     index=index*10u+Word(*digit-'0');
    }
    out.sideHudIndex=index;
   }
  }
  return true;
 }
};
static bool Identity(const Profile& p,const char* weapon){return Equal(p.weapon,weapon);}
// Resolve same-kind default-reuse families here. Explicit/off always remains
// local to its slot; a BASE source keeps native behavior and an OFF source
// disables the inherited action. FirstDeploy is resolved at the runtime Bundle
// node: its native startup Trigger stays the event source.
static Word ActionSourceSlot(const Profile& p,Word slot){
 if(slot>=SlotCount||p.actions[slot].mode!=Base)return slot;
 if(slot==ReloadFast)return ReloadNormal;
 return slot;
}
static const Reference& ActionSource(const Profile& p,Word slot){return p.actions[ActionSourceSlot(p,slot)];}
static bool ActionInherited(const Profile& p,Word slot){return slot<SlotCount&&ActionSourceSlot(p,slot)!=slot;}
// Explicit references select dedicated resources; only the fast reload slots
// have typed same-kind defaults. Omission/off do not probe legacy aliases.
static const char* Select(const Profile& p,Word slot,Word variant){
 if(slot>=SlotCount||NativeFireSlot(slot)||slot==Holster)return 0;
 const Reference& r=ActionSource(p,slot);if(r.mode!=Explicit)return 0;
 const char* name=r.paired&&variant?r.alt:r.base;
 return name[0]?name:0;
}
}
