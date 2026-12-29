#!/usr/bin/env python3
"""Production Extras + NativeIdentity logic, explicit engine doubles; no game execution."""
from pathlib import Path
import re, subprocess, tempfile, gzip, struct, hashlib
ROOT=Path(__file__).resolve().parents[2]
S=(ROOT/'work/native/custom_kit_p349/editor.hpp').read_text()
I=(ROOT/'work/native/action_core/NativeIdentityCell.h').read_text()
# Read-only stock-byte contract: the Kit uses the already audited canonical
# proxy API, whose destructor invalidates the cell without retaining the Kit.
stock=gzip.open(ROOT/'work/inputs/stock-bf2-150.gz','rb').read()
assert hashlib.sha256(stock).hexdigest()=='2f08d8fced27d8512fc0d0681c33a0eb066947af08d156b191744cc89f4ac257'
pe=struct.unpack_from('<I',stock,0x3c)[0];sections=struct.unpack_from('<H',stock,pe+6)[0];table=pe+24+struct.unpack_from('<H',stock,pe+20)[0]
def at(va,n):
 rva=va-0x400000
 for i in range(sections):
  size,start,rawsize,raw=struct.unpack_from('<IIII',stock,table+40*i+8)
  if start<=rva<start+max(size,rawsize):return stock[raw+rva-start:raw+rva-start+n]
 raise AssertionError(hex(va))
assert at(0x8e5fc8,4)==struct.pack('<I',0x720890)
assert at(0x7207b0,7)==bytes.fromhex('c7400400000000')
assert at(0x720819,7)==bytes.fromhex('c7400400000000')
def block(s,start):
 a=s.index('{',start);end=a+1;depth=1
 while depth:
  depth+=(s[end]=='{')-(s[end]=='}');end+=1
 return s[start:end]
def fn(s,n):
 m=re.search(r'^(?:static |extern "C" )[^\n;]*\b'+n+r'\([^;\n]*\)\s*\{',s,re.M);assert m,n
 return block(s,m.start())
def decl(s,n):
 m=re.search(r'^struct '+n+r'\s*\{',s,re.M);assert m,n
 return block(s,m.start())+';'
head=r'''
#include <map>
#include <set>
#include <cstring>
#include <cstdlib>
#include <cstdio>
#include <cstdint>
#include <type_traits>
#define __declspec(x)
#define __cdecl
#define __thiscall
#define __fastcall
using U=uintptr_t; using u32=uintptr_t; using B=unsigned char;
// Diagnostic I/O is independently executed by extra-diagnostic-tests; this fixture isolates gameplay.
namespace ExtraDiagnostic {enum Kind {Create=1,Drop=2,Select=3,Rebuild=4};}
static void ExtraDiagnosticEvent(U,U,U,U,U,U,U,U=0,U=0,U=0,U=0){}
static unsigned checks=0;static void ck(bool x,const char* why){++checks;if(!x){printf("FAIL %s\n",why);exit(2);}}
static std::map<U,U> mem;static std::set<U> dead;static U next=0x10000,freed=0,created=0,denied=0;
static U field(U p,U off){ck(!dead.count(p),"never read destroyed owner");return mem[p+off];}
template<class T>static T field(void* p,U off){return (T)field((U)p,off);}
static U& cell(U p,U off){return mem[p+off];}
static void fillBytes(void* d,int v,U n){std::memset(d,v,n);}
static void nativeFree(void* p){ck(cell((U)p,0)==0,"release exactly last proxy reference");++freed;mem.erase((U)p);mem.erase((U)p+4);}
static void nativeProxy(void* o,void** out){U p=field((U)o,0x7c);if(!p){p=next;next+=0x400;cell(p,0)=1;cell(p,4)=(U)o;cell((U)o,0x7c)=p;}++cell(p,0);*out=(void*)p;}
template<class T>static T engine(U p){if(p==0x402d10)return reinterpret_cast<T>(&nativeFree);ck(p==0x720890,"only audited identity API");return reinterpret_cast<T>(&nativeProxy);}
template<class T>static T method(void* p,U off){ck(off==0x18,"canonical proxy slot");return (U)p==denied?T():engine<T>(0x720890);}
namespace Kit {extern "C" void CustomKitP349OnKitDestruct(U);}
static void destroy(U k){Kit::CustomKitP349OnKitDestruct(k);U p=field(k,0x7c);if(p){cell(p,4)=0;if(!--cell(p,0))nativeFree((void*)p);}dead.insert(k);}
static U kit(){U k=next;next+=0x400;dead.erase(k);cell(k,0x10)=k+1;cell(k,0x14)=77;cell(k,0x170)=k+8;return k;}
'''
code=head+'\n'+decl(I,'NativeIdentityCell')+'\n'
for n in ['NativeIdentityRelease','NativeIdentityClear','NativeIdentityLive','NativeIdentityCapture']:
 code+=fn(I,n).replace('--((u32*)proxy)[0]','--cell((U)proxy,0)')+'\n'
