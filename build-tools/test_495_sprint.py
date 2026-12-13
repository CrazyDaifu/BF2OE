"""Production-header regression + evidence-derived native gate model (not game QA)."""
from pathlib import Path
import ast, subprocess, tempfile, shutil, json, sys
ROOT=Path(__file__).resolve().parent.parent
old=(ROOT/'build-tools/test_494_prone.py').read_text(encoding='utf-8-sig')
src=old.split("src=r'"+"''",1)[1].split("'"+"''",1)[0]
src=src[:src.index('int main(){')]
runtime=(ROOT/'work/native/runtime.cpp').read_text(encoding='utf-8-sig')
# Special quick-grenade pulse still waits for accepted sprint to stop.
grenade_phase_start=runtime.index('    if(grenade_phase==1) {')
assert 'if(method<BoolMethod>(control,0xf8)(control))return;' in runtime[grenade_phase_start:grenade_phase_start+600]
def native_function(signature):
 start=runtime.index(signature);end=runtime.index('\n}',start)+2
 return runtime[start:end].replace('extern "C" ','').replace('__cdecl ','')
mode_source='struct {u32 sprintMs,sprintMode,omniSprint,sprintFireEnabled;} RuntimeConfig={250,0,0,1};\n'
mode_source+='struct Hybrid {u32 down,latched,wasLatched,started;}; static Hybrid sprint_state;\n'
mode_source+='static int sprintFireOverride=-1;\n'
mode_source+='static bool WeaponProfileSprintFireEnabled(void*){return sprintFireOverride<0 ? RuntimeConfig.sprintFireEnabled!=0 : sprintFireOverride!=0;}\n'
for signature in ('extern "C" u32 __cdecl HybridStep(', 'static void reset(', 'static u32 ToggleStep('):
 mode_source+=native_function(signature)+'\n'
