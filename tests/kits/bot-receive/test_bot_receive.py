#!/usr/bin/env python3
"""Compile only an authored fixture. Never execute the game, DLL, or extracted bytes.
Production Bot identity/receive/selector and editor admission functions execute
against explicit native-memory, factory and rebuild boundaries.
"""
from pathlib import Path
import argparse, re, subprocess, json, hashlib
R=Path(__file__).resolve().parents[3];N=R/'work/native/custom_kit_p349';O=Path(__file__).resolve().parent

def function(text,name):
 m=re.search(r'^(?:static |extern "C" )[^\n;]*\b'+name+r'\([^;\n]*\)\s*\{',text,re.M)
 assert m,name
 a=text.index('{',m.start());end=a+1;depth=1
 while depth:
  if text[end]=='{':depth+=1
  if text[end]=='}':depth-=1
  end+=1
 return text[m.start():end]+'\n'

def boundary(s):
 for expr,value in [('*(U*)0x91c250','WeaponType'),('*(U*)0x91c300','ContainerType'),('*(U*)0x91c240','SoldierType')]:s=s.replace(expr,value)
 s=re.sub(r'\(\(Type\)field\(field\((container|item|temp),0\),0x10\)\)\(\1\)',r'typeOf(\1)',s)
 s=s.replace('*(B*)(player+0xd4)','byteField(player,0xd4)').replace('*(B*)(r.player+0xd4)','byteField(r.player,0xd4)')
 s=s.replace('((Rebuild)0x596080)(kit)','nativeRebuild(kit)').replace('((Slot)field(field(iface,0),0x30))(iface)','slotOf(iface)')
 return s.replace('__declspec(dllexport)','').replace('__cdecl','')