code+='namespace Kit {\n'+decl(S,'Extra')+'\nstatic U ExtraCount=0;\n'
code+='static struct {U dropped,erased;} CustomKitP349LifecycleTrace={}; static struct {U capacity,extrasMade,resets,generation,team,position,view,page,filtered;} CustomKitP349EditorTrace={}; static struct {U generation;} CustomKitP349ExternalTrace={1};\n'
code+=r'''
static bool failAllocation=false;
static void* kitReallocate(void* p,U bytes){return failAllocation?nullptr:std::realloc(p,bytes);}
static void kitFree(void* p){std::free(p);}
'''
code+=S[S.index('static Extra* Extras='):S.index('static void ExtraDiagnosticEvent(')]
for n in ['eraseExtraRecord','pruneDestroyedExtras','CustomKitP349OnKitDestruct']:code+=fn(S,n)+'\n'
code+=decl(S,'ExtraOwnerLease')+'\n'
code+='struct StubChoice{char name[64];};static StubChoice SavedContexts[14][9]={};static U SavedContextGeneration=0,ActiveKit=0,SelectedItems[9]={};static bool ActiveBotRandomPolicy=false;static U ProbeResetEditor=1;static void ResetInteraction(U){}static void ClearWorkingChoices(){}\n'

code+=r'''
static std::map<std::pair<U,U>,U> inventory;
static U directItem(U k,U t,U=0){return inventory[{k,t}];}
static bool policy=true;static U ActiveUnlockPolicyTicket=1;
static bool ActiveUnlockPolicyTicketCurrent(U,U){return policy;}
static std::map<U,U> assignedIndex;static U query(U,U){return 0;}static void set(U,U){}static void setIndex(U item,U value){assignedIndex[item]=value;}
static U create(U t){U item=next;next+=0x400;cell(item,0x10)=item+1;cell(item,0x14)=t;++created;return item;}
static U initialize(U){return 0;}static void flags(U,U,U){}
static U insert(U addr,void* out,void* entry){U item=*(U*)entry;inventory[{addr-0x16c,field(item,0x14)}]=item;*(U*)out=next;next+=0x400;return 1;}
'''
f=fn(S,'makeExtra')
for a,b in {
 '((Query)field(field(target,0),0xc))(target,0x985fd2)':'query(target,0x985fd2)',
 '((Set)field(field(transform,0),0x74))(transform,link+0x28)':'set(transform,link+0x28)',
 '((Get)field(field(target,0),0x50))(target)':'create(target)',
 '((Set)field(field(item,0),0x110))(item,ordinal)':'setIndex(item,ordinal)',
 '((Set)field(field(kit,0),0xf0))(kit,item)':'set(kit,item)',
 '((Set)field(field(item,0),0xe8))(item,link+0x28)':'set(item,link+0x28)',
 '((Get)field(field(item,0),0x1c))(item)':'initialize(item)',
 '((Flags)0x71adb0)(item,0,0x100)':'flags(item,0,0x100)',
 '((Insert)0x595330)(kit+0x16c,result,entry)':'insert(kit+0x16c,result,entry)',
}.items():
 assert a in f,a;f=f.replace(a,b)
