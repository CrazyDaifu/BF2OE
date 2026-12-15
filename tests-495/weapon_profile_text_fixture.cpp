#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <utility>
#include <vector>
#ifdef BF2OE_PROFILE_TEXT_DLL
#include <windows.h>
#endif
#include "../work/native/action_core/WeaponProfileParser.h"
#include "../work/native/action_core/AuthoredInspectProfile.h"
#include "../work/native/action_core/WeaponProfilePolicy.h"
#include "../work/native/action_core/WeaponProfileReferences.h"
#include "../work/native/action_core/LensProfilePolicy.h"
#if defined(_MSC_VER) && defined(_M_IX86)
#include "../work/native/action_core/LensFovPolicy.h"
#endif

using namespace WeaponProfile;
static unsigned checks;
static const std::string header="rem profile fixture\n";
static void check(bool okay){++checks;if(!okay){std::fprintf(stderr,"check %u failed\n",checks);std::abort();}}
static Profile pass(const std::string& text){Parser parser;Profile profile;bool okay=parser.Read(text.data(),(Word)text.size(),profile);
 if(!okay)std::fprintf(stderr,"unexpected failure %u %s at %u:%u [%s]\n",parser.error,ErrorText(parser.error),parser.errorLine,parser.errorColumn,parser.command);
 check(okay);return profile;}
static Parser fail(const std::string& text,Word reason){Parser parser;Profile profile;bool okay=parser.Read(text.data(),(Word)text.size(),profile);
 if(okay||parser.error!=reason)std::fprintf(stderr,"expected %u got %u, success=%u text=%s\n",reason,parser.error,okay,text.c_str());
 check(!okay&&parser.error==reason);check(parser.errorAt<=text.size());check(parser.errorLine&&parser.errorColumn);return parser;}
