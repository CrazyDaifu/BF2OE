// Read-only offline diagnostic. Reuses the ONE production v2 text parser.
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/stat.h>
#endif
#include <cstdio>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <set>
#include <map>
#include <sstream>
#include <algorithm>
#include "../work/native/action_core/DirectBafValidation.h"
#include "../work/native/action_core/WeaponProfileParser.h"
#include "../work/native/action_core/AuthoredSideProfile.h"
#include "../work/native/action_core/AuthoredOpticProfile.h"
#include "../work/native/action_core/WeaponProfileReferences.h"
#include "../work/native/action_core/WeaponProfilePolicy.h"
#include "../work/native/action_core/WeaponProfileRegistration.h"
#include "../work/native/action_core/WeaponProfileTweakName.h"
#ifdef _WIN32
typedef wchar_t PathChar;
static std::string utf8(const PathChar* p){int n=WideCharToMultiByte(CP_UTF8,0,p,-1,0,0,0,0);if(!n)return "<invalid path>";std::vector<char>b(n);WideCharToMultiByte(CP_UTF8,0,p,-1,b.data(),n,0,0);return b.data();}
#else
typedef char PathChar;
static std::string utf8(const PathChar* p){return p;}
#endif
static bool read(const PathChar* path,std::string& out,size_t limit,bool* missing=nullptr){
 if(missing)*missing=false;
 FILE* f=0;
#ifdef _WIN32
 const int error=_wfopen_s(&f,path,L"rb");
#else
 f=fopen(path,"rb");const int error=f?0:errno;
#endif
 if(error){if(missing)*missing=error==ENOENT;return false;}
 char b[4096];size_t n;while((n=fread(b,1,sizeof b,f))){if(out.size()+n>limit){fclose(f);return false;}out.append(b,n);}bool ok=!ferror(f);fclose(f);return ok;
}
using ProfilePath=std::basic_string<PathChar>;
static ProfilePath siblingTweak(const PathChar* ini){
 ProfilePath path=ini;
#ifdef _WIN32
 const DWORD needed=GetFullPathNameW(ini,0,nullptr,nullptr);
 if(needed){
  std::vector<wchar_t> full(needed);
  const DWORD size=GetFullPathNameW(ini,needed,full.data(),nullptr);
  if(size&&size<needed)path.assign(full.data(),size);
 }
#else
 if(char* full=realpath(ini,nullptr)){path=full;free(full);}
#endif
 const PathChar separators[]={'/','\\',0},extension[]={'.','t','w','e','a','k',0};
 const auto slash=path.find_last_of(separators);
 if(slash==ProfilePath::npos||!slash)return {};
 const auto parent=path.find_last_of(separators,slash-1);
 const size_t parentStart=parent==ProfilePath::npos?0:parent+1;
 const auto directory=path.substr(parentStart,slash-parentStart);
 if(!WeaponProfile::EqualCommand(utf8(directory.c_str()).c_str(),"BF2OE"))return {};
 return path.substr(0,parentStart)+path.substr(slash+1,path.size()-slash-5)+extension;
}
static bool checkInspectBaf(const ProfilePath& tweak,unsigned candidate,const char* name){
 if(tweak.empty()){
  printf("[BAF PATH NOT CHECKED / 未检查 BAF 路径] Candidate.inspect.%u = %s; place the INI in the extracted weapon BF2OE directory. 请将 INI 放入解压后武器的 BF2OE 目录。\n",candidate,name);
  return true;
 }
 const PathChar separators[]={'/','\\',0};
 ProfilePath path=tweak.substr(0,tweak.find_last_of(separators)+1);
 for(const char* c="Animations/1p/";*c;++c)path.push_back(*c);
#ifdef _WIN32
 wchar_t decoded[96];
 if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,name,-1,decoded,96)){
  printf("[BAF PATH INVALID / BAF 路径无效] Candidate.inspect.%u = %s\n",candidate,name);
  return false;
 }
 path+=decoded;
#else
 path+=name;