code+=f+'\n'+fn(S,'knownExtra')+'\n'+fn(S,'ResetEditor')+'\n'
code+=re.search(r'enum ExtraRetirementResult \{[^\n]+',S).group()+'\nstatic bool ExtraRetirementBusy=false;\n'+decl(S,'ExtraRetirementScope')+'\n'
code+=r"""
static U eraseCalls=0,detachCalls=0,retireCalls=0,failDetach=0,failRetire=0,retireKit=0;
static B byteField(U p,U off){return (B)field(p,off);}
static void rebuildTree(U k){U head=field(k,0x170),last=0;cell(head,4)=head;
 for(U i=0;i<ExtraCount;++i){Extra& e=Extras[i];if(e.kit!=k||!mem[e.node+0xc])continue;
  if(last)cell(last,8)=e.node;else cell(head,4)=e.node;
  cell(e.node,0)=head;cell(e.node,8)=head;last=e.node;
 }
}
static U erase(U addr,U*,U node){++eraseCalls;ck(mem[node+0xc]!=0,"map node never erased twice");mem[node+0xc]=0;rebuildTree(addr-0x16c);return 1;}
static void detach(U parent,U item){++detachCalls;if(detachCalls==failDetach)return;
 U prev=0;for(U c=field(parent,0x30);c;c=field(c,0x2c)){if(c==item){cell(prev?prev:parent,prev?0x2c:0x30)=field(c,0x2c);cell(c,0x28)=0;return;}prev=c;}
 ck(false,"detach requires current child membership");
}
static B retire(U item){++retireCalls;dead.insert(item);return retireCalls!=failRetire;}
"""
for n in ['collectRetirementChildren','retireRecordedExtras']:
 part=fn(S,n)
 part=re.sub(r'\*\(B\*\)\((kit|node|e->item)\+(0x[0-9a-f]+)\)',r'byteField(\1,\2)',part)
 part=part.replace('((Erase)0x63ab30)(kit+0x16c,&output,plans[n].node)','erase(kit+0x16c,&output,plans[n].node)')
 part=part.replace('((Detach)0x71da00)(plan->parent,plan->item)','detach(plan->parent,plan->item)')
 part=part.replace('((Retire)0x4409e0)(plan->item)','retire(plan->item)')
 part=part.replace('__stdcall','')
 code+=part+'\n'
code+=r"""
static U retirementBatch(U count=3){
 U k=kit();cell(k,0)=0x8e5fb0;cell(0x8e5fb0,0xec)=0x6cfb80;cell(0x8e5fb0,0xf4)=0x71da00;
 U previous=0;
 for(U n=0;n<count;++n){U item=makeExtra(k,77,800+n,8);ck(item!=0,"prepare retirement fixture");
  Extra& e=Extras[ExtraCount-1];cell(e.node,0xc)=item;cell(e.node,0x10)=0;
  cell(item,0x28)=k;cell(item,0x2c)=0;if(previous)cell(previous,0x2c)=item;else cell(k,0x30)=item;previous=item;
 }
 rebuildTree(k);eraseCalls=detachCalls=retireCalls=failDetach=failRetire=0;return k;
}
}
"""

K=ROOT/'work/native/custom_kit_p349'
ui=(K/'interaction.hpp').read_text()
atlas=(K/'atlas_icons.hpp').read_text()
code+='namespace Kit {\n'+decl((K/'directory.hpp').read_text(),'DirectoryRow')+'\n'
code+=r'''
static U* Filtered=nullptr;static U FilteredCapacity=0,admissions=0;
static struct {U count,overflow;DirectoryRow* rows;} CustomKitP349DirectoryTrace={};
static bool visibleRow(DirectoryRow* r,U slot){return r->slot==slot;}
static bool allowedRow(DirectoryRow* r,U){++admissions;return !r->level;}
static void copyBytes(void* d,const void* s,U n){std::memcpy(d,s,n);}
'''
for source,n in [(atlas,'atlasFold'),(atlas,'atlasHash'),((K/'RuntimeBody.hpp').read_text(),'equals'),(ui,'displayNameStart'),(ui,'nameSortChar'),(ui,'compareEquipmentNames'),(S,'reserveFiltered'),(S,'filterEditorRows')]:
 code+=fn(source,n)+'\n'