ap=argparse.ArgumentParser();ap.add_argument('--baseline',action='store_true');args=ap.parse_args()
botpath=O/'baseline/bot_candidate.hpp' if args.baseline else N/'bot_candidate.hpp';bot=botpath.read_text();ed=((O/'baseline') if args.baseline else N).joinpath('editor.hpp').read_text()
s=r'''
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <map>
#include <string>
#include <vector>
#define __thiscall
using U=unsigned int;using B=unsigned char;
static U checks=0,failures=0;static void ck(bool ok,const char* why){++checks;if(!ok){++failures;printf("FAIL %s\n",why);}}
extern "C" long _InterlockedCompareExchange(long volatile* p,long v,long old){long r=*p;if(r==old)*p=v;return r;}
extern "C" long _InterlockedExchange(long volatile* p,long v){long r=*p;*p=v;return r;}
static void ResetTravelerTickets(){}
'''
s+='#include "selection_history.hpp"\n#include "unlock_policy.hpp"\n#include "progression.hpp"\n'
s+=r'''
// Minimal [0,1] human projection; the Bot selector reads its own container.
static bool ProgressionLevelStep(U,U,U,U level,U* step){*step=level;return level<=1;}
static U ProgressionLevelAtStep(U,U,U,U step){return step?1:0;}
static const U WeaponType=1,ContainerType=2,SoldierType=3,RuntimeConfigVersion=128;
static struct{U magic=0x32434642,version=128,customKitBotMode=2;}RuntimeConfig;
static struct{U ready=1,generation=1;}CustomKitP349ExternalTrace;
static struct{U rejected=0,originalFallback=0,selectedAdmitted=0,otherDenied=0;}CustomKitP349EditorTrace;
static U CustomKitP349Enabled=1;
static std::map<U,U> mem;static std::map<U,std::string> strings;static std::map<std::string,U> templates;
static U serial=0x10000,draw=0,allocationLive=0,allocationCalls=0;static bool allocationFailure=false;
static U field(U p,U o){return mem[p+o];}static B byteField(U p,U o){return (B)field(p,o);}
static U getterMutation=0;static U typeOf(U p){return field(p,0);}static U slotOf(U p){if(getterMutation){getterMutation=0;BeginUnlockPolicyHud();HandleUnlockPolicyCommand("__ckxp_unlock_begin_0");SealUnlockPolicyHud();}return field(p,0x270);}
static void fillBytes(void* p,int b,U n){memset(p,b,n);}
static void* kitReallocate(void* p,U n){++allocationCalls;if(allocationFailure)return 0;void* q=realloc(p,n);if(q&&!p)++allocationLive;return q;}
static void kitFree(void* p){if(p){free(p);--allocationLive;}}
struct Str{};
static bool copyString(Str* p,char* out,U n){auto s=strings[(U)(uintptr_t)p];if(s.empty()||s.size()>=n)return false;strcpy(out,s.c_str());return true;}
static U lookupTemplate(const char* n){return templates[n];}static bool templateName(U p,const char* n){return templates[n]==p;}
static bool botRandomIndex(U count,U* i){if(!count)return false;*i=draw++%count;return true;}
static U actor=0x5000000,kit=0x5100000,player=0x5200000,other=0x5300000,proxy=0x5400000,soldier=0x5500000,root=0,box=0;
struct Choice{U team,position,slot,level;char name[64];};static Choice SavedContexts[14][9]={};static U SavedContextGeneration=1;
static U ActiveKit,ActiveTemp,ActiveId,ActiveHead,ActiveGeneration,ActiveUnlockPolicyTicket,SelectedItems[9];static bool ActiveBotRandomPolicy=false;static U rebuildMutation=0;
static U checkedKit(U t,U p){return t==1&&p==2?root:0;}
static bool localContext(U*,U*,U*){return false;}static U currentPlayer(){return other;}
static U choiceCount(Choice*){return 0;}static bool resolveSaved(Choice*,U,U,U*,U*){return false;}
static U defaultLink(U,U slot){return slot+100;}
static std::vector<U> made;static std::map<U,U> admitted;static U rebuilds=0;
static bool knownExtra(U k,U item){for(U t:made)if(k==kit&&item==t)return true;return false;}
namespace ExtraDiagnostic {enum Kind {Rebuild=4};}
static void ExtraDiagnosticEvent(U,U,U,U,U,U,U,U=0,U=0,U=0,U=0){}
static U makeExtra(U k,U r,U target,U link,U diagnosticSource=0){ck(diagnosticSource==2,"explicit BOT diagnostic source");ck(k==kit&&r==root,"factory receives same current root");ck(link==102||link==103,"factory receives same-slot default transform");made.push_back(target);return target;}
static void nativeRebuild(U);
static U node(const char* n,U type,U slot=0,U level=0){U p=serial;serial+=0x400;templates[n]=p;mem[p]=type;mem[p+0x270]=slot;mem[p+0x240]=level;return p;}
static void children(U p,const std::vector<std::string>& names){U begin=serial;serial+=4*names.size()+0x400;mem[p+0x21c]=begin;mem[p+0x220]=begin+4*names.size();for(U i=0;i<names.size();++i){U ref=serial;serial+=0x100;mem[begin+4*i]=ref;strings[ref+4]=names[i];}}
'''
# Production receive now uses the per-player history declarations too.
if 'struct BotHistoryReceipt ' in bot:
 s+=bot[bot.index('static SelectionHistory::Book'):bot.index('// Stock BF2')]+'\n'
s+=re.search(r'struct BotReceiveRecord \{[^\n]+',bot).group()+'\n'+re.search(r'struct BotReceiveStats \{[^\n]+',bot).group()+'\nstatic BotReceiveStats CustomKitP349BotTrace={};\n'
if 'struct BotReceiveDiagnostic ' in bot:
 a=bot.index('struct BotReceiveDiagnostic ');b=bot.index('static void WriteBotReceiveLog(',a);b=bot.index(';',b)+1;s+=bot[a:b]+'\n'
s+=function((N/'directory.hpp').read_text(),'safeName')
s+=function(ed,'vectorBounds')
for name in ['actorPlayer','botPlayerContext']:s+=boundary(function(bot,name))
if 'struct BotRandomCandidate ' in bot:s+=bot[bot.index('struct BotRandomCandidate '):bot.index('static bool selectBotRandom(')]
s+=boundary(function(bot,'selectBotRandom'))