#endif
 std::string bytes;
 bool missing=false;
 const bool readable=read(path.c_str(),bytes,DirectInspectBafMaxBytes,&missing);
 DirectBafInfo info={};
 const bool valid=readable&&DirectInspectBafValidate(
  reinterpret_cast<const unsigned char*>(bytes.data()),static_cast<unsigned>(bytes.size()),info);
 const char* status=missing?"[BAF NOT FOUND / 未找到 BAF]":
  !readable?"[BAF UNREADABLE OR OVER 4 MiB / BAF 无法读取或超过 4 MiB]":
  !valid?"[BAF INVALID DATA / BAF 结构或骨号无效]":"[BAF DATA VALID / BAF 数据有效]";
 printf("%s Candidate.inspect.%u = %s\n",status,candidate,utf8(path.c_str()).c_str());
 return valid;
}
struct SoundInventory {
 struct Template {std::set<std::string> samples;bool conditional=false;};
 std::map<std::string,Template> templates;
 bool available=false;

 explicit SoundInventory(const ProfilePath& tweak){
  using namespace WeaponProfile::TweakSyntax;
  std::string bytes;
  if(tweak.empty()||!read(tweak.c_str(),bytes,WeaponProfile::TweakSourceMaxBytes))return;
  Lines lines(bytes.data(),(unsigned)bytes.size());
  Template* active=nullptr;
  Slice command;
  const char *at,*end;
  while(lines.Next(command,at,end)){
   if(Is(command,"ObjectTemplate.create")||Is(command,"ObjectTemplate.activeSafe")){
    active=nullptr;
    if(!Is(Read(at,end),"Sound"))continue;
    const Slice name=Read(at,end),extra=Read(at,end);
    if(!name.size||!extra.begin||extra.size)continue;
    Template& declaration=templates[std::string(name.begin,name.size)];
    if(lines.conditions)declaration.conditional=true;
    else active=&declaration;
   }else if(Is(command,"ObjectTemplate.active")||Is(command,"include")||Is(command,"run")){
    // Execution can leave another template active. Only trace local declarations.
    active=nullptr;
   }else if(active&&Is(command,"ObjectTemplate.soundFilename")){
    if(lines.conditions){active->conditional=true;continue;}
    const Slice path=Read(at,end),extra=Read(at,end);
    if(path.size&&extra.begin&&!extra.size)active->samples.emplace(path.begin,path.size);
   }
  }
  available=lines.Complete();
 }
};

static ProfilePath localSoundSample(const ProfilePath& tweak,std::string sample){
 const PathChar separators[]={'/','\\',0};
 const auto folder=tweak.substr(0,tweak.find_last_of(separators));
 const auto weapon=folder.substr(folder.find_last_of(separators)+1);
 std::replace(sample.begin(),sample.end(),'\\','/');
 if(sample.size()<4||(!WeaponProfile::EqualCommand(sample.c_str()+sample.size()-4,".wav")&&
    !WeaponProfile::EqualCommand(sample.c_str()+sample.size()-4,".ogg")))return {};
 const std::string prefix="objects/weapons/handheld/"+utf8(weapon.c_str())+"/";
 if(sample.size()<=prefix.size()||!WeaponProfile::EqualCommand(sample.substr(0,prefix.size()).c_str(),prefix.c_str()))return {};
 const std::string relative=sample.substr(prefix.size());
 // Only probe a mounted same-weapon path, never a drive, device or parent path.
 if(relative.find_first_of(":*?\"<>|")!=std::string::npos)return {};
 for(size_t start=0;start<relative.size();){
  const auto slash=relative.find('/',start);
  const auto end=slash==std::string::npos?relative.size():slash;
  if(end==start||relative[end-1]=='.'||relative[end-1]==' ')return {};
  start=end+1;
 }
 ProfilePath path=folder;
 path.push_back('/');
#ifdef _WIN32
 const int units=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,relative.c_str(),-1,nullptr,0);
 if(!units)return {};
 std::vector<wchar_t> decoded(units);
 if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,relative.c_str(),-1,decoded.data(),units))return {};
 return path+decoded.data();
#else
 return path+relative;
#endif
}

static bool soundSamplePresent(const ProfilePath& path){
#ifdef _WIN32
 WIN32_FILE_ATTRIBUTE_DATA data{};
 return GetFileAttributesExW(path.c_str(),GetFileExInfoStandard,&data)&&
        !(data.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)&&(data.nFileSizeHigh||data.nFileSizeLow);
#else
 struct stat data{};
 return stat(path.c_str(),&data)==0&&S_ISREG(data.st_mode)&&data.st_size>0;
#endif
}