code+=r'''
static U EditorOffset=0,WheelRemainder=0,ctx=0;
static U editorContext(){return ctx;}
static struct {U customKitNameMode;} RuntimeConfig={};
static struct {U ticket;} ListTicket={};
static StubChoice Saved[9]={};
static bool SearchEditing=false,UnlockPolicyBuilding=true;
struct TextBuffer {char b[64];};
static void equipmentDisplayName(TextBuffer* out,DirectoryRow*,U){strcpy(out->b,"DISPLAY");}
''' + '\n'.join(fn((K/'unlock_policy.hpp').read_text(),n) for n in ('unlockPolicyLower','unlockPolicyPrefix','unlockPolicyNumber'))+'\n'+fn((K/'directory.hpp').read_text(),'safeName')+'\n'+fn(S,'nameCopy')+'\n'+(K/'catalog_overrides.hpp').read_text()+'\n'+(K/'loadout_browser.hpp').read_text().replace('FilterKey.ticket','ListTicket.ticket')+r'''
static void checkList(){
 static DirectoryRow rows[2049]={};
 CustomKitP349DirectoryTrace.rows=rows;CustomKitP349DirectoryTrace.count=2049;
 for(U i=0;i<2048;++i){
  rows[i].slot=3;rows[i].level=i<1024;
  sprintf(rows[i].name,i<1024?"Gun%u":"GUN%u",1024-(unsigned)(i%1024));
 }
 rows[2048].slot=2;filterEditorRows(3);
 ck(CustomKitP349EditorTrace.filtered==1024&&admissions==2048,"one admission per candidate");
 for(U i=0;i<1024;++i)ck(Filtered[i]==2047-i,"natural sort with later eligible duplicates");
 CustomKitP349DirectoryTrace.count=5;
 const char* names[]={"Gun9","Gun3","Gun02","Gun2","gun9"};
 for(U i=0;i<5;++i){strcpy(rows[i].name,names[i]);rows[i].level=i==1||i==0;}
 filterEditorRows(3);
 ck(CustomKitP349EditorTrace.filtered==4&&Filtered[0]==2&&Filtered[1]==3&&Filtered[2]==4&&Filtered[3]==1,"stable ties and locked last");
 SavedContextGeneration=1;openSlot(3);
 strcpy(Saved[3].name,"GUN9");strcpy(FavoriteCodes[FavoriteCount++],"gun2");refineList(3);
 ck(Filtered[0]==4&&Filtered[1]==3,"selected before favorites");
 browsing().favorites=true;filterEditorRows(3);refineList(3);
 ck(CustomKitP349EditorTrace.filtered==1&&Filtered[0]==3,"favorites only");
 browsing().favorites=false;browsing().available=true;strcpy(browsing().query,"uN");
 filterEditorRows(3);refineList(3);ck(CustomKitP349EditorTrace.filtered==3,"case-insensitive filter skips locked");
 strcpy(browsing().query,"display");RuntimeConfig.customKitNameMode=1;
 filterEditorRows(3);refineList(3);ck(CustomKitP349EditorTrace.filtered==3,"HUD key search");
 browsing().offset=42;openSlot(2);ck(!EditorOffset,"new slot starts fresh");openSlot(3);
 ck(EditorOffset==42,"restore scroll");ctx=1;openSlot(3);ck(!EditorOffset,"separate class scroll");
 ctx=0;++SavedContextGeneration;openSlot(3);ck(!FavoriteCount&&!EditorOffset&&!browsing().query[0],"no cross-map state");
 ck(category("usrif_m16a2")==1&&category("RUSNI_svd")==3&&category("custom")==8,"code categories");
 beginCatalog();ck(catalogCommand("__ckxp_catalog_2_1_a4d342d41_gun9"),"catalog command");
 ck(CatalogCount==1&&AliasCount==1&&catalogEntry("GUN9")->category==2,"override exact code");
 browsing().category=2;strcpy(browsing().query,"m4-a");filterEditorRows(3);refineList(3);
 ck(CustomKitP349EditorTrace.filtered==1&&Filtered[0]==4,"search ASCII alias and manual category without changing source");
 catalogCommand("__ckxp_catalog_9_1_a4d_gun3");ck(CatalogCount==1,"reject invalid category");
 beginCatalog();ck(!catalogEntry("gun9")&&!AliasCount,"HUD reload clears overrides");
 kitFree(Filtered);Filtered=nullptr;FilteredCapacity=0;
}
}
'''
code+=r'''
namespace Kit {
'''+decl(S,'EditorListKey')+'\n'+decl(S,'DeploymentStatus')+'\n'+decl(S,'LocalDeployment')+r'''
static DeploymentStatus Deployments[14]={};static EditorListKey FilterKey={};
static U SidebarRows[9]={};
static bool ReceiveBusy=false,TravelerCommitting=false,controlled=false,permitted=true,earned=true;
static U heldActor=0;
struct TravelerTicket{U actor,player,oldTemplate;};
static U checkedKit(U,U){return 77;}
static U lookupTemplate(const char*){return 78;}
static bool TravelerCapture(U,TravelerTicket* p){if(!controlled)return false;*p={heldActor,99,77};return true;}
static U UnlockPolicyTicket(){return 1;}
static bool UnlockPolicyAllows(const char*,U,U){return permitted;}
static bool ProgressionAllows(U,U,U,U,const char*){return earned;}
'''
for helper in ['TravelerItemAt','TravelerInventoryMatches','TravelerOwned']:
 code+=fn((K/'traveler.hpp').read_text(),helper)+'\n'
