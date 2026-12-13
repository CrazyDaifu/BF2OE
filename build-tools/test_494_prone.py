# Historical 4.9.4 template fixture; not valid against the 4.9.5 handoff.
# For current sources run: python -B build-tools/test_495_sprint.py
from pathlib import Path
import sys,json
ROOT=Path(__file__).resolve().parent.parent;BASE=ROOT/'work/artifacts/validation494';BASE.mkdir(parents=True,exist_ok=True);sys.path.insert(0,str(ROOT/'build-tools'));import build
build.LOGDIR.mkdir(exist_ok=True);build.find_tools()
src=r'''
#include <cassert>
#include <cstdio>
#include <cstring>
typedef unsigned int u32;typedef unsigned char u8;
template<class T>T& field(void* p,u32 o){return *(T*)((u8*)p+o);}
#include "ACTION_CORE"
namespace ActionCore{struct Frame{u32 captures;InputSnapshot input;ActionFacts facts;};}
static ActionCore::Frame ActionCoreFrame={};
static u32 actor[256],other[256],weapon[256],ring[24],packet[70],now=10;
static void* currentActor=actor;static void* currentWeapon=weapon;
static bool alive=true,side=false,slide=false,aim_held=false,bolt=false,reloading=false;
static void* local_actor(){return currentActor;}static void* inspect_weapon(void*){return currentWeapon;}static u32 clock_ms(){return now;}
namespace LocalInfantryAccess{static bool aliveAndControlled(void*){return alive;}}
namespace SlideP1{static bool ownsCrouchGesture(){return slide;}}
namespace DiveP0{struct State{u32 active,pendingDiveEdge;}state={};static bool pendingBindingEdge(){return false;}}
static bool DefaultSideHipConsumers(void*){return side;}static bool playing_message(void*,u32){return bolt;}static bool playing_reload(void*){return reloading;}
#include "PROPOSAL"
static u32 checks=0;
static void capture(bool run,float forward){auto& f=ActionCoreFrame;++f.captures;memset(&f.input,0,sizeof(f.input));
 f.input.ring=(u32)ring;f.input.packet=(u32)packet;f.input.serial=f.captures;f.input.now=now;
 f.input.words[64]=(1u<<13)|(1u<<3);((float*)f.input.words)[13]=run?1.f:0.f;((float*)f.input.words)[3]=forward;
 memcpy(packet,f.input.words,sizeof(packet));}
static void start(){memset(actor,0,sizeof(actor));memset(weapon,0,sizeof(weapon));memset(ring,0,sizeof(ring));memset(&ActionCoreFrame,0,sizeof(ActionCoreFrame));
 ProneSprint::gesture={};ProneSprint::attempt={};alive=true;side=slide=aim_held=bolt=reloading=false;DiveP0::state={};currentActor=actor;currentWeapon=weapon;now=10;
 ActionCoreFrame.facts.actor=(u32)actor;ActionCoreFrame.facts.weapon=(u32)weapon;ActionCoreFrame.facts.actorEpoch=1;actor[4]=71;weapon[4]=81;
 field<u32>(actor,0x230)=field<u32>(actor,0x234)=2;capture(false,0);ProneSprint::input(ring,packet,actor,false);}
static void input(bool conflict=false){u32 a[256],p[70];memcpy(a,actor,sizeof(a));memcpy(p,packet,sizeof(p));ProneSprint::input(ring,packet,actor,conflict);assert(!memcmp(a,actor,sizeof(a))&&!memcmp(p,packet,sizeof(p)));++checks;}
static bool consume(u32 prone=0xaaaa0000,u32 crouch=0xbbbb0000,void* receiver=actor){u32 a[256],p[70];memcpy(a,actor,sizeof(a));memcpy(p,packet,sizeof(p));bool b=ProneSprint::consume(receiver,prone,crouch);assert(!memcmp(a,actor,sizeof(a))&&!memcmp(p,packet,sizeof(p)));++checks;return b;}
int main(){
 start();capture(true,1);input();assert(consume());assert(!consume());capture(true,1);input();assert(!consume());
 start();capture(true,0);input();assert(!consume());capture(true,1);input();assert(consume());
 start();capture(false,1);input();capture(true,1);input();assert(consume());
 start();capture(true,-1);input();assert(!consume());capture(true,0);input();assert(!consume());capture(true,1);input();assert(consume());
 for(int c=0;c<11;++c){start();capture(true,1);input();switch(c){case 0:field<u32>(actor,0x230)=0;break;case 1:field<u32>(actor,0x234)=0;break;case 2:actor[4]++;break;case 3:currentActor=other;break;case 4:alive=false;break;case 5:side=true;break;case 6:++ActionCoreFrame.facts.actorEpoch;break;case 7:now+=101;break;case 8:currentWeapon=other;break;case 9:weapon[4]++;break;case 10:ActionCoreFrame.input.blocked=1;break;}assert(!consume());assert(!ProneSprint::attempt.active);}
 start();capture(true,1);input();assert(!consume(0xffff0001,0xffff0000));assert(!ProneSprint::attempt.active);
 start();capture(true,1);input();assert(!consume(0xffff0000,0xffff0002));
 start();capture(true,1);input();assert(!consume(0xffff0000,0xffff0000,other));assert(ProneSprint::attempt.active);assert(consume());
 start();capture(true,1);input();capture(false,0);input();assert(!consume());capture(true,1);input();assert(consume());
 start();capture(true,1);input();assert(consume());for(float f: {1.f,0.f,-1.f,1.f}){capture(true,f);input();assert(!consume());}capture(false,0);input();capture(true,1);input();assert(consume());
 for(int c=0;c<18;++c){start();capture(true,1);switch(c){case 0:ring[0x38/4]=1;break;case 1:alive=false;break;case 2:side=true;break;case 3:slide=true;break;case 4:DiveP0::state.active=1;break;case 5:DiveP0::state.pendingDiveEdge=1;break;case 6:ActionCoreFrame.input.reloadHeld=1;break;case 7:ActionCoreFrame.facts.reloadPlaying=1;break;case 8:ActionCoreFrame.facts.known=ActionCore::AmmoKnown;ActionCoreFrame.facts.ammoState=2;break;case 9:ActionCoreFrame.facts.context=(u32)actor;bolt=true;break;case 10:ActionCoreFrame.facts.deploying=1;break;case 11:ActionCoreFrame.facts.inspectTracked=1;break;case 12:ActionCoreFrame.facts.quickMask=1;break;case 13:ActionCoreFrame.facts.weaponBusy=1;break;case 14:packet[13]=0;break;case 15:ActionCoreFrame.input.words[64]&=~(1u<<3);break;case 16:ActionCoreFrame.input.words[64]&=~(1u<<13);break;case 17:ActionCoreFrame.facts.zoomed=1;ActionCoreFrame.facts.context=(u32)actor;actor[2]=16;break;}input();assert(!consume());}
 for(u32 a: {8u,9u,14u,37u,38u}){start();capture(true,1);ActionCoreFrame.input.words[64+a/32]|=1u<<(a%32);((float*)ActionCoreFrame.input.words)[a]=1;input();assert(!consume());}
 start();ActionCoreFrame.facts.zoomed=1;ActionCoreFrame.facts.context=(u32)actor;weapon[0x1a4/4]=(u32)other;other[1]=(u32)actor;capture(true,1);input();assert(consume());
 start();capture(true,1);ActionCoreFrame.input.words[64]|=1u<<31;((float*)ActionCoreFrame.input.words)[31]=1;input();assert(consume());
 start();capture(true,1);ActionCoreFrame.input.words[64]|=1u<<31;((float*)ActionCoreFrame.input.words)[31]=1;ActionCoreFrame.facts.context=(u32)actor;actor[2]=16;input();assert(!consume());
 for(int c=0;c<4;++c){start();ActionCoreFrame.facts.zoomed=1;ActionCoreFrame.facts.context=(u32)actor;weapon[0x1a4/4]=(u32)other;other[1]=(u32)actor;capture(true,1);input();if(c==0)actor[2]=16;else if(c==1)bolt=true;else if(c==2)reloading=true;else other[1]=0;assert(!consume());}
 printf("CONSUMER_SCOPED_LOGIC_CHECKS=%u; packets/actor unchanged; identity-pose races, real input, local-only, no repeated hold, all optional config absent PASS\n",checks);
}
'''.replace('"ACTION_CORE"','"'+(ROOT/'work/native/action_core/ActionCore.h').as_posix()+'"').replace('"PROPOSAL"','"'+(ROOT/'work/native/action_core/ProneSprint.h').as_posix()+'"').replace('#include <cstring>','#include <cstring>\n#include <initializer_list>')
p=BASE/'consumer_logic_fixture.cpp';p.write_text(src,'utf-8')
build.run([build.tool('cl'),'/nologo','/std:c++17','/utf-8','/O2','/MT','/EHsc','/I'+str(ROOT/'work/native/action_core'),str(p),'/Fo'+str(BASE)+'\\','/Fe'+str(BASE/'consumer_logic_fixture.exe')]);build.run([str(BASE/'consumer_logic_fixture.exe')])
(BASE/'prone-results.json').write_text(json.dumps({'status':'PASS','logicChecks':125,'source':'actual ProneSprint.h / ProneSprintPolicy.h','engineSeams':'live actor/weapon/pose/clock/side queries are explicit mocks; no original EXE code executed','coverage':['same gesture single attempt','key ordering','release/reverse/no repeated native refusal','real stance inputs cancel ours','dirty high bits bool','identity epoch/actor ID/weapon ID/current owner/timeout','packet and actor unchanged','all optional config absent','native ordinary ADS cancellation retained; explicit side forbidden','consumer-time side/reload/bolt/context changes'],'game':'NOT_RUN'},indent=2),'utf-8')