static void RunProfileTextChecks(){
 const auto omitted=pass(header);
 check(!omitted.weapon[0]&&omitted.lensMagnification==LensMagnificationInherit&&!omitted.lensPostProcess&&!omitted.actionDeclarations);
 for(Word slot=0;slot<SlotCount;slot++)check(omitted.actions[slot].mode==Base);
 const std::string empty=
  "Lens.Magnification\nLens.PostProcess\nAmmo.chamber\n"
  "Candidate.deploy.1\nSound.deploy.1\nCandidate.deploy.2\nSound.deploy.2\nAction.deploy.first\nSound.deploy.first\nAction.idle.sidezoom\n"
  "Action.aim.side.in\nAction.aim.mainToSide\nAim.side.zoomFov\n"
  "Action.optic.hip.toAlt\nSound.optic.hip.toAlt\nAction.optic.hip.toBase\nSound.optic.hip.toBase\n"
  "Candidate.inspect.1\nSound.inspect.1\nCandidate.inspect.2\nSound.inspect.2\n"
  "Candidate.reload.normal.1\nSound.reload.normal.1\nCandidate.reload.normal.2\nSound.reload.normal.2\n"
  "Candidate.reload.fast.1\nSound.reload.fast.1\nCandidate.reload.fast.2\nSound.reload.fast.2\n";
 const auto placeholders=pass(empty+header+empty);
 check(!std::memcmp(&omitted,&placeholders,sizeof(omitted)));
 {
  using namespace bf2oe_lens_effect;
  auto forced=pass("Lens.Magnification 1\nLens.PostProcess 1\n");
  check(forced.lensMagnification==LensMagnificationBypass);
  AmmoProfile::Copy(forced.weapon,"magnification_fixture");
  check(AmmoProfile::StoreProfile("magnification_fixture.ini",forced));
  unsigned flags=LensProfile::Lookup(forced.weapon,21);
  check(flags==(Magnification|Thermal|BypassMagnificationThreshold));
  check(weapon_flags(configured_flags(true,true,false),flags)==flags);
  check(weapon_flags(configured_flags(true,false,true),flags)==Thermal);
  check(weapon_flags(configured_flags(false,true,true),flags)==0);
  AmmoProfile::Reject("magnification_fixture.ini");
  check(LensProfile::Lookup(forced.weapon,21)==Magnification);
  auto off=pass("Lens.Magnification 0\nLens.PostProcess 2\n");
  check(off.lensMagnification==LensMagnificationOff);
  AmmoProfile::Copy(off.weapon,"magnification_fixture");
  check(AmmoProfile::StoreProfile("magnification_fixture.ini",off));
  flags=LensProfile::Lookup(off.weapon,21);
  check(weapon_flags(configured_flags(true,true,true),flags)==EnemyHighlight);
  AmmoProfile::Remove("magnification_fixture.ini");
#if defined(_MSC_VER) && defined(_M_IX86)
  check(!LensFovPolicy::thresholdQualified(1.6f,1.6f));
  check(LensFovPolicy::thresholdQualified(1.61f,1.6f));
  check(LensFovPolicy::thresholdQualified(1.f,0.f)&&LensFovPolicy::thresholdQualified(1.25f,0.f));
  check(!LensFovPolicy::thresholdQualified(0.f,0.f));
  check(!LensFovPolicy::supportsCoupling(1.f,1.5f)&&!LensFovPolicy::supportsCoupling(1.25f,1.5f));
  check(LensFovPolicy::supportsCoupling(1.6f,1.5f));
#endif
 }
 const std::string actions=
  "Candidate.deploy.1 deploy1 deploy1Alt\nCandidate.deploy.2 deploy2\n"
  "Action.deploy.first firstTrigger\nAction.idle.sidezoom side sideAlt\n"
  "Action.aim.side.in enter enterAlt\nAction.aim.mainToSide switch\n"
  "Action.optic.hip.toAlt flipAlt\nAction.optic.hip.toBase flipBase\n"
  "Candidate.inspect.1 inspectA\nCandidate.inspect.2 inspectB\n"
  "Candidate.reload.normal.1 normal normalAlt\nCandidate.reload.normal.2 normalB\n"
  "Candidate.reload.fast.1 fast\nCandidate.reload.fast.2 fastB\n";
 const std::string options="Lens.Magnification 0\nLens.PostProcess 1\nAmmo.chamber ON\nHud.crosshair.side 3620\n";
 const auto compact=pass(options+actions);
 const auto inserted=pass(empty+options+actions+empty);
 check(!std::memcmp(&compact,&inserted,sizeof(compact)));
 check(!compact.weapon[0]&&compact.chamber==ChamberOn);
 check(compact.actionDeclarations&&compact.lensDeclarations&&!compact.lensMagnification&&compact.lensPostProcess==1);
 const auto enemyHighlight=pass("Lens.Magnification 0\nLens.PostProcess 2\n");
 check(enemyHighlight.lensDeclarations&&!enemyHighlight.lensMagnification&&enemyHighlight.lensPostProcess==LensPostProcessEnemyHighlight);
 check(compact.sideHudIndex==3620);
 check(pass(header).sideHudIndex==HudNoOverride&&pass("Hud.crosshair.side\n").sideHudIndex==0);
 check(pass("Hud.crosshair.side OFF\n").sideHudIndex==0&&pass("Hud.crosshair.side 0\n").sideHudIndex==0);
 check(pass("Hud.crosshair.side 2147483647\n").sideHudIndex==HudMaximumIndex);
 check(!pass("Hud.crosshair.side 53\n").actionDeclarations);
 check(Equal(Select(compact,Deploy,0),"deploy1")&&Equal(Select(compact,Deploy,1),"deploy1Alt"));
 check(Equal(SelectAlternate(compact,Deploy,0),"deploy2")&&Equal(SelectAlternate(compact,Deploy,1),"deploy2"));
 check(Equal(Select(compact,FirstDeploy,0),"firstTrigger")&&!SelectAlternate(compact,FirstDeploy,0));
 check(Equal(Select(compact,IdleSide,1),"sideAlt")&&compact.actions[IdleHip].mode==Base&&compact.actions[IdleMain].mode==Base);
 check(!Select(compact,FireHip,0)&&!Select(compact,FireMain,0));
 check(Equal(Select(compact,SideIn,1),"enterAlt")&&Equal(Select(compact,MainToSide,0),"switch"));
 check(compact.actions[MainIn].mode==Base&&compact.actions[MainOut].mode==Base&&compact.actions[SideOut].mode==Base&&compact.actions[SideToMain].mode==Base);
 check(Equal(Select(compact,OpticHipAlt,0),"flipAlt")&&Equal(Select(compact,OpticHipBase,1),"flipBase"));
 check(!SelectAlternate(compact,OpticHipAlt,0)&&compact.actions[OpticMainAlt].mode==Base);
 check(Equal(compact.inspect[0].base,"inspectA")&&Equal(compact.inspect[1].base,"inspectB"));
 check(Equal(Select(compact,ReloadNormal,1),"normalAlt")&&Equal(SelectAlternate(compact,ReloadNormal,0),"normalB"));
 check(Equal(Select(compact,ReloadFast,0),"fast")&&Equal(SelectAlternate(compact,ReloadFast,0),"fastB"));
 check(!Select(compact,ReloadEmpty,0)&&!SelectAlternate(compact,ReloadEmpty,0));
 check(omitted.sideZoomFovMilli==SideZoomFovInherit);
 check(pass("Aim.side.zoomFov 0\n").sideZoomFovMilli==0);
 const auto sideFov=pass("aIm.SiDe.ZoOmFoV 0.825\n");
 check(sideFov.sideZoomFovMilli==825&&!sideFov.actionDeclarations);
 check(pass("Aim.side.zoomFov 3.000\n").sideZoomFovMilli==3000);
 const auto draws=pass("Sound.deploy.1 S_DrawA\nSound.deploy.2 off\nSound.deploy.first \"S Draw First\"\n");
 check(draws.actionDeclarations&&Equal(draws.deploySounds[0].name,"S_DrawA")&&draws.deploySounds[1].mode==Off&&Equal(draws.firstDeploySound.name,"S Draw First"));
 const auto optics=pass("Sound.optic.hip.toAlt S_FlipAlt\nSound.optic.hip.toBase S_FlipBack\n");
 check(Equal(optics.opticSounds[0].name,"S_FlipAlt")&&Equal(optics.opticSounds[1].name,"S_FlipBack"));

 Word slot=SlotCount,variant=0;
 check(Supported(WeaponProfileIdMcx,compact,slot));
 check(!Supported(WeaponProfileIdMk47,compact,slot)&&slot==Deploy);
 check(Supported(WeaponProfileIdMk47,draws,slot));
 check(!Supported(WeaponProfileIdMk47,optics,slot)&&slot==OpticHipAlt);
 const auto single=pass("Action.idle.sidezoom side\nCandidate.inspect.1 check\nCandidate.reload.normal.1 normal\n");
 check(Supported(WeaponProfileIdMk47,single,slot));
 check(!Supported(WeaponProfileCount,single,slot)&&slot==SlotCount);
 check(ActionInherited(single,ReloadFast)&&Equal(Select(single,ReloadFast,1),"normal"));
 const auto fastOff=pass("Candidate.reload.normal.1 normal\nCandidate.reload.fast.1 off\nCandidate.reload.fast.2 off\n");
 check(!ActionInherited(fastOff,ReloadFast)&&!Select(fastOff,ReloadFast,0)&&!SelectAlternate(fastOff,ReloadFast,0));
 auto inv=[](bool trigger,const char* name){return trigger==Equal(name,"firstTrigger");};
 check(References(compact,inv,slot,variant));
 auto missing=[](bool,const char* name){return !Equal(name,"normalAlt");};
 check(!References(compact,missing,slot,variant)&&slot==ReloadNormal&&variant==1);
 const auto missingInspect=pass("Candidate.inspect.2 absent\n");
 auto absent=[](bool,const char*){return false;};
 check(!References(missingInspect,absent,slot,variant)&&slot==InspectDeclarationStart+1&&variant==0);
 check(References(missingInspect,absent,slot,variant,false));
 const auto direct=pass(
  "Candidate.inspect.1 \"handling\\\\first Take.BAF\" | S_Inspect\n"
  "animationManager.length 0.40\n"
  "Sound.inspect.2 S_Second\n"
  "Candidate.INSPECT.2 \"native | Inspect\"\n"
  "AnimationManager.Length .75\n");
 check(Equal(direct.inspect[0].base,"handling/first Take.BAF")&&InspectBafName(direct.inspect[0].base));
 check(Equal(direct.inspect[1].base,"native | Inspect")&&!InspectBafName(direct.inspect[1].base));
 check(direct.actionLengths[InspectDeclarationStart]==.4f&&direct.actionLengths[InspectDeclarationStart+1]==.75f);
 check(Equal(direct.inspectSounds[0].name,"S_Inspect")&&Equal(direct.inspectSounds[1].name,"S_Second"));
 unsigned inventories=0;
 auto inspectInventory=[&inventories](bool trigger,const char* name){
  ++inventories;return !trigger&&Equal(name,"native | Inspect");
 };
 check(References(direct,inspectInventory,slot,variant)&&inventories==1);
 AuthoredInspect authored{};
 check(ReadAuthoredInspect(direct,authored)&&authored.length[0]==.4f&&authored.length[1]==.75f);
 auto different=authored;different.length[0]=.6f;
 check(!SameAuthoredInspect(authored,different));
 const auto defaultInspect=pass("Candidate.inspect.1 inspect.baf\nanimationManager.length\n");
 check(defaultInspect.actionLengths[InspectDeclarationStart]==0&&defaultInspect.actionLengths[InspectDeclarationStart+1]==0);
 const auto omittedInspect=pass("Candidate.inspect.1\nanimationManager.length .42\n");
 check(!omittedInspect.actionDeclarations&&omittedInspect.actionLengths[InspectDeclarationStart]==0);
 const auto duplicateBlank=pass("Candidate.inspect.1 inspect.baf\nanimationManager.length .4\n"
                                "Candidate.inspect.1\nanimationManager.length .6\n");
 check(duplicateBlank.actionLengths[InspectDeclarationStart]==.4f);
 for(const char* bad:{"../inspect.baf","a/../inspect.baf","/inspect.baf","C:/inspect.baf",
                      "handling/./inspect.baf","handling//inspect.baf",".baf","a./inspect.baf","inspect?.baf"}){
  const auto error=fail(std::string("Candidate.inspect.1 ")+bad+"\n",InvalidInspectPath);
  check(error.errorLine==1&&EqualCommand(error.command,"Candidate.inspect.1"));
 }
 for(const char* bad:{"-0.4","0","0.00",".","1e2","NaN","Inf","0.4.1","\"0.4\"",
                      "99999999999999999999999999999999999999999999999"}){
  const auto error=fail(std::string("Candidate.inspect.1 inspect.baf\nanimationManager.length ")+bad+"\n",UnsupportedValue);
  check(error.errorLine==2&&EqualCommand(error.command,"animationManager.length"));
 }
 fail("Candidate.inspect.1 inspect.baf\nanimationManager.length 0.4 0.6\n",Syntax);
 fail("Candidate.inspect.1 inspect.baf\nanimationManager.length 0.4\nanimationManager.length 0.6\n",UnknownField);
 fail("Candidate.inspect.1 inspect.baf\nSound.inspect.1 S_Inspect\nanimationManager.length 0.4\n",UnknownField);
 fail("Candidate.deploy.1 deploy\nanimationManager.length 0.4\n",UnknownField);
 fail("animationManager.length 0.4\n",UnknownField);
 const auto lengths=pass(
  "Action.deploy.first startup\nanimationManager.length .82\nSound.deploy.first startupCue\n"
  "Action.idle.sidezoom idle idleAlt\nanimationManager.length 1.2\n"
  "Action.aim.side.in enter\n"
  "Action.aim.mainToSide turn\nanimationManager.length .001\n"
  "Action.optic.hip.toAlt up\nanimationManager.length .42\n"
  "Action.optic.hip.toBase down\nanimationManager.length 60.0\n"
  "Candidate.reload.normal.1 normal\nanimationManager.length 2.4\n"
  "Candidate.reload.normal.2 normalAlt\nanimationManager.length 2.5\n"
  "Candidate.reload.fast.1 fast\nanimationManager.length 1.4\n"
  "Candidate.reload.fast.2 fastAlt\nanimationManager.length 1.5\n");
 for(const auto& expected : std::vector<std::pair<Word,float>>{
   {FirstDeploy,.82f},{IdleSide,1.2f},{SideIn,0.f},{MainToSide,.001f},{OpticHipAlt,.42f},
   {OpticHipBase,60.f},{ReloadNormal,2.4f},{ReloadFast,1.4f},
   {AlternateDeclarationStart+1,2.5f},{AlternateDeclarationStart+2,1.5f}}){
  check(lengths.actionLengths[expected.first]==expected.second);
 }
 check(AlternateActionLength(lengths,ReloadFast)==1.5f&&AlternateActionLength(lengths,Deploy)==0);
 check(pass("Candidate.reload.fast.2 off\nanimationManager.length .7\n").actionLengths[AlternateDeclarationStart+2]==0);
 check(pass("Action.aim.mainToSide\nanimationManager.length .8\n").actionLengths[MainToSide]==0);
 check(pass("Action.optic.hip.toAlt up\nanimationManager.length\n").actionLengths[OpticHipAlt]==0);
 fail("Candidate.deploy.2 deploy\nanimationManager.length 0.4\n",UnknownField);
 fail("Action.aim.side.in enter\nanimationManager.length .4\n",UnknownField);
 fail("Action.aim.mainToSide turn\nanimationBundle.fadeInTime 0.1\nanimationManager.length .4\n",UnknownField);
 fail("Action.deploy.first startup\nanimationManager.length 0.0009\n",UnsupportedValue);
 fail("Action.deploy.first startup\nanimationManager.length 60.01\n",UnsupportedValue);
 const std::string fadesIn="animationBundle.fadeInTime",fadesOut="animationBundle.fadeOutTime";
 const auto fades=pass(
  "Candidate.inspect.1 inspect.baf\nanimationManager.length .8\n"
  "rem controls may be separated by comments and blank lines\n"
  "animationBundle.fadeOutTime .18\n\nANIMATIONBUNDLE.FADEINTIME 0\nSound.inspect.1 cue\n"
  "Candidate.inspect.2 nativeBundle\nanimationBundle.fadeInTime .1\nanimationBundle.fadeOutTime\n"
  "Candidate.deploy.1 deploy\nanimationBundle.fadeInTime .3\n"
  "Candidate.deploy.2 deployAlt\nanimationBundle.fadeOutTime .4\n"
  "Action.deploy.first startup\nanimationBundle.fadeInTime 60.0\n"
  "Action.idle.sidezoom side sideAlt\nanimationBundle.fadeInTime .5\n"
  "Action.aim.side.in enter\nanimationBundle.fadeOutTime .6\n"
  "Action.aim.mainToSide turn\nanimationBundle.fadeInTime .7\n"
  "Action.optic.hip.toAlt up\nanimationBundle.fadeInTime .8\n"
  "Action.optic.hip.toBase down\nanimationBundle.fadeOutTime .9\n"
  "Candidate.reload.normal.1 normal\nanimationBundle.fadeInTime 1\n"
  "Candidate.reload.normal.2 normalAlt\nanimationBundle.fadeOutTime 2\n"
  "Candidate.reload.fast.1 fast\nanimationBundle.fadeOutTime 0\n"
  "Candidate.reload.fast.2 fastAlt\nanimationBundle.fadeInTime 3\n");
 const auto& inspectFirst=fades.fades[InspectDeclarationStart];
 check(fades.actionLengths[InspectDeclarationStart]==.8f&&inspectFirst.mask==(FadeIn|FadeOut)&&inspectFirst.fadeIn==0&&inspectFirst.fadeOut==.18f);
 const auto& inspectSecond=fades.fades[InspectDeclarationStart+1];
 check(inspectSecond.mask==FadeIn&&inspectSecond.fadeIn==.1f);
 for(const auto& reference : std::vector<std::pair<Word,float>>{
   {Deploy,.3f},{FirstDeploy,60.f},{IdleSide,.5f},{MainToSide,.7f},{OpticHipAlt,.8f},{ReloadNormal,1.f},{AlternateDeclarationStart+2,3.f}}){
  const auto& value=fades.fades[reference.first];
  check(value.mask==FadeIn&&value.fadeIn==reference.second);
 }
 for(const auto& reference : std::vector<std::pair<Word,float>>{
   {SideIn,.6f},{OpticHipBase,.9f},{ReloadFast,0.f},{AlternateDeclarationStart,.4f},{AlternateDeclarationStart+1,2.f}}){
  const auto& value=fades.fades[reference.first];
  check(value.mask==FadeOut&&value.fadeOut==reference.second);
 }
 check(fades.fades[MainOut].mask==0&&fades.fades[FireHip].mask==0);
 check(pass("Candidate.inspect.1\n"+fadesIn+" .5\n"+fadesOut+" 0\n").fades[InspectDeclarationStart].mask==0);
 check(pass("Candidate.reload.normal.2 off\n"+fadesOut+" .5\n").fades[AlternateDeclarationStart+1].mask==0);
 check(pass("Action.aim.side.in a\n"+fadesIn+" .5\nAction.aim.side.in\n"+fadesIn+" .7\n").fades[SideIn].fadeIn==.5f);
 check(pass("Action.idle.sidezoom idle\n"+fadesIn+"\n"+fadesOut+"\n").fades[IdleSide].mask==0);
 for(const char* bad:{"-0.4",".","61","60.01","1e2","NaN","Inf","0.4.1","\"0.4\""}){
  const auto error=fail("Candidate.inspect.1 inspect.baf\n"+fadesIn+" "+bad+"\n",UnsupportedValue);
  check(error.errorLine==2&&EqualCommand(error.command,fadesIn.c_str()));
 }
 fail("Candidate.inspect.1 inspect.baf\n"+fadesOut+" 0.4 0.6\n",Syntax);
 fail("Candidate.inspect.1 inspect.baf\n"+fadesIn+"\n"+fadesIn+" .5\n",Duplicate);
 fail("Candidate.inspect.1 inspect.baf\nSound.inspect.1 cue\n"+fadesIn+"\n",UnknownField);
 fail("Action.aim.side.in enter\nAim.side.zoomFov 0.8\n"+fadesOut+" .5\n",UnknownField);
 fail(fadesIn+" .5\n",UnknownField);
 fail(fadesOut+"\n",UnknownField);
 const auto missingAlternative=pass("Candidate.reload.fast.2 present absent\n");
 check(!References(missingAlternative,absent,slot,variant));
 check(DeclarationSlot(slot)==ReloadFast&&slot>=AlternateDeclarationStart);
 auto missingAlt=[](bool,const char* name){return Equal(name,"present");};
 check(!References(missingAlternative,missingAlt,slot,variant)&&variant==1);

 const std::string inlineSound=
  "Candidate.inspect.1 inspectA | S_InspectA\n"
  "candidate.INSPECT.2 \"inspect | B\" | \"S Inspect B\"\n"
  "Candidate.reload.normal.1 \"normal BASE\" \"normal ALT\" | S_Normal\n"
  "Candidate.reload.normal.2 normalB | \"off\"\n"
  "Candidate.reload.fast.1 fastA | off\n"
  "Candidate.reload.fast.2 fastB | S_FastB";
 const std::string numberedSound=
  "Candidate.inspect.1 inspectA\nSound.inspect.1 S_InspectA\n"
  "Candidate.inspect.2 \"inspect | B\"\nSound.inspect.2 \"S Inspect B\"\n"
  "Candidate.reload.normal.1 \"normal BASE\" \"normal ALT\"\nSound.reload.normal.1 S_Normal\n"
  "Candidate.reload.normal.2 normalB\nSound.reload.normal.2 \"off\"\n"
  "Candidate.reload.fast.1 fastA\nSound.reload.fast.1 off\n"
  "Candidate.reload.fast.2 fastB\nSound.reload.fast.2 S_FastB\n";
 const auto inlineProfile=pass(inlineSound),numberedProfile=pass(numberedSound);
 check(!std::memcmp(&inlineProfile,&numberedProfile,sizeof(inlineProfile)));
 check(Equal(inlineProfile.inspect[1].base,"inspect | B")&&Equal(inlineProfile.inspectSounds[1].name,"S Inspect B"));
 check(inlineProfile.sounds[SoundReloadFast].mode==Off&&inlineProfile.alternateReloadSounds[SoundReloadNormal].mode==Explicit);
 const auto names=pass("Action.idle.sidezoom \"中文 动作 \\\"quoted\\\" \\\\clip\"\nAction.deploy.first \"off\"\n");
 check(Equal(names.actions[IdleSide].base,"中文 动作 \"quoted\" \\clip"));
 check(names.actions[FirstDeploy].mode==Explicit&&Equal(names.actions[FirstDeploy].base,"off"));

 for(const char* key:{
  "WeaponProfile.version","WeaponProfile.weapon","Aim.dedicated","Pose.idle.native","Pose.move.native",
  "Action.idle","Action.idle.hip","Action.idle.main","Action.idle.side","Action.idle.side.base",
  "Action.idle.sidezoom.alt","Action.move","Action.move.hip","Action.move.main","Action.move.side",
  "Action.aim.main.in","Action.aim.main.out","Action.aim.side.out","Action.aim.sideToMain","Aim.exit.speed",
  "Action.deploy","Action.deploy.alternate","Action.deploy.first.alternate","Action.deploy.first.base",
  "Candidate.deploy.first.1","Candidate.deploy.first.2","Candidate.deploy.0","Candidate.deploy.3",
  "Action.optic.main.toAlt","Action.optic.main.toBase","Action.optic.hip.toAlt.alternate",
  "Candidate.optic.hip.toAlt.1","Candidate.optic.main.toBase.2",
  "Action.inspect.1","Candidate.inspect.3","Candidate.inspect.4","Sound.inspect.3","Sound.inspect.4",
  "Action.reload.normal","Action.reload.fast","Action.reload.normal.alternate",
  "Candidate.reload.normal.1.base","Candidate.reload.normal.1.alt","Candidate.reload.empty.1",
  "Action.reload.empty","Action.reload.emptyFast","Sound.reload.empty.1","Sound.reload.emptyFast",
  "Sound.reload.normal","Sound.reload.fast.alternate","Reload.normal.timeMs","Reload.fast.timeMs",
  "Reload.fast.speed","Reload.empty.timeMs","Hud.crosshair.hip","Hud.crosshair.main","Sound.deploy.3",
  "unknown.command",
 }) {
  fail(header+key+" value\n",UnknownField);
  fail(header+key+"\n",UnknownField);
 }
 for(const auto& conflict:std::vector<std::pair<std::string,std::string>>{
  {"Candidate.inspect.1 one\n","Candidate.inspect.1 two\n"},
  {"Candidate.deploy.2 one two\n","CANDIDATE.DEPLOY.2 two\n"},
  {"Action.deploy.first one\n","Action.deploy.first two\n"},
  {"Action.optic.hip.toAlt one\n","Action.optic.hip.toAlt two\n"},
  {"Action.idle.sidezoom one two\n","Action.idle.sidezoom two\n"},
  {"Candidate.inspect.2 action | one\n","Sound.inspect.2 two\n"},
  {"Candidate.reload.normal.1 action | one\n","Sound.reload.normal.1 two\n"},
  {"Candidate.reload.fast.2 action | one\n","Sound.reload.fast.2 two\n"},
  {"Hud.crosshair.side 4\n","Hud.crosshair.side off\n"},
  {"Lens.Magnification 0\n","Lens.Magnification 1\n"},
  {"Lens.PostProcess 0\n","Lens.PostProcess 1\n"},
  {"Ammo.chamber on\n","Ammo.chamber off\n"},
  {"Aim.side.zoomFov 0.8\n","Aim.side.zoomFov 0.7\n"},
  {"Sound.deploy.first one\n","SOUND.DEPLOY.FIRST two\n"},
  {"Sound.deploy.2 off\n","Sound.deploy.2 cue\n"},
  {"Sound.optic.hip.toAlt one\n","Sound.optic.hip.toAlt two\n"},
 }){
  fail(conflict.first+empty+conflict.second,Duplicate);
  fail(conflict.second+empty+conflict.first,Duplicate);
 }
 fail(header+"Action.holster",RetiredAction);
 for(const char* key:{"Action.fire.hip","Action.fire.main","Action.fire.side","AcTiOn.FiRe.MaIn.base"}){
  fail(header+key,RetiredFireAction);
  fail(header+key+" fire",RetiredFireAction);
 }
 fail(header+"Action.deploy.first one two",WrongReferenceType);
 fail(header+"Action.optic.hip.toBase one two",WrongReferenceType);
 fail(header+"Candidate.inspect.1 one two",WrongReferenceType);
 fail(header+"Candidate.deploy.2 action | sound",WrongReferenceType);
 for(const char* invalid:{"Action.idle.sidezoom off","Action.idle.sidezoom -","Action.deploy.first -",
   "Candidate.reload.normal.1 normal -","Candidate.reload.fast.2 fast off","Lens.PostProcess 3","Lens.Magnification 2",
   "Lens.Magnification \"0\"","Ammo.chamber yes","Hud.crosshair.side yes","Hud.crosshair.side hip","Hud.crosshair.side ads",
   "Hud.crosshair.side -1","Hud.crosshair.side 2147483648","Hud.crosshair.side 4294967295","Hud.crosshair.side 0x04",
   "Hud.crosshair.side \"4\"","Hud.crosshair.side 4.0","Action.aim.side.in \"\"",
   "Aim.side.zoomFov -0.5","Aim.side.zoomFov 0.8000","Aim.side.zoomFov 0.","Aim.side.zoomFov \"0.8\"",
   "Aim.side.zoomFov 3.001","Aim.side.zoomFov nan","Aim.side.zoomFov 0,8","Aim.side.zoomFov 8e-1"})
  fail(header+invalid,UnsupportedValue);
 for(const char* invalid:{"Action.idle.sidezoom a b c","Action.idle.sidezoom \"x\"garbage",
      "Candidate.inspect.1 | s","Candidate.inspect.1 a |","Candidate.inspect.1 a |s",
      "Candidate.inspect.1 a| s","Candidate.inspect.1 a | s extra","Candidate.inspect.1 a | s | t",
      "Action.aim.side.in \"bad\\u0061\"","Action.aim.side.in \"unterminated","Sound.reload.normal.1 voice other",
      "Action.aim.side.in bad\"name","Action.aim.side.in \"bad\tname\"","Action.aim.side.in \"bad\nname\""})
  fail(header+invalid,Syntax);
 fail(header+"Candidate.inspect.1 a | \"\"",UnsupportedValue);
 fail(header+"Action.idle.sidezoom "+std::string(96,'x'),UnsupportedValue);
 const auto maxName=pass(header+"Action.idle.sidezoom \""+std::string(93,'x')+"é\"");
 check(std::strlen(maxName.actions[IdleSide].base)==95);
 fail(header+"Action.idle.sidezoom \""+std::string(94,'x')+"é\"",UnsupportedValue);
 fail("",TooLarge);fail(std::string(MaxBytes+1,'x'),TooLarge);
 fail("{}",LegacyFormat);fail("\xef\xbb\xbf \r\nrem old\n{\"version\":1}",LegacyFormat);fail("[]",LegacyFormat);
 const auto bom=pass("\xef\xbb\xbf  REM UTF-8 comment 中文\r\n\rLENS.POSTPROCESS\t1\rAmmo.chamber ON\n");
 check(bom.lensPostProcess==1&&bom.chamber==ChamberOn);
 for(const std::string& invalid:{std::string("\xc0\x80",2),std::string("\xed\xa0\x80",3),std::string("\xf4\x90\x80\x80",4),std::string("\xe4\xb8",2),std::string("\xff",1),std::string("\0",1)})
  fail(header+"rem "+invalid+"\n",Syntax);
 for(const char* newline:{"\r\n","\r","\n"}){
  const auto err=fail(std::string("rem first")+newline+"Lens.Magnification"+newline+"  Action.typo nope",UnknownField);
  check(err.errorLine==3&&err.errorColumn==3&&Equal(err.command,"Action.typo"));
 }
 std::string maximum=header+"rem ";maximum.append(MaxBytes-maximum.size(),'x');pass(maximum);
 std::mt19937 random(495);
 for(unsigned n=0;n<10000;n++){
  std::string text=(n%2)?header:"";unsigned length=random()%300;
  for(unsigned i=0;i<length;i++)text.push_back((char)(random()%256));
  Parser fuzz;Profile output;fuzz.Read(text.data(),(Word)text.size(),output);check(fuzz.errorAt<=text.size());
 }
 const std::string structured=header+actions+numberedSound;
 const char mutations[]=" \t\n\r.\"\\#{}[]|0123456789abcdefOFFrem";
 for(unsigned n=0;n<5000;n++){
  std::string text=structured;unsigned changes=1+random()%8;
  for(unsigned i=0;i<changes;i++){
   unsigned pos=random()%text.size();
   if(random()%3==0)text.erase(pos,1);else text.insert(text.begin()+pos,mutations[random()%(sizeof(mutations)-1)]);
  }
  Parser fuzz;Profile output;fuzz.Read(text.data(),(Word)text.size(),output);check(fuzz.errorAt<=text.size());
 }
 Parser reused;Profile reusedOutput;
 check(reused.Read(actions.data(),(Word)actions.size(),reusedOutput));
 check(!reused.Read("{}",2,reusedOutput)&&reused.error==LegacyFormat);
 check(reused.Read(header.data(),(Word)header.size(),reusedOutput)&&reused.error==Okay);
 check(!std::memcmp(&omitted,&reusedOutput,sizeof(omitted)));
 std::printf("PASS %u checks: production parser, strict schema and malformed-input sweep\n",checks);
}

#ifdef BF2OE_PROFILE_TEXT_DLL
static DWORD WINAPI RunProfileTextFixture(void*){
 RunProfileTextChecks();
 auto* report=std::fopen("fixture-result.txt","wb");
 if(!report)std::abort();
 std::fprintf(report,"PASS %u checks: production strict parser/policy and combined animation/sound declarations\n",checks);
 std::fclose(report);
 return 0;
}
extern "C" __declspec(dllexport) void __stdcall Run(void*,void*,char*,int){
 // This fixture keeps many full Profiles on its stack for equality checks.
 HANDLE worker=CreateThread(nullptr,4u*1024u*1024u,RunProfileTextFixture,nullptr,STACK_SIZE_PARAM_IS_A_RESERVATION,nullptr);
 if(!worker||WaitForSingleObject(worker,INFINITE)!=WAIT_OBJECT_0)std::abort();
 CloseHandle(worker);
}
#else
int main(){RunProfileTextChecks();return 0;}
#endif