for helper in ['StoreChoices','finishLocalDeployment','currentSlotState','slotState']:
 code+=fn(S,helper)+'\n'
code+=r'''
static void checkDeployment(){
 EditorListKey key={1,2,1,3,4,5};
 ck(key.matches(key),"same list can scroll");
 for(U EditorListKey::* member:{&EditorListKey::generation,&EditorListKey::builds,&EditorListKey::team,&EditorListKey::position,&EditorListKey::slot,&EditorListKey::ticket}){
  EditorListKey other=key;++(other.*member);ck(!key.matches(other),"changed list key invalidates cache");
 }
 key.ticket=0;ck(!key.matches(key),"unstable policy cannot cache");
 U actor=kit(),k=kit(),item=kit(),rows=kit();ActiveKit=k;SavedContextGeneration=1;
 cell(actor,0x1f0)=k;cell(actor,0x1fc)=rows;cell(actor,0x200)=rows+36;
 LocalDeployment d={1,4,0,field(actor,0x10),field(k,0x10),12,{}};
 SelectedItems[3]=cell(rows,12)=item;d.itemIds[3]=field(item,0x10);
 finishLocalDeployment(d,actor,k,1);ck(Deployments[4].failed==4,"partial apply is per slot");
 ++cell(item,0x10);finishLocalDeployment(d,actor,k,1);ck(Deployments[4].failed==12,"reused item address rejected");
 --cell(item,0x10);d.requested=8;finishLocalDeployment(d,actor,k,1);ck(!Deployments[4].failed,"retry clears failure");
 ++Deployments[4].revision;finishLocalDeployment(d,actor,k,0);ck(!Deployments[4].failed,"old receipt cannot replace a new selection");
 ctx=4;CustomKitP349EditorTrace.team=1;CustomKitP349EditorTrace.position=4;CustomKitP349EditorTrace.generation=1;
 memset(Saved,0,sizeof Saved);strcpy(Saved[2].name,"pistol");strcpy(Saved[3].name,"rifle");StoreChoices(0);
 SidebarRows[3]=1;
 ck(Deployments[4].pending==12&&!strcmp(slotState(3),"Next spawn"),"await only two chosen slots");
 d.revision=Deployments[4].revision;d.requested=12;d.creation=4;finishLocalDeployment(d,actor,k,1);
 ck(Deployments[4].confirmed==8&&!strcmp(slotState(3),"Last applied"),"deployment receipt never proves current inventory");
 heldActor=actor;controlled=true;U owner=kit();cell(item,0x1e4)=owner;cell(owner,4)=99;cell(item,0x14)=78;
 ck(!strcmp(slotState(3),"Carried"),"live local owner and current matching inventory");
 cell(item,0x14)=79;
 ck(!strcmp(slotState(3),"Other item"),"live replacement after spawn");
 cell(owner,4)=100;
 ck(!strcmp(slotState(3),"Last applied"),"untrusted owner cannot claim current loadout");
 cell(rows,12)=0;ck(!strcmp(slotState(3),"Empty now"),"valid slot cleared live");controlled=false;
 SidebarRows[3]=0;static DirectoryRow source={};source.slot=3;strcpy(source.name,"rifle");source.level=5;
 CustomKitP349DirectoryTrace.rows=&source;CustomKitP349DirectoryTrace.count=1;
 permitted=false;ck(!strcmp(slotState(3),"Condition"),"static condition distinguished");
 permitted=true;earned=true;ck(!strcmp(slotState(3),"Missing"),"missing link with eligible positive level is not a lock");
 earned=false;ck(!strcmp(slotState(3),"Locked"),"real progression block");
 earned=true;SidebarRows[3]=1;
 Saved[3]=StubChoice();StoreChoices(3);Saved[2]=StubChoice();StoreChoices(0);
 ck(Deployments[4].pending==12&&!strcmp(slotState(3),"Default next"),"full reset retains prior single-slot reset");
 d.defaults=12;d.revision=Deployments[4].revision;d.requested=d.creation=0;ActiveKit=0;
 finishLocalDeployment(d,actor,k,0);
 ck(!strcmp(slotState(3),"Retry default")&&Deployments[4].pending==12,"failed stock-only receive retains pending defaults");
 finishLocalDeployment(d,actor,k,1);
 ck(!strcmp(slotState(3),"Default")&&!Deployments[4].pending,"stock-only receive consumes reset without active rebuild");
 strcpy(Saved[3].name,"rifle");StoreChoices(3);Saved[3]=StubChoice();StoreChoices(3);
 d.defaults=8;d.revision=Deployments[4].revision;
 ck(Deployments[4].pending==8,"last selected slot alone awaiting default");
 finishLocalDeployment(d,actor,k,1);
 ck(!Deployments[4].pending&&!Deployments[4].failed&&!Deployments[4].confirmed,"last single reset clears stale result");
 SelectedItems[3]=ActiveKit=SavedContextGeneration=0;
}
}
int main(){using namespace Kit;
 checkDeployment();checkList();
 // Consecutive rounds, same process and no setKit reset; old native Kit owners die.
 for(U round=0;round<13;++round){
  U owners[80];for(U i=0;i<80;++i){owners[i]=kit();ck(makeExtra(owners[i],77,200+i,8)!=0,"new round equipment remains selectable");}
  for(U i=0;i<80;++i)destroy(owners[i]);
 }
 pruneDestroyedExtras();ck(ExtraCount==0&&freed==1040,"all dead owner references released");
 // A retained proxy does not retain the object. Address/id reuse is independent.
 U k=kit(),item=makeExtra(k,77,300,8),oldproxy=field(k,0x7c),id=field(k,0x10);
 ck(knownExtra(k,item),"recorded equipment tracked");U second=makeExtra(k,77,303,8);ck(second&&assignedIndex[item]==0&&assignedIndex[second]==1,"distinct inventory ordinal per same owner");++CustomKitP349ExternalTrace.generation;
 ResetEditor();ck(ExtraCount==2&&knownExtra(k,item),"live inventory provenance survives resource/editor reset");
 destroy(k);dead.erase(k);cell(k,0x7c)=0;cell(k,0x10)=id;cell(k,0x14)=77;cell(k,0x170)=k+8;inventory.clear();
 U item2=makeExtra(k,77,301,8);ck(item2&&ExtraCount==1&&field(k,0x7c)!=oldproxy,"address and id ABA cannot inherit old owner");
 ck(!knownExtra(k,item)&&knownExtra(k,item2),"old/new weapon identities separated");U itemId=field(item2,0x10);cell(item2,0x10)=itemId+1;ck(!knownExtra(k,item2),"reused weapon address with new id rejected");cell(item2,0x10)=itemId;
 // Recycled but still-live object: an ID change is NOT evidence of destruction.
 cell(k,0x10)=id+2;pruneDestroyedExtras();ck(ExtraCount==1,"live recycled kit record retained for native prune");cell(k,0x10)=id;
 // Failed preparation releases the temporary reference and does not create an item.
 U p=field(k,0x7c),refs=field(p,0),made=created;policy=false;
 ck(!makeExtra(k,77,302,8)&&field(p,0)==refs&&created==made,"failed policy releases owner lease");policy=true;
 denied=k;ck(!makeExtra(k,77,302,8)&&field(p,0)==refs,"unsupported proxy fails closed");denied=0;
 destroy(k);pruneDestroyedExtras();ck(ExtraCount==0,"disconnect destruction cleaned");
 // True live capacity still fails closed, existing direct item still works.
 U owners[256];for(U i=0;i<256;++i){owners[i]=kit();ck(makeExtra(owners[i],77,400+i,8)!=0,"fill live ledger");}
 U extra=kit();failAllocation=true;U beforeCreate=created;
 ck(!makeExtra(extra,77,999,8)&&ExtraCount==256&&created==beforeCreate,"failed growth leaves all owners intact");
 ck(makeExtra(owners[0],77,400,8)!=0,"existing inventory allowed at capacity");
 failAllocation=false;
 ck(makeExtra(extra,77,999,8)&&ExtraCount==257,"grow beyond the legacy global limit");
 for(U i=0;i<256;++i)ck(knownExtra(owners[i],inventory[{owners[i],400+i}]),"growth preserves every owner");
 for(U i=0;i<256;++i)destroy(owners[i]);
 destroy(extra);pruneDestroyedExtras();ck(!ExtraCount&&!ExtraPending,"grown ledger releases all refs");
 // Mid-batch native failure retains unprocessed metadata and supports safe retry.
 inventory.clear();U batch=retirementBatch(257);
 failAllocation=true;
 ck(retireRecordedExtras(batch,field(batch,0x10),77,0)==ExtraRetireInvalidKit&&!eraseCalls&&ExtraCount==257,"plan allocation failure leaves batch untouched");
 failAllocation=false;
 // Model children still attached after native code removed their tree nodes.
 cell(field(batch,0x170),4)=field(batch,0x170);
 ck(retireRecordedExtras(batch,field(batch,0x10),77,0)==ExtraRetireOkay&&retireCalls==257&&!ExtraCount,"retire more than 256 live children on one Kit");
 destroy(batch);inventory.clear();batch=retirementBatch();failDetach=2;
 ck(retireRecordedExtras(batch,field(batch,0x10),77,0)==ExtraRetireDetachFailed,"second detach fails");
 ck(ExtraCount==2&&eraseCalls==3&&retireCalls==1,"later records survive partial retirement");
 failDetach=0;ck(retireRecordedExtras(batch,field(batch,0x10),77,0)==ExtraRetireOkay,"retry remaining live children");
 ck(ExtraCount==0&&eraseCalls==3&&retireCalls==3,"retry never double erases or retires");destroy(batch);
 inventory.clear();batch=retirementBatch();failRetire=2;
 ck(retireRecordedExtras(batch,field(batch,0x10),77,0)==ExtraRetireUncertain,"native retirement failure quarantined");
 ck(ExtraCount==2&&eraseCalls==3&&retireCalls==2,"failed and later records remain");
 ck(retireRecordedExtras(batch,field(batch,0x10),77,0)==ExtraRetireUncertain&&retireCalls==2,"unknown outcome never blindly retried");
 destroy(batch);pruneDestroyedExtras();ck(ExtraCount==0,"owner destruction releases quarantined records");
 printf("PASS %u checks: production Extras and NativeIdentity, explicit engine doubles\n",checks);
}
'''
# Also pin the actual production release/reset wiring, not just helpers in isolation.
assert 'ExtraCount=0' not in fn(S,'ResetEditor')
assert 'pruneDestroyedExtras();' in fn(S,'ResetEditor')
assert 'eraseExtraRecord(i)' in fn(S,'pruneExtras')
assert 'eraseExtraRecord(record)' in fn(S,'retireRecordedExtras')
with tempfile.TemporaryDirectory(prefix='kit-lifetime-') as temp:
 for label,text,expected in [('fixed',code,0),('old-capacity-mutation',code.replace(fn(S,'CustomKitP349OnKitDestruct'),'extern "C" void CustomKitP349OnKitDestruct(U){}'),2)]:
  src=Path(temp)/(label+'.cpp');src.write_text(text);out=Path(temp)/label
  subprocess.run(['g++','-std=c++17','-O0',str(src),'-o',str(out)],check=True)
  r=subprocess.run([str(out)],capture_output=True,text=True);print(label+': '+r.stdout.strip());assert r.returncode==expected,r.stderr