static void checkSound(const ProfilePath& tweak,const SoundInventory& inventory,const std::string& key,const char* name){
 if(!inventory.available){
  printf("[SOUND TEMPLATE UNVERIFIED] Sound.%s = %s; supply its extracted paired .tweak.\n",key.c_str(),name);
  return;
 }
 const auto found=inventory.templates.find(name);
 if(found==inventory.templates.end()){
  printf("[SOUND TEMPLATE NOT IN PAIRED TWEAK] Sound.%s = %s; check its name or the script that registers it.\n",key.c_str(),name);
  return;
 }
 printf("[SOUND TEMPLATE IN TWEAK] Sound.%s = %s\n",key.c_str(),name);
 const auto& declaration=found->second;
 if(declaration.samples.empty()||declaration.conditional)
  printf("[SOUND SAMPLE UNVERIFIED] Sound.%s has no unconditional sample here or has conditional definitions.\n",key.c_str());
 for(const auto& sample:declaration.samples){
  const ProfilePath path=localSoundSample(tweak,sample);
  if(path.empty())printf("[SOUND SAMPLE UNVERIFIED] Sound.%s = %s; check its mounted path.\n",key.c_str(),sample.c_str());
  else if(soundSamplePresent(path))
   printf("[SOUND SAMPLE FOUND IN EXTRACTED TREE] Sound.%s = %s\n",key.c_str(),utf8(path.c_str()).c_str());
  else printf("[SOUND SAMPLE MISSING OR EMPTY IN EXTRACTED TREE] Sound.%s = %s; another mounted archive may supply it.\n",key.c_str(),utf8(path.c_str()).c_str());
 }
}
static const char* leafName(const char* path){
 const char* name=path;
 for(;*path;++path)if(*path=='/'||*path=='\\')name=path+1;
 return name;
}
static void inferTemplate(const PathChar* path,const std::string& filename,WeaponProfile::Profile& profile){
 const ProfilePath tweak=siblingTweak(path);
 if(!tweak.empty()){
  std::string bytes;bool missing=false;
  if(read(tweak.c_str(),bytes,WeaponProfile::TweakSourceMaxBytes,&missing)){
   if(WeaponProfile::TweakTemplateName(bytes.data(),(unsigned)bytes.size(),profile.weapon)){
    printf("[TEMPLATE FROM TWEAK] %s in %s\n",profile.weapon,utf8(tweak.c_str()).c_str());return;
   }
   puts("[TEMPLATE NOT CHECKED] The paired .tweak does not declare one unambiguous GenericFireArm template.");
   return;
  }
  if(!missing){puts("[TEMPLATE NOT CHECKED] The paired .tweak could not be read within 64 KiB.");return;}
 }
 for(const auto& registration:WeaponProfileRegistrations){
  if(!WeaponProfile::EqualCommand(leafName(filename.c_str()),leafName(registration.profile)))continue;
  // A standalone standard sample can still use the adapter's known template
  // for offline capability checks, without guessing for unregistered weapons.
  std::memcpy(profile.weapon,registration.weapon,std::strlen(registration.weapon)+1);
  printf("[REGISTERED TEMPLATE HINT] %s; accompanying .tweak unavailable in this check.\n",profile.weapon);
  return;
 }
 puts("[TEMPLATE NOT CHECKED] Put the INI in BF2OE beside its matching .tweak to check its actual template.");
}
struct Inventory {
 std::set<std::string> bundles,triggers;
 // Lexical declaration inventory, NOT another engine script interpreter.
 // Quoted names remain exact UTF-8 rather than being cut at their first space.
 static bool word(std::istringstream& words,std::string& out){
  words>>std::ws;out.clear();if(words.peek()!='"')return (bool)(words>>out);
  words.get();char c;while(words.get(c)){if(c=='"')return true;if(c=='\\'&&(words.peek()=='\\'||words.peek()=='"'))words.get(c);out.push_back(c);}return false;
 }
 void collect(const std::string& graph){
  using namespace WeaponProfile::TweakSyntax;
  std::istringstream lines(graph);
  if(graph.compare(0,3,"\xef\xbb\xbf")==0)lines.ignore(3);
  unsigned comments=0;
  std::string line;
  while(std::getline(lines,line)){
   std::istringstream words(line);
   std::string kind;
   if(!word(words,kind))continue;
   const Slice command{kind.data(),(unsigned)kind.size()};
   if(Is(command,"beginRem")){++comments;continue;}
   if(Is(command,"endRem")){if(comments)--comments;continue;}
   if(comments)continue;
   std::transform(kind.begin(),kind.end(),kind.begin(),WeaponProfile::Fold);
   const bool bundle=kind=="animationsystem.createbundle";
   const bool trigger=kind=="animationsystem.createtrigger";
   const bool typedTrigger=kind.rfind("animationsystem.create",0)==0&&
       kind.compare(kind.size()-7,7,"trigger")==0;
   if(!bundle&&!trigger&&!typedTrigger)continue;

   std::string name;
   if(!word(words,name)||name.empty())continue;
   if(trigger&&(!word(words,name)||name.empty()))continue;
   (bundle?bundles:triggers).insert(name);
  }
 }
 bool operator()(bool trigger,const char* name){return (trigger?triggers:bundles).count(name)!=0;}
};
static std::string actionCommand(WeaponProfile::Word declaration){
 using namespace WeaponProfile;
 if(declaration>=InspectDeclarationStart&&declaration<AlternateDeclarationStart)
  return std::string("Candidate.")+DeclarationName(declaration);
 const Word slot=DeclarationSlot(declaration);
 for(const auto& entry:AlternateActions)
  if(entry.slot==slot)
   return std::string("Candidate.")+SlotNames[slot]+(declaration>=AlternateDeclarationStart?".2":".1");
 return std::string("Action.")+DeclarationName(declaration);
}
static bool requiresRegisteredAdapter(const WeaponProfile::Profile& profile,bool authoredSide,bool authoredOptic){
 using namespace WeaponProfile;
 if(!profile.actionDeclarations)return false;
 for(Word slot=0;slot<SlotCount;slot++){
  if(authoredSide&&(slot==IdleSide||slot==SideIn||slot==MainToSide))continue;
  if(authoredOptic&&(slot==OpticHipAlt||slot==OpticHipBase))continue;
  if(slot==FirstDeploy)continue;
  if(profile.actions[slot].mode!=Base)return true;
 }
 for(const auto& action:profile.alternates)if(action.mode!=Base)return true;
 for(Word slot=0;slot<SoundCount;slot++)
  if(profile.sounds[slot].mode!=Base||profile.alternateReloadSounds[slot].mode!=Base)return true;
 if(!authoredOptic)for(const auto& sound:profile.opticSounds)if(sound.mode==Explicit)return true;
 return profile.deploySounds[1].mode==Explicit;
}
#ifdef _WIN32
int wmain(int argc,wchar_t** argv){
 SetConsoleOutputCP(CP_UTF8);
#else
int main(int argc,char** argv){
#endif
 if(argc<2||argc>3){puts("BF2OE offline weapon Profile check\nUsage: BF2OE.ProfileCheck.exe <tweak-stem.ini> [source-graph.inc]\nPlace <tweak-stem>.ini in the weapon folder's BF2OE subdirectory. The paired .tweak supplies template and local sound declarations.\nChecks current syntax, known adapter capabilities, extracted direct-inspection BAF data, local sound sample presence and optional lexical action-reference inventory.\nSound runtime ownership/binding, game mounts, loaded factories, resource kinds and playback are NOT tested.");return 2;}
 const std::string filename=utf8(argv[1]);
 if(filename.size()<4||!WeaponProfile::EqualCommand(filename.c_str()+filename.size()-4,".ini")){
  puts("[FILE ERROR] profile must use the .ini extension");return 1;
 }
 std::string bytes;printf("File: %s\n",filename.c_str());
 if(!read(argv[1],bytes,WeaponProfile::MaxBytes+1)){puts("[FILE ERROR] unreadable or larger than 16384 bytes");return 1;}
 WeaponProfile::Parser parser;WeaponProfile::Profile profile;
 if(!parser.Read(bytes.data(),(unsigned)bytes.size(),profile)){
  printf("[PROFILE ERROR] %s:%u:%u byte=%u code=%u %s\n",filename.c_str(),parser.errorLine,parser.errorColumn,parser.errorAt,parser.error,WeaponProfile::ErrorText(parser.error));
  if(parser.command[0])printf("Command: %s\n",parser.command);
  return 1;
 }
 puts("[PROFILE PASS] production WeaponProfileParser");
 inferTemplate(argv[1],filename,profile);
 puts("[NATIVE FIRE] The native animation graph owns HIP/MAIN selection and playback. Do not declare Action.fire.*.");
 puts("[SIDE AIM] Action.idle.sidezoom, Action.aim.side.in and Action.aim.mainToSide take Bundle names. For an unregistered weapon with an authored dual-aim graph, fill at least one of these fields with a single Bundle name.");
 puts("[OPTIC AUTHORING] For a dual-aim weapon, Action.optic.hip.toAlt and Action.optic.hip.toBase take distinct single-Bundle names. Both clips must target the same accessory track in gun-local space.");
 puts("[DEFAULT REUSE] Empty magazines use native BF2 reload. Enhanced reload uses its chosen Bundle's duration. Fast reload takes the global speed multiplier only when borrowing a non-empty reload Bundle.");
 puts("[DEPLOY RESOURCE TYPES] Candidate.deploy.1 and .2 take ordinary draw Bundles. Action.deploy.first takes a single Trigger. Leave it empty to use the native startup Trigger.");
 puts("[ACTION CANDIDATES] Use .1 and .2 for ordinary draw, inspect, non-empty reload and fast reload. The offline check covers declared references; play and sound selection remain in game.");
 puts("[INSPECT BAF] Candidate.inspect.1/.2 accept a Bundle name or a .baf path relative to the weapon's Animations/1p directory. Place optional animationManager.length (seconds) immediately after that action. Blank uses the Bundle's duration or the direct BAF's frame count / 24.");
 printf("[AMMO CHAMBER] %s; explicit ON bypasses classification threshold only, never native safety guards. Gameplay not tested.\n",profile.chamber==WeaponProfile::ChamberOn?"on":profile.chamber==WeaponProfile::ChamberOff?"off":"omitted: existing global threshold");
 printf("[ADS RELOAD] Reload.ads = %s; the global switch still applies. No action registration needed.\n",
        profile.adsReload==WeaponProfile::ToggleOff?"off":profile.adsReload==WeaponProfile::ToggleOn?"on":"inherit");
 int index=-1;
 for(unsigned i=0;i<WeaponProfileCount;i++){
  const char* registered=WeaponProfileRegistrations[i].weapon;
  if(WeaponProfile::EqualCommand(profile.weapon,registered))index=(int)i;
 }
 const bool knownTemplate=profile.weapon[0]!=0;
 const bool unregistered=knownTemplate&&index<0;
 const bool ammoOnly=profile.chamber!=WeaponProfile::ChamberDefault&&!profile.actionDeclarations;
 const bool lensOnly=profile.lensDeclarations&&!profile.actionDeclarations;
 WeaponProfile::AuthoredSide side{};
 WeaponProfile::AuthoredOptic optic{};
 const bool authoredSide=unregistered&&WeaponProfile::ReadAuthoredSide(profile,side);
 const bool authoredOptic=authoredSide&&WeaponProfile::ReadAuthoredOptic(profile,optic);
 const bool registrationMissing=unregistered&&requiresRegisteredAdapter(profile,authoredSide,authoredOptic);
 const char* magnification=profile.lensMagnification==WeaponProfile::LensMagnificationBypass?"on (bypass threshold; global switch still applies)":
     profile.lensMagnification==WeaponProfile::LensMagnificationOff?"off":"inherit global threshold";
 printf("[LENS] Magnification=%u PostProcess=%u (0=off, 1=thermal, 2=enemy highlight)\n",
   profile.lensMagnification==WeaponProfile::LensMagnificationOff?0u:1u,profile.lensPostProcess);
 printf("[LENS MAGNIFICATION POLICY] %s\n",magnification);
 if(index>=0){
  const WeaponProfileRegistration& r=WeaponProfileRegistrations[index];
  printf("[REGISTERED] weapon=%s\nPer-tweak profile: %s\nRegistered graph path: %s\n",r.weapon,r.profile,r.graph);
 }else if(ammoOnly||lensOnly)
  printf("%s weapon=%s; no action registration needed. Use BF2OE/<tweak-stem>.ini in the handheld directory.\n",
         ammoOnly?"[AMMO-ONLY PROFILE]":"[LENS PROFILE]",knownTemplate?profile.weapon:"pending");
 if(authoredSide)
  printf("[AUTHORED SIDE PROFILE] weapon=%s. In-game validation checks the loaded bit-4/bit-16 graph, branch order and Bundle compatibility.\n",profile.weapon);
 if(authoredOptic)
  printf("[AUTHORED OPTIC PROFILE] weapon=%s. In-game validation checks that both mounted clips use the same single accessory bone.\n",profile.weapon);
 if(unregistered)for(const auto& action:profile.inspect)if(action.mode==WeaponProfile::Explicit){
  printf("[AUTHORED INSPECT PROFILE] weapon=%s. In-game validation checks the live HIP branch and the loaded inspect Bundles.\n",profile.weapon);
  break;
 }
 if(unregistered&&profile.actions[WeaponProfile::FirstDeploy].mode==WeaponProfile::Explicit)
  printf("[AUTHORED FIRST DEPLOY PROFILE] weapon=%s. In-game validation checks the live startup context and Trigger.\n",profile.weapon);
 if(registrationMissing)
  printf("[REGISTRATION MISSING] weapon=%s. Check for paired side-aim Bundles, incomplete authored optic pairs or action/sound options that require an adapter.\n",profile.weapon);
 if(unregistered&&profile.deploySounds[1].mode==WeaponProfile::Explicit)
  puts("[CAPABILITY ERROR] Sound.deploy.2 needs a supported second ordinary draw animation. Use Sound.deploy.1 for the native ordinary draw.");
 if(unregistered&&!authoredOptic&&(profile.opticSounds[0].mode==WeaponProfile::Explicit||profile.opticSounds[1].mode==WeaponProfile::Explicit))
  puts("[CAPABILITY ERROR] Optic sounds need the authored side-aim and both optic actions in the same profile.");
 bool bad=false;unsigned unsupported=0;
 if(index>=0&&!WeaponProfile::Supported((unsigned)index,profile,unsupported)){
  if((unsupported==WeaponProfile::OpticHipAlt||unsupported==WeaponProfile::OpticHipBase)&&
     profile.opticSounds[unsupported==WeaponProfile::OpticHipAlt?0:1].mode==WeaponProfile::Explicit)
   printf("[CAPABILITY ERROR] Sound.%s is unsupported by the current registered adapter.\n",WeaponProfile::SlotNames[unsupported]);
  else if(unsupported<WeaponProfile::SlotCount||(unsupported>=WeaponProfile::AlternateDeclarationStart&&unsupported<WeaponProfile::DeclarationCount))
   printf("[CAPABILITY ERROR] %s has a reference shape/slot unsupported by the current registered adapter.\n",actionCommand(unsupported).c_str());
  else puts("[CAPABILITY ERROR] registration has no supported runtime adapter.");
  bad=true;
 }
 const ProfilePath tweak=siblingTweak(argv[1]);
 const SoundInventory soundInventory(tweak);
 unsigned soundDeclarations=0;
 const auto printSound=[&](const std::string& key,const WeaponProfile::SoundReference& sound){
  if(sound.mode==WeaponProfile::Base)return;
  if(sound.mode==WeaponProfile::Off)printf("[SOUND DECLARATION] Sound.%s = off\n",key.c_str());
  else {++soundDeclarations;checkSound(tweak,soundInventory,key,sound.name);}
 };
 for(unsigned slot=0;slot<WeaponProfile::SoundCount;slot++){
  if(slot==WeaponProfile::SoundReloadEmpty)continue;
  const std::string stem=std::string("reload.")+WeaponProfile::ReloadNames[slot];
  printSound(stem+".1",profile.sounds[slot]);
  printSound(stem+".2",profile.alternateReloadSounds[slot]);
 }
 for(unsigned slot=0;slot<WeaponProfile::InspectCount;slot++){
  printSound(WeaponProfile::InspectNames[slot],profile.inspectSounds[slot]);
  if(profile.inspect[slot].mode==WeaponProfile::Explicit){
   if(WeaponProfile::InspectBafName(profile.inspect[slot].base) &&
      !checkInspectBaf(tweak,slot+1,profile.inspect[slot].base))bad=true;
  }
  if(unregistered&&profile.inspectSounds[slot].mode==WeaponProfile::Explicit&&profile.inspect[slot].mode!=WeaponProfile::Explicit){
   printf("[CAPABILITY ERROR] Sound.%s requires Candidate.%s in the same profile.\n",WeaponProfile::InspectNames[slot],WeaponProfile::InspectNames[slot]);
   bad=true;
  }
 }
 for(unsigned declaration=0;declaration<WeaponProfile::DeclarationCount;++declaration){
  const float length=profile.actionLengths[declaration];
  if(length>0)printf("[ACTION LENGTH] %s = %g seconds\n",actionCommand(declaration).c_str(),length);
 }
 printSound("deploy.1",profile.deploySounds[0]);
 printSound("deploy.2",profile.deploySounds[1]);
 printSound("deploy.first",profile.firstDeploySound);
 printSound("optic.hip.toAlt",profile.opticSounds[0]);
 printSound("optic.hip.toBase",profile.opticSounds[1]);
 if(soundDeclarations)printf("[SOUND RUNTIME NOT CHECKED] %u explicit references checked offline. Mount order, sound binding and playback require game validation.\n",soundDeclarations);
 if(profile.sideHudIndex)
  printf("[HUD DECLARATION] Hud.crosshair.side = %u (native GuiIndex)\n",profile.sideHudIndex);
 else puts("[HUD DECLARATION] Hud.crosshair.side = off");
 if(profile.sideZoomFovMilli==WeaponProfile::SideZoomFovInherit)
  puts("[SIDE FOV] Aim.side.zoomFov = current main FOV");
 else if(!profile.sideZoomFovMilli)puts("[SIDE FOV] Aim.side.zoomFov = 0 (hip FOV)");
 else printf("[SIDE FOV] Aim.side.zoomFov = %.3f radians\n",profile.sideZoomFovMilli/1000.0);
 if(profile.crawlMode==WeaponProfile::CrawlInherit)puts("[CRAWL DECLARATION] Crawl.mode = inherit");
 else printf("[CRAWL DECLARATION] Crawl.mode = %u\n",profile.crawlMode-WeaponProfile::CrawlOff);
 if(argc==3){std::string graph;printf("Source graph: %s\n",utf8(argv[2]).c_str());if(!read(argv[2],graph,4*1024*1024)){puts("[GRAPH ERROR] unreadable/too large");return 1;}
  Inventory inventory;inventory.collect(graph);unsigned slot=0,variant=0;
  if(WeaponProfile::References(profile,inventory,slot,variant))puts("[REFERENCE INVENTORY PASS] referenced Bundles and Triggers are declared in this file; inspect BAF paths are checked separately");
  else{
   const auto& ref=slot<WeaponProfile::SlotCount?WeaponProfile::ActionSource(profile,slot):WeaponProfile::ExtraReference(profile,slot);
   const char* name=variant?ref.alt:ref.base;
   const char* opticState=ref.paired?(variant?" [ALT]":" [BASE]"):"";
   printf("[REFERENCE UNRESOLVED] %s%s = %s; expected %s declaration. May be supplied by another loaded file; verify the actual runtime factory.\n",
          actionCommand(slot).c_str(),opticState,name,WeaponProfile::DeclarationSlot(slot)==WeaponProfile::FirstDeploy?"trigger":"bundle");
   bad=true;
  }
  if(profile.actions[WeaponProfile::FirstDeploy].mode==WeaponProfile::Base&&!inventory(true,"startup"))puts("[OPTIONAL FIRST-DEPLOY FALLBACK UNAVAILABLE] native startup Trigger not found in this graph; the rest of the profile remains valid and runtime leaves first draw native.");
  if(index==WeaponProfileIdMcx)puts("MCX: BF2 loads standard BAF files directly from the weapon's own 1p directory. This text preflight does not check mounted animation resources.");
 }else puts("[REFERENCES NOT CHECKED] supply the source graph .inc for offline inventory.");
 puts("[GAME BINDING NOT TESTED] original script load result, factory/context ownership, mount order, resource kinds and animation playback require game validation.");
 return bad||registrationMissing?1:0;
}
