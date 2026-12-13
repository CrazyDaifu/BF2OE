#!/usr/bin/env python3
"""Compile/run authored isolated fixtures using actual production logic.
Only engine reads/type calls are explicit fake boundaries. Never builds/loads BF2.
"""
from pathlib import Path
import re,subprocess,tempfile
R=Path(__file__).resolve().parents[1];N=R/'work/native/custom_kit_p349'
def function(text,name):
 m=re.search(r'^(?:static |extern "C" )[^\n;]*\b'+name+r'\([^;\n]*\)\s*\{',text,re.M);assert m,name
 a=text.index('{',m.start());end=a+1;depth=1
 while depth:
  if text[end]=='{':depth+=1
  if text[end]=='}':depth-=1
  end+=1
 return text[m.start():end]
def boundary(s):
 return s.replace('*(U*)0x91c250','WeaponType').replace('*(U*)0x91c300','ContainerType').replace('((Type)field(field(container,0),0x10))(container)','fixtureType(container)').replace('((Type)field(field(item,0),0x10))(item)','fixtureType(item)')
cpp=r'''
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <map>
#include <string>
#include <vector>
#define __thiscall
using U=unsigned int;
extern "C" long _InterlockedCompareExchange(long volatile* p,long v,long old){long r=*p;if(r==old)*p=v;return r;}
extern "C" long _InterlockedExchange(long volatile* p,long v){long r=*p;*p=v;return r;}
static U resets=0;static void ResetTravelerTickets(){++resets;}
'''
cpp+='#include "selection_history.hpp"\n#include "unlock_policy.hpp"\n#include "progression.hpp"\n'
cpp+=r'''
static U checks=0;static void ck(bool b,const char* text){++checks;if(!b){std::printf("FAIL %s\n",text);std::exit(2);}}
static const U WeaponType=1,ContainerType=2;
struct DirectoryRow{U team,kit,slot,status,type,level;char name[64],icon[192];};
static DirectoryRow rows[100];static struct{U count;DirectoryRow* rows;}CustomKitP349DirectoryTrace={0,rows};
static struct{char kits[14][64];}CustomKitP349ExternalTrace={};
static bool directoryLive=true;struct DirectoryReadBorrow{bool live()const{return directoryLive;}};
static bool enemyPool=true,restrictClass=false;
static bool poolAllows(U sourceTeam,U sourcePosition,U team,U position){return team>=1&&team<=2&&position<7&&sourceTeam>=1&&sourceTeam<=2&&sourcePosition<7&&(enemyPool||sourceTeam==team)&&(!restrictClass||sourcePosition==position);}
static bool safeName(const char* s){if(!s||!*s)return false;for(U i=0;s[i];i++)if(i>=63||!((s[i]>='a'&&s[i]<='z')||(s[i]>='A'&&s[i]<='Z')||(s[i]>='0'&&s[i]<='9')||s[i]=='_'||s[i]=='-'))return false;return true;}
static bool equals(const char* a,const char* b){return !std::strcmp(a,b);}
static void add(U team,U kit,U slot,U level,const char* name,U status=0,U type=WeaponType){auto& r=rows[CustomKitP349DirectoryTrace.count++];r={team,kit,slot,status,type,level};std::strcpy(r.name,name);}
static void policy(const char* denied=nullptr){BeginUnlockPolicyHud();BeginProgressionHud();HandleProgressionCommand("__ckxp_progress_1_2_0_2");HandleUnlockPolicyCommand(denied?"__ckxp_unlock_begin_1":"__ckxp_unlock_begin_0");if(denied){std::string line="__ckxp_unlock_0_";line+=denied;HandleUnlockPolicyCommand(line.c_str());}SealProgressionHud();SealUnlockPolicyHud();}
'''
cpp+=boundary((N/'progression_catalog.hpp').read_text())
cpp+=r'''
static ProgressionNotice UnlockNoticeRange={};static char UnlockNoticeAfter[64]={};
static void copyBytes(void* d,const void* s,U n){std::memcpy(d,s,n);}
'''
notice=(N/'unlock_notice.hpp').read_text()
for name in ['UnlockNoticeCompare','UnlockNoticePreviouslyAvailable','SelectUnlockNoticeRow']:cpp+=boundary(function(notice,name))+'\n'
cpp+=r'''
struct Str{};static std::map<U,U> mem;static std::map<U,std::string> strings;static std::map<std::string,U> templates;static U nextId=0x1000;
static U field(U p,U off){return mem[p+off];}
static bool copyString(Str* p,char* out,U cap){auto v=strings[(U)(uintptr_t)p];if(v.empty()||v.size()>=cap)return false;std::strcpy(out,v.c_str());return true;}
static U lookupTemplate(const char* s){return templates[s];}
static bool templateName(U t,const char* s){return templates[s]==t;}
static U fixtureType(U t){return mem[t];}
static bool vectorBounds(U t,U* a,U* b){*a=field(t,0x21c);*b=field(t,0x220);return *b>=*a&&(*b-*a)%4==0;}
static U randomN=0;static bool botRandomIndex(U count,U* n){if(!count)return false;*n=randomN++%count;return true;}
static U node(const char* name,U type,U slot=0,U level=0){U n=nextId;nextId+=0x400;templates[name]=n;mem[n]=type;mem[n+0x270]=slot;mem[n+0x240]=level;return n;}
static void vector(U n,std::vector<std::string> names){U a=nextId;nextId+=0x400;mem[n+0x21c]=a;mem[n+0x220]=a+4*names.size();for(U i=0;i<names.size();i++){U child=nextId;nextId+=0x400;mem[a+4*i]=child;strings[child+4]=names[i];}}
'''
bot=(N/'bot_candidate.hpp').read_text();cpp+='static void* kitReallocate(void* p,U n){return std::realloc(p,n);} static void kitFree(void* p){std::free(p);} static U BotSelectionFailure=0;\n';cpp+=bot[bot.index('struct BotRandomCandidate '):bot.index('static bool selectBotRandom(')];cpp+=boundary(function(bot,'selectBotRandom'))+'\n'
cpp+=r'''
int main(){
 policy();ck(UnlockPolicyReady(),"static policy ready");ck(ProgressionContextCount==112,"team/class/slot state size");
 for(U team=1;team<=2;team++)for(U c=0;c<7;c++)for(U slot=1;slot<=8;slot++){ck(ProgressionAllows(team,c,slot,0),"base level open");ck(!ProgressionAllows(team,c,slot,1),"initial higher levels closed");}
 U e=Progression.epoch;ck(PublishProgression(e,1,1,2,2,1,2),"publish pistol");ck(ProgressionAllows(1,2,2,2),"pistol unlocked");ck(!ProgressionAllows(1,2,3,2)&&!ProgressionAllows(1,5,2,2)&&!ProgressionAllows(2,2,2,2),"no other slot class team propagation");
 ck(!PublishProgression(e,1,1,2,3,1,1),"duplicate sequence rejected");ck(!PublishProgression(e-1,2,1,2,3,1,1),"old epoch rejected");ck(!PublishProgression(e,2,1,2,2,2,0),"no relock");ck(!PublishProgression(e,2,1,2,9,1,1),"invalid slot rejected");
 ck(PublishProgression(e,2,1,2,3,1,1),"rifle independent");ProgressionNotice n;ck(PopProgressionNotice(&n)&&n.slot==2&&n.previous==0&&n.level==2,"notice carries slot2");ck(PopProgressionNotice(&n)&&n.slot==3,"notice carries slot3");
 std::strcpy(CustomKitP349ExternalTrace.kits[2],"US_Assault");add(1,2,2,0,"pistol");add(1,2,2,2,"pistol2");add(1,2,2,5,"pistol5");add(1,2,3,0,"rifle");add(1,2,3,1,"rifle1");add(1,2,3,4,"rifle4");add(1,2,4,0,"grenade");add(1,2,4,3,"grenade3");add(2,5,2,7,"foreign_pistol");add(1,2,2,99,"special99");add(1,2,2,6,"blocked");add(1,2,2,6,"pistol");policy("blocked");ResetProgressionRound();e=Progression.epoch;
 U c=0,slot=0,levels[65],count=0;ck(MatchProgressionDefinition(e,1,"US_Assault","pistol",&c,&slot,levels,&count)&&slot==2&&c==2&&count==4&&levels[0]==0&&levels[1]==2&&levels[2]==5&&levels[3]==7,"same-slot sorted legal pool includes foreign class when allowed");
 ck(!IsProgressionLevel(1,2,2,1)&&IsProgressionLevel(1,2,3,1)&&!IsProgressionLevel(1,2,2,6),"slot/static level validation and already-available duplicates excluded");restrictClass=true;ck(MatchProgressionDefinition(e,1,"US_Assault","pistol",&c,&slot,levels,&count)&&count==3,"class restriction respected");restrictClass=false;enemyPool=false;ck(MatchProgressionDefinition(e,1,"US_Assault","pistol",&c,&slot,levels,&count)&&count==3,"enemy restriction respected");enemyPool=true;
 ck(MatchProgressionDefinition(e,1,"US_Assault","grenade",&c,&slot,levels,&count)&&slot==4&&count==2&&levels[1]==3,"delayed source maps grenade not rifle");
 add(1,2,3,0,"pistol");ck(!MatchProgressionDefinition(e,1,"US_Assault","pistol",&c,&slot,levels,&count),"same-name conflicting slot rejected");--CustomKitP349DirectoryTrace.count;directoryLive=false;ck(!MatchProgressionDefinition(e,1,"US_Assault","rifle",&c,&slot,levels,&count),"stale directory rejected");directoryLive=true;
 ck(!MatchProgressionDefinition(e,1,"US_Assault","unknown_projectile",&c,&slot,levels,&count),"unknown projectile not guessed");
 ck(PublishProgression(e,1,1,2,2,1,2),"notice progression ready");UnlockNoticeRange={e,1,2,2,0,2};DirectoryRow found={};ck(SelectUnlockNoticeRow(&found)==1&&std::string(found.name)=="pistol2","HUD never announces other-slot rifle1");
 // Real selector with fake engine reads; progression is enabled with pistol only at2.
 U root=node("root",0),container=node("unlocks",ContainerType,0,5);node("bot_pistol",WeaponType,2);node("bot_rifle",WeaponType,3);node("bot_grenade",WeaponType,4);node("blocked",WeaponType,2);vector(root,{"unlocks"});vector(container,{"bot_pistol","bot_rifle","bot_grenade","blocked","bot_pistol"});
 U target=0,link=0,pool=0;ck(selectBotRandom(root,1,2,2,&target,&link,&pool)&&target==templates["bot_pistol"]&&pool==1,"Bot pistol ignores human progress, deduplicates, static block retained");ck(selectBotRandom(root,1,2,3,&target,&link,&pool)&&target==templates["bot_rifle"]&&pool==1,"Bot rifle ignores human progress independently");ck(!selectBotRandom(root,1,2,4,&target,&link,&pool),"Bot random cannot alter other slots");
 vector(container,{"bot_rifle"});ck(!selectBotRandom(root,1,2,2,&target,&link,&pool)&&selectBotRandom(root,1,2,3,&target,&link,&pool),"missing pistol pool does not suppress rifle");
 mem[container+0x240]=99;ck(!selectBotRandom(root,1,2,3,&target,&link,&pool),"Bot special99 excluded");mem[container+0x240]=5;BeginUnlockPolicyHud();ck(!selectBotRandom(root,1,2,3,&target,&link,&pool),"Bot incomplete static policy closed");
 policy();ck(FailProgression(Progression.epoch,0),"rule error accepted");for(U i=0;i<ProgressionContextCount;i++)ck(!Progression.levels[i],"all slots fail closed");ck(ConfigureProgression(false,2),"disable");ck(ProgressionAllows(1,2,8,64),"disabled no progression restriction");ck(!ProgressionAllows(1,2,9,0)&&!ProgressionAllows(1,2,2,65),"invalid slot level never admitted");
 ck(ConfigureProgression(true,2,1),"traveler-only");ck(ProgressionAllows(1,2,3,5),"traveler grants no progression restriction");
 std::printf("PASS %u checks: actual progression/catalog/Bot-selector/HUD-selection logic with engine doubles\n",checks);
}
'''
# Production consumer/signature coupling, independently checked from fixture doubles.
editor=(N/'editor.hpp').read_text();bridge=(N/'python_bridge.hpp').read_text();runner=(R/'work/custom-kit/bf2oe_progression_runner.py').read_text()
assert 'ProgressionAllows(destinationTeam,destinationPosition,choice->slot,choice->level)' in editor
assert '"iiiiiii",&epoch,&sequence,&team,&position,&slot,&kills,&level' in bridge
assert 'self.bridge.publish(epoch, seq, team, class_index, slot, kills, level)' in runner
assert '"progression_api",(int)ProgressionBridgeVersion' in bridge
assert 'ProgressionAllows(' not in function(bot,'selectBotRandom')
assert 'if(slot!=2&&slot!=3)continue' in function(bot,'prepareBotReceive')
assert 'for(U slot=2;slot<=3;slot++)' in function(bot,'prepareBotReceive')
with tempfile.TemporaryDirectory(prefix='customkit-slot-fixture-') as tmp:
 source=Path(tmp)/'fixture.cpp';binary=Path(tmp)/'fixture';source.write_text(cpp)
 subprocess.run(['g++','-std=c++17','-Wno-unknown-pragmas','-Wno-int-to-pointer-cast','-I'+str(N),str(source),'-o',str(binary)],check=True)
 subprocess.run([str(binary)],check=True)