if 'static bool ActiveUnlockPolicyTicketCurrent(' in ed:s+=function(ed,'ActiveUnlockPolicyTicketCurrent')
else:s+='static bool ActiveUnlockPolicyTicketCurrent(U ticket,U){return UnlockPolicyTicketCurrent(ticket); }\n'
s+=boundary(function(bot,'prepareBotReceive'))
s+=boundary(function(ed,'CustomKitP349ChooseEditorEligibility'))
if 'struct BotReceiveDiagnostic ' in bot:
 s+='static U logged=0;static BotReceiveDiagnostic lastLogged={};static void WriteBotReceiveLog(const BotReceiveRecord&,const BotReceiveDiagnostic& d){++logged;lastLogged=d;}\n'+function(bot,'finishBotReceive')
s+=r'''
static void nativeRebuild(U k){++rebuilds;if(rebuildMutation==1){rebuildMutation=0;PublishProgression(Progression.epoch,Progression.sequence+1,1,2,2,Progression.kills[ProgressionIndex(1,2,2)]+1,1);}else if(rebuildMutation==2){rebuildMutation=0;BeginUnlockPolicyHud();}admitted.clear();for(U slot=1;slot<=8;++slot){U stock=0x6000000+slot*0x400;mem[stock+0x270]=slot;if(CustomKitP349ChooseEditorEligibility(k,stock,stock,1))admitted[slot]=stock;}for(U item:made)if(CustomKitP349ChooseEditorEligibility(k,item,item,0))admitted[slotOf(item)]=item;}
static void policy(U enabled=1,const char* denied=0){BeginUnlockPolicyHud();BeginProgressionHud();HandleProgressionCommand(enabled?"__ckxp_progress_1_2_0_2":"__ckxp_progress_0_2_0_2");HandleUnlockPolicyCommand(denied?"__ckxp_unlock_begin_1":"__ckxp_unlock_begin_0");if(denied){std::string s="__ckxp_unlock_0_";s+=denied;HandleUnlockPolicyCommand(s.c_str());}SealProgressionHud();SealUnlockPolicyHud();}
static void setup(){
 mem.clear();strings.clear();templates.clear();serial=0x10000;draw=0;made.clear();admitted.clear();rebuilds=0;ActiveKit=0;ActiveUnlockPolicyTicket=0;ActiveBotRandomPolicy=false;rebuildMutation=0;memset(SelectedItems,0,sizeof SelectedItems);RuntimeConfig.customKitBotMode=2;RuntimeConfig.magic=0x32434642;CustomKitP349Enabled=1;
 root=node("root",4);box=node("box",ContainerType,0,5);node("pistol",WeaponType,2);node("rifle",WeaponType,3);children(root,{"box"});children(box,{"pistol","rifle"});
 mem[actor+0x10]=10;mem[actor+0x14]=soldier;mem[soldier]=SoldierType;mem[actor+0x154]=0x8e7f80;mem[0x8e7f80+0x10]=0x5a6bc0;mem[actor+0x168]=proxy;mem[proxy+4]=player;
 mem[player]=mem[other]=0x8ac530;mem[0x8ac530+0x60]=0x504b00;mem[0x8ac530+0xe4]=0x504ac0;mem[player+0xd4]=mem[other+0xd4]=1;mem[player+0xd8]=mem[other+0xd8]=1;
 mem[kit]=0x8e5fb0;mem[kit+0x10]=20;mem[kit+0x14]=root;mem[kit+0x170]=30;
 mem[0x8ac530+0x50]=0x5049c0;mem[player+0xb8]=1;mem[other+0xb8]=2;BotHistory.clear();policy();ResetProgressionRound();ObserveProgressionTeam(Progression.epoch,1);allocationFailure=false;
}
static BotReceiveRecord receive(U caller=0x5aa9a9,U first=0){prepareBotReceive(actor,kit,caller,first);return CustomKitP349BotTrace.records[(CustomKitP349BotTrace.count-1)%128];}
static void two(const char* why,U caller=0x5aa9a9,U first=0){BotReceiveRecord r=receive(caller,first);ck(r.reason==0&&r.result==2&&SelectedItems[2]==templates["pistol"]&&SelectedItems[3]==templates["rifle"],why);if(!r.reason){ck(admitted[2]==templates["pistol"]&&admitted[3]==templates["rifle"],"native rebuild admits selected 2/3 even with original eligibility=false");for(U slot=1;slot<=8;++slot)if(slot!=2&&slot!=3)ck(admitted[slot]==0x6000000+slot*0x400,"non-target inventory stays original");nativeRebuild(kit);ck(admitted[2]==templates["pistol"]&&admitted[3]==templates["rifle"],"carry-time second rebuild retains selected 2/3");}ck(allocationLive==0,"candidate scratch always released");}
int main(){
 setup();two("bound AI factory spawn accepted");
 setup();two("bound AI existing-object spawn accepted",0x5aa92a,player);
 setup();mem[actor+0x168]=0;two("unbound spawn honors verified wrapper Player argument",0x5aa92a,player);
 setup();ck(receive(0x5aa92a,other).reason==11&&made.empty(),"bound owner mismatch rejected");
 setup();mem[actor+0x154]=0x1234;ck(receive(0x5aa92a,player).reason==3&&made.empty(),"valid first cannot bypass corrupt actor control interface");
 setup();mem[proxy+4]=other;mem[other]=0x1234;ck(receive(0x5aa92a,player).reason==3&&made.empty(),"valid first cannot bypass corrupt nonempty owner");
 setup();mem[actor+0x168]=0;mem[player+0xd4]=0;ck(receive(0x5aa92a,player).reason==3&&made.empty(),"explicit human never randomized");
 setup();mem[actor+0x168]=0;ck(receive().reason!=0&&made.empty(),"factory without actor owner is closed");
 setup();mem[actor+0x168]=0;ck(receive(0x5aa92a,0).reason!=0&&made.empty(),"existing-object spawn requires first Player");
 setup();mem[actor+0x168]=0;ck(receive(0x123456,player).reason!=0&&made.empty(),"unknown caller cannot authorize Player argument");
 setup();mem[actor+0x1f0]=99;ck(receive().reason==12&&made.empty(),"held actor kit rejected");
 setup();mem[kit+0x28]=actor;ck(receive().reason==14&&made.empty(),"already-owned incoming kit rejected");
 setup();mem[player]=0x1234;ck(receive().reason==3&&made.empty(),"wrong Player vtable rejected");
 setup();RuntimeConfig.customKitBotMode=0;ck(receive().reason==4&&made.empty(),"mode OFF stays OFF");
 setup();RuntimeConfig.magic=0;ck(receive().reason==4&&made.empty(),"invalid runtime config closed");
 setup();two("progression Pending independent");
 setup();BeginProgressionWrite();two("Bot selection remains available during human progress write");EndProgressionWrite();
 setup();rebuildMutation=1;two("human progression publish during Bot native rebuild stays independent");
 setup();rebuildMutation=2;receive();ck(admitted[2]!=templates["pistol"]&&admitted[3]!=templates["rifle"],"static batch change during rebuild still revokes Bot choices");
 setup();ck(PublishProgression(Progression.epoch,1,1,2,2,1,1),"publish human step");two("progression Ready independent");
 setup();FailProgression(Progression.epoch,0);two("progression Error independent");
 setup();policy(0);two("progression Disabled independent");
 setup();policy(1,"pistol");auto r=receive();ck(r.reason==0&&r.result==1&&!SelectedItems[2]&&SelectedItems[3]==templates["rifle"],"static deny and empty secondary preserve independent primary");
 setup();children(box,{"pistol"});r=receive();ck(r.reason==0&&r.result==1&&SelectedItems[2]&&!SelectedItems[3],"empty primary preserves secondary");
 setup();mem[box+0x240]=99;ck(receive().reason==9&&made.empty(),"special99 never used");
 setup();BeginUnlockPolicyHud();ck(receive().reason==9&&made.empty(),"incomplete static policy closed");
 setup();std::vector<std::string> names;for(U i=0;i<129;++i){std::string n="rifle"+std::to_string(i);node(n.c_str(),WeaponType,3);names.push_back(n);}names.push_back(names[3]);children(box,names);U target=99,link=99,count=0;
 ck(selectBotRandom(root,1,2,3,&target,&link,&count)&&target&&link&&count==129,"129 legal candidates remain randomizable and deduplicated");ck(allocationLive==0,"large pool scratch released");
 setup();receive();U staticBefore=ActiveUnlockPolicyTicket;PublishProgression(Progression.epoch,1,1,2,2,1,1);ck(ActiveUnlockPolicyTicketCurrent(staticBefore,kit),"mode2 active ticket survives publish");ResetProgressionRound();ck(ActiveUnlockPolicyTicketCurrent(staticBefore,kit),"mode2 active ticket survives reset");FailProgression(Progression.epoch,0);ck(ActiveUnlockPolicyTicketCurrent(staticBefore,kit),"mode2 active ticket survives fail");
 ActiveBotRandomPolicy=false;ActiveUnlockPolicyTicket=UnlockPolicyTicket();U human=ActiveUnlockPolicyTicket;ResetProgressionRound();ck(!ActiveUnlockPolicyTicketCurrent(human,kit),"human and mode1 ticket still invalidated by progression");
 setup();receive();U firearm=SelectedItems[3];getterMutation=1;ck(!CustomKitP349ChooseEditorEligibility(kit,firearm,firearm,0),"static replacement inside slot getter rejected by second receipt check");
 setup();allocationFailure=true;target=99;link=99;count=0;U allocationBefore=allocationCalls;bool memorySelected=selectBotRandom(root,1,2,3,&target,&link,&count);if(allocationCalls!=allocationBefore)ck(!memorySelected&&allocationLive==0,"memory exhaustion fails closed without leak");
 setup();mem[box+0x240]=99;target=99;link=99;count=0;bool selected=selectBotRandom(root,1,2,3,&target,&link,&count);ck(!selected&&!target&&!link,"rejected selection clears stale outputs");
 __COMPLETION_TESTS__
 printf("RESULT checks=%u failures=%u\n",checks,failures);return failures?2:0;
}
'''
completion=r"""
 setup();receive();mem[actor+0x1f0]=kit;mem[actor+0x1fc]=0x7000000;mem[actor+0x200]=0x7000024;mem[0x7000000+8]=SelectedItems[2];mem[0x7000000+12]=SelectedItems[3];finishBotReceive(actor,kit,1);ck(logged&&lastLogged.observed&&lastLogged.appliedMask==3&&lastLogged.receiveResult==1,"native-return observer copies both live selected slots");
 U beforeLog=logged;finishBotReceive(actor,kit,1);ck(logged==beforeLog,"completion snapshot consumed once");
 setup();RuntimeConfig.customKitBotMode=0;receive();finishBotReceive(actor,kit,0);ck(logged==beforeLog+1&&!lastLogged.observed,"mode0 still reaches copied diagnostic without inventory read");
 setup();receive();mem[actor+0x10]=999;finishBotReceive(actor,kit,1);ck(!lastLogged.observed,"changed actor identity is not read as successful application");
""" if not args.baseline else ''
s=s.replace('__COMPLETION_TESTS__',completion)
s=s.replace('((PlayerKey)0x5049c0)(r.player)', 'field(r.player,0xb8)')
# The actual shared wrapper must finalize before its active pointer cleanup.
assert 'finishBotReceive(actor,kit,result);ActiveKit=0;' in (N/'editor.hpp').read_text()
tag='baseline' if args.baseline else 'fixed';src=O/(tag+'_fixture.cpp');binary=O/(tag+'_fixture');src.write_text(s)
c=subprocess.run(['g++','-std=c++17','-Wno-unknown-pragmas','-Wno-int-to-pointer-cast','-I'+str(O/'baseline' if args.baseline else N),'-I'+str(N),str(src),'-o',str(binary)],capture_output=True,text=True);(O/(tag+'_compile.log')).write_text(c.stdout+c.stderr);assert c.returncode==0,c.stderr
r=subprocess.run([str(binary)],capture_output=True,text=True);(O/(tag+'_fixture.log')).write_text(r.stdout+r.stderr)
result={'passed':r.returncode==0,'test':'actual production Bot receive/identity/selector/admission with explicit native boundaries','baseline':args.baseline,'returncode':r.returncode,'failures':[x for x in r.stdout.splitlines() if x.startswith('FAIL')],'summary':r.stdout.splitlines()[-1],'source_sha256':hashlib.sha256(botpath.read_bytes()).hexdigest(),'product_built':False,'game_executed':False}
(O/(tag+'_result.json')).write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result,indent=2));raise SystemExit(r.returncode)