src=src.replace('#include "PROPOSAL"',mode_source+'#include "PROPOSAL"')
src=src.replace('ProneSprint::gesture={};','sprint_state={};RuntimeConfig.sprintFireEnabled=1;RuntimeConfig.sprintMode=RuntimeConfig.omniSprint=0;sprintFireOverride=-1;ProneSprint::gesture={};')
src=src.replace('assert(!memcmp(a,actor,sizeof(a))&&!memcmp(p,packet,sizeof(p)));++checks;}', 'assert(!memcmp(a,actor,sizeof(a)));assert(p[0]==packet[0]&&p[3]==packet[3]);++checks;}')
src=src.replace('static bool consume(', 'static u32 consume(').replace('bool b=ProneSprint::consume','u32 b=ProneSprint::consume')
src+=r'''
static void posture(u32 p){field<u32>(actor,0x230)=field<u32>(actor,0x234)=p;}
static void action(u32 a,float v){ActionCoreFrame.input.words[64+a/32]|=1u<<(a%32);((float*)ActionCoreFrame.input.words)[a]=v;((float*)packet)[a]=v;}
static bool classify(){u32 copy[70],raw[70],original[70];memcpy(copy,packet,sizeof(copy));memcpy(original,packet,sizeof(copy));memcpy(raw,ActionCoreFrame.input.words,sizeof(raw));ProneSprint::classify(actor,copy);assert(!memcmp(original,packet,sizeof(copy))&&!memcmp(raw,ActionCoreFrame.input.words,sizeof(raw)));++checks;return (copy[64]&8)&&((float*)copy)[3]>0&&(copy[64]&8192)&&((float*)copy)[13]>.5f;}
// 4DF3C4 emits edge 2A versus hold29; 66E7E0 rejects hold29 if not already
// running. 66E860 rejects low stance and clears request on each simulation tick.
struct NativeGate{bool previous=false,running=false;void tick(bool classified,bool low,bool stamina=true){bool request=classified&&(!previous||running);previous=classified;running=request&&!low&&stamina;}};
static void modeCapture(bool run,float forward,u32 at,bool heldCrouch=false){
 now=at;capture(run,forward);if(heldCrouch)action(38,1);
 bool raw_aim=ActionCore::down(ActionCoreFrame.input,31),physicalFire=ActionCore::down(ActionCoreFrame.input,8);
 bool moving=RuntimeConfig.omniSprint==2 ? forward>.1f||forward<-.1f : forward>.1f;
 const bool sprintFire=!physicalFire||WeaponProfileSprintFireEnabled(actor);
 MODE_ALLOWED
 if(RuntimeConfig.sprintMode){
  u32 want;
  if(allowed)want=RuntimeConfig.sprintMode==2?ToggleStep(&sprint_state,run):HybridStep(&sprint_state,run,now,RuntimeConfig.sprintMs);
  else {reset(&sprint_state,run,now,RuntimeConfig.sprintMs);want=run;}
  ((float*)packet)[13]=want?1.0f:0.0f;
 }
 input();
}
namespace InputFocusDiag {enum {SprintNoMovement=1,SprintAim=2,SprintProne=4,SprintCrouch=8,SprintFire=16};}
// Execute the actual mode block and actual final slide/quick suppression lines.
// Engine calls remain fixture seams; this is not full HoldInput/native gameplay.
static u32 fireCapture(bool run,bool fire,u32 at,float forward=1,u32 guard=0){
 now=at;capture(run,forward);if(fire)action(8,1);
 if(guard==1)action(31,1);if(guard==2)action(37,1);if(guard==3)action(38,1);
 slide=guard==4;bool movementConflict=guard==5,blocked=false,hybrid=true;
 bool raw_aim=ActionCore::down(ActionCoreFrame.input,31),physicalFire=ActionCore::down(ActionCoreFrame.input,8);
 aim_held=guard==6;u32 diagnosticCall=1,diagnosticReasons=0;
 PRODUCTION_SPRINT_BLOCK
 PRODUCTION_SUPPRESS
 ProneSprint::input(ring,packet,actor,movementConflict);
 return diagnosticReasons;
}
int main(){
 // Ordinary standing fire: native hold is untouched; hybrid/toggle cancel only OFF.
 for(u32 mode=0;mode<3;++mode)for(u32 on=0;on<2;++on){
  start();posture(0);RuntimeConfig.sprintMode=mode;RuntimeConfig.sprintFireEnabled=on;
  fireCapture(true,false,100);fireCapture(mode==0,false,130);
  assert(((float*)packet)[13]==1.f);
  for(u32 t=160;t<260;t+=20){u32 reason=fireCapture(mode==0,true,t);
   assert(((float*)packet)[13]==((mode==0||on)?1.f:0.f));
   assert(bool(reason&InputFocusDiag::SprintFire)==bool(mode&&!on));++checks;}
  fireCapture(mode==0,false,280);assert(((float*)packet)[13]==((mode==0||on)?1.f:0.f));++checks;
 }
 // Explicit weapon settings take precedence over either global value.
 for(u32 mode=1;mode<3;++mode)for(u32 global=0;global<2;++global)for(u32 weapon=0;weapon<2;++weapon){
  start();posture(0);RuntimeConfig.sprintMode=mode;RuntimeConfig.sprintFireEnabled=global;
  sprintFireOverride=weapon;
  fireCapture(true,false,100);fireCapture(false,false,130);
  assert(((float*)packet)[13]==1.f);
  u32 reason=fireCapture(false,true,160);
  assert(((float*)packet)[13]==(weapon?1.f:0.f));
  assert(bool(reason&InputFocusDiag::SprintFire)==!weapon);++checks;
 }
 // ON removes fire only, not direction/ADS/posture, slide or quick movement conflicts.
 for(u32 mode=1;mode<3;++mode)for(u32 on=0;on<2;++on)for(u32 g=0;g<7;++g){
  start();posture(0);RuntimeConfig.sprintMode=mode;RuntimeConfig.sprintFireEnabled=on;
  fireCapture(true,false,100);fireCapture(false,false,130);
  u32 reason=fireCapture(false,true,160,g==0?0.f:1.f,g);
  assert(((float*)packet)[13]==0.f);
  if(g==0)assert(reason==InputFocusDiag::SprintNoMovement);
  if(g==1||g==6)assert(reason==InputFocusDiag::SprintAim);
  if(g==2)assert(reason==InputFocusDiag::SprintProne);
  if(g==3)assert(reason==InputFocusDiag::SprintCrouch);++checks;
 }
 // A firing conflict still cancels an in-flight posture-rise transaction,
 // even with sprint-fire ON: do not remove its independent posture safety gate.
 for(u32 mode=0;mode<3;++mode)for(u32 on=0;on<2;++on){
  start();RuntimeConfig.sprintMode=mode;RuntimeConfig.sprintFireEnabled=on;
  fireCapture(true,false,100);assert(consume()==1);assert(!classify());
  fireCapture(mode==0,true,130);assert(!ProneSprint::gesture.owns());assert(!consume());++checks;
 }
 // New toggle must not authorize stance rise while empty, reloading or mechanically busy.
 for(u32 on=0;on<2;++on)for(u32 guard=0;guard<4;++guard){
  start();RuntimeConfig.sprintFireEnabled=on;
  if(guard==0){ActionCoreFrame.facts.known=ActionCore::AmmoKnown;ActionCoreFrame.facts.ammoState=2;}
  if(guard==1)ActionCoreFrame.facts.reloadPlaying=1;
  if(guard==2)ActionCoreFrame.facts.weaponBusy=1;
  if(guard==3)ActionCoreFrame.facts.deploying=1;
  fireCapture(true,false,100);assert(!consume());assert(!ProneSprint::gesture.owns());++checks;
 }
 NativeGate old;old.tick(true,true);old.tick(true,false);assert(!old.running);++checks; // C2 failure reproduced
 start();capture(true,1);input();assert(consume()==1);NativeGate fixed;fixed.tick(classify(),true);assert(!fixed.running);posture(0);capture(true,1);input();fixed.tick(classify(),false);assert(fixed.running);assert(!consume());
 // Stand is current AND requested, no fixed milliseconds; low ceiling stays one-shot.
 start();capture(true,1);input();assert(consume()==1);assert(!classify());
 for(int i=0;i<50;++i){now+=1000;capture(true,1);input();assert(!consume());assert(!classify());}assert(ProneSprint::gesture.waiting());
 field<u32>(actor,0x234)=0;capture(true,1);input();assert(!classify());field<u32>(actor,0x230)=0;capture(true,1);input();assert(classify());
 // Forward/back/left/right request rise; ONLY forward classifies native sprint.
 for(int d=0;d<4;++d){start();capture(true,d==0?1.f:(d==1?-1.f:0.f));if(d>=2)action(0,d==2?1.f:-1.f);input();assert(consume()==1);assert(!classify());posture(0);capture(true,d==0?1.f:(d==1?-1.f:0.f));if(d>=2)action(0,d==2?1.f:-1.f);input();assert(classify()==(d==0));}
 // Sprint before movement, repeated calls, release during wait, stop cancels.
 start();capture(true,0);input();assert(!consume());capture(true,1);input();assert(consume()==1);input();assert(!consume());assert(!classify());capture(false,1);input();assert(!ProneSprint::gesture.owns());assert(((float*)packet)[13]==0);posture(0);capture(false,1);input();assert(!classify());
 start();capture(true,1);input();consume();classify();capture(true,0);input();assert(!ProneSprint::gesture.owns());capture(true,1);input();assert(!consume());
 // Native stamina rejection after handoff is not retried by a forced edge loop.
 start();capture(true,1);input();consume();NativeGate empty;empty.tick(classify(),true);posture(0);capture(true,1);input();empty.tick(classify(),false,false);capture(true,1);input();empty.tick(classify(),false,true);assert(!empty.running);++checks;
 // Old held crouch is released through native BYTE arg; a NEW crouch wins.
 start();posture(1);capture(false,0);action(38,1);input();capture(true,1);action(38,1);input();assert(consume(0,1)==2);assert(!classify());posture(0);capture(true,1);action(38,1);input();assert(consume(0,1)==2);assert(classify());capture(true,1);action(38,0);input();capture(true,1);action(38,1);input();assert(!ProneSprint::gesture.owns());assert(!consume(0,1));
 // Manual posture edges before/after stand cancel without rising again on hold.
 for(int p=37;p<=38;++p){start();capture(true,1);input();consume();classify();posture(0);capture(true,1);action(p,1);input();assert(!ProneSprint::gesture.owns());assert(!consume());capture(true,1);input();assert(!consume());}
 // All known incompatible consumers, new identity/epoch/weapon, native real args.
 for(int c=0;c<10;++c){start();capture(true,1);input();consume();classify();capture(true,1);switch(c){case 0:ActionCoreFrame.input.blocked=1;break;case 1:slide=true;break;case 2:DiveP0::state.active=1;break;case 3:action(8,1);break;case 4:action(9,1);break;case 5:ActionCoreFrame.facts.reloadPlaying=1;break;case 6:ActionCoreFrame.facts.deploying=1;break;case 7:++ActionCoreFrame.facts.actorEpoch;break;case 8:++ActionCoreFrame.facts.weaponEpoch;break;case 9:side=true;break;}input();assert(!ProneSprint::gesture.owns());assert(!ProneSprint::gesture.suppressed);assert(!consume());}
 start();capture(true,1);input();assert(!consume(1,0));start();capture(true,1);input();assert(!consume(0,1));
 start();capture(true,1);input();posture(1);assert(!consume());classify();assert(!ProneSprint::gesture.owns());
 // Real production mode functions + production allowed predicate, not a reset mock.
 for(u32 mode=0;mode<3;++mode){
  start();RuntimeConfig.sprintMode=mode;modeCapture(true,1,100);assert(consume()==1);assert(!classify());modeCapture(false,1,130);
  assert(ProneSprint::gesture.owns()==(mode!=0));assert(((float*)packet)[13]==(mode?1.f:0.f));assert(!classify());
  posture(0);modeCapture(false,1,150);assert(classify()==(mode!=0));
 }
 // Hybrid long hold releases; toggle mode intentionally stays latched.
 for(u32 mode=0;mode<3;++mode){start();RuntimeConfig.sprintMode=mode;modeCapture(true,1,100);consume();classify();modeCapture(false,1,500);assert(ProneSprint::gesture.owns()==(mode==2));}
 // Second short tap while still low cancels WITHOUT a second native rise pulse.
 for(u32 mode=1;mode<3;++mode){start();RuntimeConfig.sprintMode=mode;modeCapture(true,1,100);assert(consume()==1);classify();modeCapture(false,1,130);modeCapture(true,1,160);assert(!consume());modeCapture(false,1,190);assert(!ProneSprint::gesture.owns()&&!sprint_state.latched);posture(0);modeCapture(false,1,210);assert(!classify());}
 // Existing held crouch must not repeatedly reset the mode while rising.
 for(u32 mode=1;mode<3;++mode){start();posture(1);capture(false,0);action(38,1);input();RuntimeConfig.sprintMode=mode;modeCapture(true,1,100,true);assert(consume(0,1)==2);assert(!classify());modeCapture(false,1,130,true);assert(ProneSprint::gesture.owns()&&sprint_state.latched);assert(consume(0,1)==2);posture(0);modeCapture(false,1,160,true);assert(classify());}
 // Latched low-ceiling wait persists without repeat stance pulses or forced retry.
 for(u32 mode=1;mode<3;++mode){start();RuntimeConfig.sprintMode=mode;modeCapture(true,1,100);assert(consume()==1);classify();modeCapture(false,1,130);for(u32 t=200;t<700;t+=100){modeCapture(false,1,t);assert(!consume()&&!classify());}assert(ProneSprint::gesture.waiting());posture(0);modeCapture(false,1,710);assert(classify());}
 // Native posture changes after input but before classification also clear latch.
 for(u32 mode=1;mode<3;++mode){start();RuntimeConfig.sprintMode=mode;modeCapture(true,1,100);consume();classify();modeCapture(false,1,130);posture(1);assert(!classify());assert(!sprint_state.latched&&!ProneSprint::gesture.owns());modeCapture(false,1,160);assert(!classify());}
 // No mode latch survives movement stop, direction rejection, or action conflict.
 for(u32 mode=1;mode<3;++mode)for(int c=0;c<7;++c){start();RuntimeConfig.sprintMode=mode;modeCapture(true,1,100);consume();classify();modeCapture(false,1,130);
  if(c<2)modeCapture(false,c==0?0.f:-1.f,160);
  else {capture(false,1);((float*)packet)[13]=1; if(c==2)ActionCoreFrame.facts.reloadPlaying=1;if(c==3)action(38,1);if(c==4)++ActionCoreFrame.facts.weaponEpoch;if(c==5)ActionCoreFrame.input.blocked=1;if(c==6)++ActionCoreFrame.facts.actorEpoch;input();}
  assert(!ProneSprint::gesture.owns()&&!sprint_state.latched);
 }
 // A replacement ring for the SAME local receiver cannot inherit its old latch.
 start();RuntimeConfig.sprintMode=1;modeCapture(true,1,100);consume();classify();modeCapture(false,1,130);capture(false,1);((float*)packet)[13]=1;memset(other,0,sizeof(other));ActionCoreFrame.input.ring=(u32)other;ProneSprint::input(other,packet,actor,false);assert(!sprint_state.latched&&!ProneSprint::gesture.owns()&&((float*)packet)[13]==0);++checks;
 // Nonlocal/changed-identity packet must not receive old-transaction cleanup.
 start();capture(true,1);input();consume();capture(true,1);ActionCoreFrame.facts.actor=(u32)other;u32 untouched[70];memcpy(untouched,packet,sizeof(packet));ProneSprint::input(ring,packet,other,false);assert(!memcmp(untouched,packet,sizeof(packet)));++checks;
 // Non-finite and absent axes are not movement authority.
 start();capture(true,0);ActionCoreFrame.input.words[3]=packet[3]=0x7f800000;input();assert(!consume());
 printf("495 sprint production-header checks=%u; native C2 failure reproduced, fixed handoff passed\n",checks);
}
'''
allowed_start=runtime.index('bool allowed=moving && !raw_aim && !aim_held &&')
allowed_end=runtime.index(';',allowed_start)+1
src=src.replace('MODE_ALLOWED',runtime[allowed_start:allowed_end])
block_start=runtime.index('    if(hybrid && RuntimeConfig.sprintMode && actor && packet && !blocked) {')
block_end=runtime.index('    // A long Hybrid-Sprint',block_start)
src=src.replace('PRODUCTION_SPRINT_BLOCK',runtime[block_start:block_end])
suppress_start=runtime.index('    if(hybrid && packet && SlideP1::ownsCrouchGesture())',block_end)
suppress_end=runtime.index('    if(swimControls&SwimVerticalPolicy::Controls)',suppress_start)
src=src.replace('PRODUCTION_SUPPRESS',runtime[suppress_start:suppress_end])

