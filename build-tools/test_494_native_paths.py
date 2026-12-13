"""Compile actual selector/receive-completion source with explicitly mocked engine seams."""
from pathlib import Path
import sys,json
ROOT=Path(__file__).resolve().parent.parent
sys.path.insert(0,str(ROOT/'build-tools'))
import build
def function(text,name):
 a=text.index('static '+('bool ' if name=='TravelerSelectWeapon' else 'void ')+name+'(')
 b=text.index('\n}\n',a)+3
 return text[a:b]
def main():
 build.LOGDIR.mkdir(exist_ok=True);build.find_tools()
 out=ROOT/'work/artifacts/validation494';out.mkdir(exist_ok=True,parents=True)
 traveler=function((ROOT/'work/native/custom_kit_p349/traveler.hpp').read_text('utf-8'),'TravelerSelectWeapon')
 bot=function((ROOT/'work/native/custom_kit_p349/bot_candidate.hpp').read_text('utf-8'),'finishBotReceive')
 prefix=r'''#include <cassert>
#include <cstdlib>
#include <cstdio>
typedef unsigned int U;
#include "HEADER"
struct Choice {U slot,target;};
struct DirectoryRow {U slot,target,legal;};
static struct {U count;DirectoryRow rows[16];} CustomKitP349DirectoryTrace={};
static void* kitReallocate(void* p,U n){return realloc(p,n);}
static void kitFree(void* p){free(p);}
static bool TravelerRandomIndex(U count,U* index){if(!count)return false;*index=0;return true;}
static bool TravelerRowChoice(const DirectoryRow& row,U,U,U slot,Choice* choice,U* target,U* link){if(!row.legal)return false;choice->slot=slot;choice->target=row.target;*target=row.target;*link=0;return true;}
static SelectionHistory::Book<256,28> BotHistory={};
struct BotReceiveRecord {U prepared,actor,kit,actorId,kitId,mode,generation,player,team,position;};
struct BotReceiveDiagnostic {U receiveResult,observed,appliedMask;};
struct BotHistoryReceipt {U playerKey,targets[4],items[4],itemIds[4],policy,historyRevision;};
static BotReceiveRecord BotPendingRecord={};static BotReceiveDiagnostic BotPendingDiagnostic={};static BotHistoryReceipt BotHistoryPending={};
static bool BotReceivePending=false;static U SelectedItems[4]={};
static struct {U generation;} CustomKitP349ExternalTrace={4};
static U& field(U object,U offset){return *(U*)(object+offset);}
static U player=111;static bool policy=true;
static U actorPlayer(U){return player;}
static bool UnlockPolicyStaticTicketCurrent(U){return policy;}
static void WriteBotReceiveLog(const BotReceiveRecord&,const BotReceiveDiagnostic&){}
static U actor[160]={},kit[128]={},inventory[4]={},item2[160]={},item3[160]={},owner[8]={};
static void prepare(){
 U a=(U)actor,k=(U)kit;field(a,0x10)=7;field(k,0x10)=8;field(a,0x1f0)=k;field(a,0x1fc)=(U)inventory;field(a,0x200)=(U)(inventory+4);
 BotPendingRecord=BotReceiveRecord{1,a,k,7,8,2,4,111,1,0};BotHistoryPending=BotHistoryReceipt();BotPendingDiagnostic=BotReceiveDiagnostic();
 BotHistoryPending.playerKey=9;BotHistoryPending.historyRevision=BotHistory.revision;BotHistoryPending.policy=1;
 SelectedItems[2]=(U)item2;SelectedItems[3]=(U)item3;inventory[2]=(U)item2;inventory[3]=(U)item3;
 field((U)owner,4)=111;field((U)item2,0x1e4)=(U)owner;field((U)item3,0x1e4)=(U)owner;
 field((U)item2,0x10)=22;field((U)item3,0x10)=33;field((U)item2,0x14)=200;field((U)item3,0x14)=300;
 BotHistoryPending.items[2]=(U)item2;BotHistoryPending.items[3]=(U)item3;BotHistoryPending.targets[2]=200;BotHistoryPending.targets[3]=300;BotHistoryPending.itemIds[2]=22;BotHistoryPending.itemIds[3]=33;
 BotReceivePending=true;player=111;policy=true;
}
'''.replace('HEADER',(ROOT/'work/native/custom_kit_p349/selection_history.hpp').as_posix())
 tests=r'''
int main(){
 Choice chosen={};U target=0;
 CustomKitP349DirectoryTrace.count=4;CustomKitP349DirectoryTrace.rows[0]={1,99,1};CustomKitP349DirectoryTrace.rows[1]={2,100,1};CustomKitP349DirectoryTrace.rows[2]={2,100,1};CustomKitP349DirectoryTrace.rows[3]={3,200,1};
 assert(TravelerSelectWeapon(1,0,2,3,&chosen,100,&target)&&chosen.slot==3&&target==200);
 assert(TravelerSelectWeapon(1,0,2,3,&chosen,200,&target)&&chosen.slot==2&&target==100);
 CustomKitP349DirectoryTrace.count=3;
 assert(TravelerSelectWeapon(1,0,2,3,&chosen,100,&target)&&chosen.slot==2&&target==100);
 assert(TravelerSelectWeapon(1,0,1,1,&chosen,99,&target)&&chosen.slot==1&&target==99);
 CustomKitP349DirectoryTrace.count=0;assert(!TravelerSelectWeapon(1,0,1,1,&chosen,0,&target));
 BotHistory.clear();prepare();finishBotReceive((U)actor,(U)kit,0);assert(BotHistory.previous(4,111,9,0)==0);
 prepare();finishBotReceive((U)actor,(U)kit,0x100);assert(BotHistory.previous(4,111,9,0)==0);
 prepare();inventory[3]=999;finishBotReceive((U)actor,(U)kit,1);assert(BotHistory.previous(4,111,9,0)==200&&BotHistory.previous(4,111,9,1)==0);
 assert(BotHistory.previous(4,112,9,0)==0&&BotHistory.previous(4,111,10,0)==0&&BotHistory.previous(4,111,9,2)==0);
 prepare();player=112;finishBotReceive((U)actor,(U)kit,1);assert(BotHistory.previous(4,111,9,1)==0);
 prepare();policy=false;finishBotReceive((U)actor,(U)kit,1);assert(BotHistory.previous(4,111,9,1)==0);
 prepare();field((U)actor,0x10)=70;finishBotReceive((U)actor,(U)kit,1);assert(BotHistory.previous(4,111,9,1)==0);
 prepare();BotHistory.clear();finishBotReceive((U)actor,(U)kit,1);assert(BotHistory.previous(4,111,9,0)==0);
 prepare();finishBotReceive((U)actor,(U)kit,1);assert(BotHistory.previous(4,111,9,0)==200&&BotHistory.previous(4,111,9,1)==300);
 BotHistory.clear();prepare();field((U)item2,0x14)=999;finishBotReceive((U)actor,(U)kit,1);assert(BotHistory.previous(4,111,9,0)==0&&BotHistory.previous(4,111,9,1)==300);
 BotHistory.clear();prepare();field((U)item2,0x10)=999;finishBotReceive((U)actor,(U)kit,1);assert(BotHistory.previous(4,111,9,0)==0);
 BotHistory.clear();prepare();field((U)owner,4)=999;finishBotReceive((U)actor,(U)kit,1);assert(BotHistory.previous(4,111,9,0)==0&&BotHistory.previous(4,111,9,1)==0);
 puts("actual TravelerSelectWeapon + finishBotReceive source: grouped/singleton/duplicate/failure/partial/owner/policy/identity/reset PASS");
}
'''
 source=out/'native_path_fixture.cpp';source.write_text(prefix+'\n'+traveler+'\n'+bot+'\n'+tests,'utf-8');exe=out/'native_path_fixture.exe'
 build.run([build.tool('cl'),'/nologo','/std:c++17','/utf-8','/O2','/MT','/EHsc',str(source),'/Fo'+str(out)+'\\','/Fe'+str(exe)])
 build.run([str(exe)])
 (out/'native-path-results.json').write_text(json.dumps({'status':'PASS','sourceFunctions':['TravelerSelectWeapon','finishBotReceive'],'engineSeams':'explicit mocks for row admission/PRNG/native Player/policy/field memory; no game code executed','game':'NOT_RUN'},indent=2)+'\n','utf-8')
if __name__=='__main__':main()