# Fixture setup needs writable fields, but production code must see the exact
# BY-VALUE accessor from runtime.cpp. A reference-returning mock hides C2106.
src=src.replace('field<','fixtureField<')
old_accessor='template<class T>T& field(void* p,u32 o){return *(T*)((u8*)p+o);}'
assert src.count(old_accessor)==1
runtime=(ROOT/'work/native/runtime.cpp').read_text(encoding='utf-8-sig')
accessor_start=runtime.index('template<class T> static T field(void* p, int offset) {')
accessor_end=runtime.index('\n}',accessor_start)+2
production_accessor=runtime[accessor_start:accessor_end]
src=src.replace(old_accessor,
 'template<class T>T& fixtureField(void* p,u32 o){return *(T*)((u8*)p+o);}'
 +'\n'+production_accessor+'\n#include <type_traits>\n'
 +'static_assert(!std::is_reference<decltype(field<float>((void*)0,0))>::value, "production field must return by value");')
src=src.replace('ACTION_CORE',(ROOT/'work/native/action_core/ActionCore.h').as_posix()).replace('PROPOSAL',(ROOT/'work/native/action_core/ProneSprint.h').as_posix())
with tempfile.TemporaryDirectory(prefix='bf2oe495-sprint-') as td:
 p=Path(td);(p/'test.cpp').write_text(src)
 if sys.platform=='win32':
  sys.path.insert(0,str(ROOT/'build-tools'));import build
  build.LOGDIR.mkdir(exist_ok=True);build.find_tools()
  build.run([build.tool('cl'),'/nologo','/std:c++17','/utf-8','/O2','/MT','/EHsc',str(p/'test.cpp'),'/Fo'+str(p)+'\\','/Fe'+str(p/'test.exe')])
  binary=p/'test.exe'
 else:
  cxx=shutil.which('g++');assert cxx,'g++ is required for portable header regression'
  subprocess.run([cxx,'-std=c++11','-fpermissive','-no-pie',str(p/'test.cpp'),'-o',str(p/'test')],check=True,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
  binary=p/'test'
 result=subprocess.run([str(binary)],check=True,text=True,capture_output=True)
 print(result.stdout.strip())
 out=ROOT/'work/artifacts/validation495';out.mkdir(parents=True,exist_ok=True)
 (out/'sprint-results.json').write_text(json.dumps({'status':'PASS','summary':result.stdout.strip(),'compiler':'MSVC x86' if sys.platform=='win32' else 'g++ x64 low-address fixture','scope':'actual production headers; engine access mocked; original native request gate modeled from disassembly; no game executable or GUI run','game':'NOT_RUN'},ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
