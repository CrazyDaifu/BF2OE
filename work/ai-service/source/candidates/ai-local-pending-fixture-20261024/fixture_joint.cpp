#include <windows.h>
#include <cstdint>
#include <cstring>
#include <vector>
#include <iostream>
#include <fstream>
#include <sstream>
#include <chrono>
#include <string>
#include <stdexcept>
#include <intrin.h>
#include <thread>
#include <mutex>
#include <atomic>
#include "../ai-aidll-bridge-20261024/bridge_layout.hpp"
#include "../ai-aidll-bridge-20261024/bridge_abi.hpp"
// Artificial ABI/output/ownership host. This is not a game scheduler or CPU benchmark.
static std::atomic<unsigned char*> jointImage{nullptr};
static std::atomic<unsigned> readyCount{0};
static std::atomic<bool> startLoops{false};
static std::mutex metadataMutex;
static std::string localMetadata,clusterMetadata;
static bool isMaterialMode(const std::string&mode){return mode=="endpoint_material"||mode=="endpoint_material_block"||mode=="endpoint_material_after_ready"||mode=="nonendpoint_material";}
static void fixtureReady(bool isLocal,const std::string& value){
 std::string clean=value;while(!clean.empty()&&(clean.back()=='\n'||clean.back()=='\r'))clean.pop_back();
 {std::lock_guard<std::mutex> lock(metadataMutex);(isLocal?localMetadata:clusterMetadata)=clean;}
 ++readyCount;
 while(!startLoops.load())Sleep(1);
}
namespace local {
using U=uint32_t;static U addr(const void*p){return reinterpret_cast<U>(p);}
struct Node{U opaque0,opaque4;Node*parent;Node*previous;U polygon,g,f,depth,xyz[3];};static_assert(sizeof(Node)==44,"node");
struct Resource{U status,p4,maxiter,maxdepth,iteration,p14,p18,owner,manager,other[8],result;};
struct Row{U polygon,previous,xyz[3];};
struct Output{U pad,vtable;Row*begin;Row*end;Row*cap;U pad14,cost;};
static Resource resource,other_resource;static Resource*vec[3]={nullptr,&resource,&other_resource};static Resource*current=&resource;static U which_resource=0;static U engine[96],primary[32],list[8],nav[128],reservation=0x12345678;
static float vertices[21]={0,0,0,2,0,0,2,0,2,0,0,2,-1,0,1,2,0,0,4,0,0};static U indices[12]={0,1,2,3,4,5,6},mapnodes[6]={0,0,0,0,0x201,0},nodepolys[2]={0,1};
static U alt_object[3],region_object[3];static unsigned char alt_head[20],region_head[16],alt_nodes[3][20],region_nodes[2][16],alt_nodes_copy[3][20];
static void tree_word(unsigned char*p,U off,U value){memcpy(p+off,&value,4);}
static void make_sets(){
 const U keys[3]={7,9,11};alt_head[17]=1;region_head[15]=1;
 for(U i=0;i<3;++i){tree_word(alt_nodes[i],0,addr(alt_head));tree_word(alt_nodes[i],4,addr(alt_nodes[1]));tree_word(alt_nodes[i],8,addr(alt_head));tree_word(alt_nodes[i],12,keys[i]);}
 tree_word(alt_nodes[1],0,addr(alt_nodes[0]));tree_word(alt_nodes[1],4,addr(alt_head));tree_word(alt_nodes[1],8,addr(alt_nodes[2]));
 tree_word(alt_head,0,addr(alt_nodes[0]));tree_word(alt_head,4,addr(alt_nodes[1]));tree_word(alt_head,8,addr(alt_nodes[2]));alt_object[1]=addr(alt_head);alt_object[2]=3;
 for(U i=0;i<2;++i){tree_word(region_nodes[i],0,addr(region_head));tree_word(region_nodes[i],4,addr(i?region_nodes[0]:region_head));tree_word(region_nodes[i],8,addr(region_head));U key=i?0xabcd:0x1234;memcpy(region_nodes[i]+12,&key,2);}
 tree_word(region_nodes[0],8,addr(region_nodes[1]));tree_word(region_head,0,addr(region_nodes[0]));tree_word(region_head,4,addr(region_nodes[0]));tree_word(region_head,8,addr(region_nodes[1]));region_object[1]=addr(region_head);region_object[2]=2;
}
static U check_words[3000];static U tree[40],rows[15],neighbors[12],manager[20],startnode[12],goalnode[12],goalnode2[12],cost[4],costvec[4],costobject[4];
static std::vector<Row> adopted_rows;static U adopted_cost=0;
static U manager2[20],scratch2[256],list2[8];static U*current_manager=manager;static U*current_list=list;
static U adoptions1=0,adoptions2=0,reverse_pairs=0;
struct Adoption{U resource_index,cost;std::vector<Row>rows;};static std::vector<Adoption>adoption_log;
static Node native_nodes[3];static U scratch[256];static Row output_rows[256];static Output output;
static U entry,wrapper_sp,reg_eax,reg_ecx,reg_esi,reg_edi,reg_ebp,stack_token,kind_now,module;
static U snapshot[9],wrong_gp,wrong_fp,wrong_pc,wrong_args,wrong_state,native_calls,consumes,cycles,adopted_cycles,canceled_cycles;
static U expected_pc,skip_gp,subject_override=0,other_calls=0;static const double deadline=13.25,sentinel=3.25;
static bool localTerminalMode=false;static U terminalAdopted=0,terminalConsumed=0,terminalNative=0,terminalReused=0,terminalResets=0,fpConfigurations=0;
static bool materialMode=false,materialFormal=false,materialAfterReady=false,materialShapeOK=true;
static std::string materialModeName;
static U materialPrepared=0,materialTarget=1,materialActivations=0,materialSwitches=0,materialResets=0,materialStaleFlips=0,materialReadyCookie=0;
static U materialShape[3],materialFirst[3];
static U pendingSteps=0,pendingPollsVerified=0;
struct MaterialTransition{U cycle,polygon,before,after,cookie;std::string phase;};
static std::vector<MaterialTransition>materialTransitions;
static U activeMaterialBase(){
 bf2_bridge::Control control{};SIZE_T done=0;
 if(!ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(module+bf2_bridge::DataRva),&control,sizeof(control),&done)||done!=sizeof(control))return 0;
 return control.active_local==1?control.local_base:0;
}
static U formalMaterialBase(){
 const U base=activeMaterialBase();if(!base)return 0;U header[24]{};SIZE_T done=0;
 if(!ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(base),header,sizeof(header),&done)||done!=sizeof(header))return 0;
 if(memcmp(header,"BF2HSP01",8)||header[3]!=1||header[8]!=26||header[0x44/4]!=2||header[0x4c/4])return 0;
 return base;
}
static void materialSet(U polygon,U value,const char*phase,U cookie=0){
 const U before=(rows[polygon*5]>>8)&255;
 if((rows[polygon*5]&0xffff00ff)!=materialShape[polygon]||rows[polygon*5+1]!=materialFirst[polygon])materialShapeOK=false;
 rows[polygon*5]=(rows[polygon*5]&0xffff00ff)|(value<<8);
 if((rows[polygon*5]&0xffff00ff)!=materialShape[polygon]||rows[polygon*5+1]!=materialFirst[polygon])materialShapeOK=false;
 if(before!=value){++materialSwitches;materialTransitions.push_back(MaterialTransition{cycles,polygon,before,value,cookie,phase});}
}
static void materialBeforeReady(){
 if(!materialMode)return;
 if(!activeMaterialBase()&&materialFormal){
  materialSet(2,materialPrepared,"inactive_restore");materialSet(1,1,"inactive_restore");materialFormal=false;materialAfterReady=false;++materialResets;
 }
 if(formalMaterialBase()&&!materialFormal){
  materialFormal=true;materialAfterReady=false;++materialActivations;
  if(materialModeName=="nonendpoint_material")materialSet(1,2,"formal_before_ready");
  else materialSet(2,materialTarget,"formal_before_ready");
 }
}
static bool materialTerminal(U which){
 if(!materialMode)return localTerminalMode&&which==1;
 const U goal=(which||materialModeName=="nonendpoint_material")?2u:1u;
 const U material=(rows[goal*5]>>8)&255;return material<4&&(cost[material]&0x80000000u)!=0;
}
static void materialStaleBeforeAdvance(){
 if(materialModeName!="endpoint_material_after_ready"||!materialFormal||materialAfterReady||which_resource!=1)return;
 const auto until=std::chrono::steady_clock::now()+std::chrono::milliseconds(700);
 while(std::chrono::steady_clock::now()<until){
  const U base=formalMaterialBase();if(!base)return;
  for(U slot=0;slot<8;++slot){
   U header[8]{};SIZE_T done=0;
   if(ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(base+0x410000+slot*0x10000),header,sizeof(header),&done)&&done==sizeof(header)&&header[0]==2&&header[2]==addr(current)&&header[1]){
    materialReadyCookie=header[1];materialSet(2,0,"after_matching_ready",header[1]);materialAfterReady=true;++materialStaleFlips;return;
   }
  }
  Sleep(1);
 }
}
static void materialEvidence(const std::string&path){
 if(!materialMode)return;std::ofstream out(path);
 out<<"{\"mode\":\""<<materialModeName<<"\",\"prepared_goal_material\":"<<materialPrepared<<",\"target_goal_material\":"<<materialTarget<<",\"formal_activations\":"<<materialActivations<<",\"material_switches\":"<<materialSwitches<<",\"inactive_resets\":"<<materialResets<<",\"after_ready_flips\":"<<materialStaleFlips<<",\"matching_ready_cookie\":"<<materialReadyCookie<<",\"shape_preserved\":"<<(materialShapeOK?"true":"false")<<",\"material_overrides_schema\":\"[{polygon,before,after}] endpoint-only max2\",\"transitions\":[";
 for(size_t i=0;i<materialTransitions.size();++i){const auto&t=materialTransitions[i];if(i)out<<',';out<<"{\"cycle\":"<<t.cycle<<",\"polygon\":"<<t.polygon<<",\"before\":"<<t.before<<",\"after\":"<<t.after<<",\"cookie\":"<<t.cookie<<",\"phase\":\""<<t.phase<<"\"}";}
 out<<"],\"scope\":\"private actual-x86 phase changes; adoption requires joint packet/proof receipts\"}";
}
static U ownerVtable[128],botVtable[64],botObject[1],releaseHead[4],releaseNodes[2][4],opens[2][16],closedA[2][16],closedB[2][16],costSelector[1],costSelectorVtable[64];
static U preparedEntry=0,preparedStart=0,preparedGoal=0;
static U pollEntry,resetEntry,guardSelf,guardPending,guardUnavailable,guardResult,guardBefore,guardAfter,guardGp[4];
static bool releaseContainer(void*self){return localTerminalMode&&self==engine+4;}
static U releaseNode(){return addr(releaseNodes[which_resource]);}
static U __fastcall fixtureOwner(void*,void*){return current->owner;}
__declspec(naked) static U invokePollGuard(){__asm{
 push ebp
 push ebx
 push esi
 push edi
 mov guardBefore,esp
 mov ebp,13572468h
 mov ebx,24681357h
 mov esi,11223344h
 mov edi,55667788h
 mov ecx,guardSelf
 push guardUnavailable
 push guardPending
 call pollEntry
 mov guardResult,eax
 mov guardAfter,esp
 mov guardGp,ebp
 mov guardGp+4,ebx
 mov guardGp+8,esi
 mov guardGp+12,edi
 pop edi
 pop esi
 pop ebx
 pop ebp
 mov eax,guardResult
 ret
}}
__declspec(naked) static U invokeResetGuard(){__asm{
 push ebp
 push ebx
 push esi
 push edi
 mov guardBefore,esp
 mov ebp,13572468h
 mov ebx,24681357h
 mov esi,11223344h
 mov edi,55667788h
 mov ecx,current
 call resetEntry
 mov guardAfter,esp
 mov guardGp,ebp
 mov guardGp+4,ebx
 mov guardGp+8,esi
 mov guardGp+12,edi
 pop edi
 pop esi
 pop ebx
 pop ebp
 ret
}}
// Preserve the real B43C5/46D20/481EE calls and all three return identities.
// Only the first request's object/allocator preparation is bounded here.
__declspec(naked) static void preparedRequest(){__asm{
 push ebx
 push edi
 mov esi,preparedStart
 mov ebx,preparedGoal
 mov edi,current_manager
 mov eax,offset costobject
 jmp preparedEntry
}}
static U __fastcall selectCost(void*,void*,U){return addr(costobject);}
static void __fastcall assignGoal(U*self,U,U*goal){self[1]=addr(goal);}
__declspec(naked) static void noFrontierInsert(){__asm{ret 4}}
__declspec(align(16)) static unsigned char before_fp[512],after_fp[512];
__declspec(naked) static void capture(){__asm{
 pushfd
 pushad
 mov esi,esp
 mov edi,offset snapshot
 mov ecx,9
 rep movsd
 fxsave after_fp
 mov esp,wrapper_sp
 pop edi
 pop esi
 pop ebx
 pop ebp
 ret
}}
// Explicit bounded vector helpers, not native allocator implementations.
__declspec(naked) static void resize_zero(){__asm{
 mov eax,[ecx+4]
 mov [ecx+8],eax
 ret 8
}}
__declspec(naked) static void copy_row(){__asm{
 push esi
 push edi
 mov edi,ecx
 mov esi,[esp+12]
 mov eax,[esi]
 mov [edi],eax
 mov eax,[esi+4]
 mov [edi+4],eax
 mov eax,[esi+8]
 mov [edi+8],eax
 mov eax,[esi+12]
 mov [edi+12],eax
 mov eax,[esi+16]
 mov [edi+16],eax
 pop edi
 pop esi
 ret 12
}}
static U __fastcall advance(Resource*self,U,double value){
 if(addr(_ReturnAddress())!=expected_pc)++wrong_pc;const U*b=reinterpret_cast<const U*>(&value);if((self!=&resource&&self!=&other_resource)||b[0]||b[1]!=0x402a8000)++wrong_args;
 ++native_calls;if(self->status!=1)return self->status;if(materialTerminal(self==&other_resource?1u:0u)){self->status=3;return 3;}self->status=2;self->result=addr(&native_nodes[2]);return 2;
}
__declspec(naked) static void run(){__asm{
 push ebp
 push ebx
 push esi
 push edi
 mov wrapper_sp,esp
 sub esp,80h
 mov eax,99aabbcch
 mov [esp],eax
 mov eax,stack_token
 mov [esp+14h],eax
 mov eax,11223344h
 mov [esp+0ch],eax
 mov eax,55667788h
 mov [esp+4],eax
 mov eax,offset output
 mov [esp+2ch],eax
 mov eax,offset reservation
 mov [esp+1ch],eax
 mov eax,reg_eax
 mov ecx,reg_ecx
 mov esi,reg_esi
 mov edi,reg_edi
 mov ebp,reg_ebp
 mov ebx,offset engine
 mov edx,2468ace0h
 cmp kind_now,3
 jne no_deadline
 fld deadline
no_deadline:
 jmp entry
}}
struct Code{U off;std::vector<unsigned char>b;explicit Code(U o):off(o){}void bytes(std::initializer_list<unsigned char>x){b.insert(b.end(),x);}void u32(U x){for(U i=0;i<4;++i)b.push_back(static_cast<unsigned char>(x>>(8*i)));}void jump(U t){bytes({0xe9});u32(t-off-static_cast<U>(b.size())-4);}void call(U t){bytes({0xe8});u32(t-off-static_cast<U>(b.size())-4);}void tail(){bytes({0xff,0x25});u32(addr(&capture_ptr));}void put(unsigned char*m){memcpy(m+off,b.data(),b.size());}static U capture_ptr;};U Code::capture_ptr=addr(reinterpret_cast<void*>(&capture));
static void check_fp(){if(memcmp(before_fp,after_fp,5)||memcmp(before_fp+24,after_fp+24,8)||memcmp(before_fp+160,after_fp+160,128))++wrong_fp;U top=(*reinterpret_cast<unsigned short*>(before_fp+2)>>11)&7;for(U i=0;i<8;++i)if((before_fp[4]&(1u<<((top+i)&7)))&&memcmp(before_fp+32+i*16,after_fp+32+i*16,10))++wrong_fp;}
__declspec(noinline) static void invoke(unsigned char*mem,U kind,U precision,U extra,bool bad_owner=false){
 static const U sites[]={0x47e95,0x47eb2,0x4b982,0x4b98d,0x4820f,0x47df3,0x47e24,0xb2ed0,0x4821d};
 reg_eax=addr(current);reg_ecx=addr(current);reg_esi=addr(current);reg_edi=addr(current_list);reg_ebp=addr(primary);
 if(kind==1||kind==2)reg_edi=addr(startnode);
 if(kind==3||kind==4)reg_esi=addr(engine);if(kind==3&&subject_override)reg_ecx=subject_override;
 if(kind==5){reg_esi=(which_resource+1)*4;reg_ecx=current->result;}
 if(kind==8){reg_ecx=addr(nav);reg_eax=2;}
 stack_token=kind<3?addr(localTerminalMode&&which_resource?goalnode2:goalnode):bad_owner?current->owner+1:current->owner;
 kind_now=kind;entry=addr(mem)+sites[kind-1];expected_pc=addr(mem)+0x4b98d;
 unsigned char environment[108];unsigned short cw=static_cast<unsigned short>(0x7f+(precision<<8));
 __asm{
 fnsave environment
 fldcw cw
 cmp extra,0
 je no_extra
 fld sentinel
no_extra:
 fxsave before_fp
 call run
 frstor environment
}
 check_fp();
 if(snapshot[1]!=reg_esi||snapshot[0]!=reg_edi||snapshot[2]!=reg_ebp||snapshot[4]!=addr(engine))++wrong_gp;
 // These windows have explicit stack effects; no C++ caller cleanup is assumed.
 U consumed=kind==5?0:kind==8?16:0;
 if(snapshot[3]+4+consumed!=wrapper_sp-0x80)++wrong_gp;
}
static void select_resource(U which){which_resource=which;current=which?&other_resource:&resource;current_manager=which?manager2:manager;current_list=which?list2:list;}
static void prepare(){*current={};current->manager=addr(current_manager);current->maxdepth=0xffffffff;current->owner=reservation+which_resource*16;current->iteration=0;current->result=0;current_manager[0x24/4]=current_manager[0x20/4];}
static bool terminalPoll(U precision,U extra,bool*pending,bool*unavailable,bool doReset=false){
 guardSelf=addr(nav);guardPending=addr(pending);guardUnavailable=addr(unavailable);
 unsigned char environment[108];unsigned short cw=static_cast<unsigned short>(0x7f+(precision<<8));
 __asm{
 fnsave environment
 fldcw cw
 cmp extra,0
 je no_extra
 fld sentinel
no_extra:
 fxsave before_fp
 cmp doReset,0
 jne reset_case
 call invokePollGuard
 jmp done_case
reset_case:
 call invokeResetGuard
done_case:
 fxsave after_fp
 frstor environment
 }
 check_fp();
 if(guardBefore!=guardAfter||guardGp[0]!=0x13572468||guardGp[1]!=0x24681357||guardGp[2]!=0x11223344||guardGp[3]!=0x55667788)++wrong_gp;
 return (guardResult&255)!=0;
}
static void native_code(unsigned char*mem){
 std::ifstream f("G:/Battlefield2/BF2AIDLLModifier/research/ai-heavy-compute-20261021/NATIVE_PATH_OUTPUT_CONTRACT_excerpt.txt");if(!f)throw std::runtime_error("native excerpt missing");std::string line;U loaded=0;
 while(std::getline(f,line)){std::istringstream in(line);std::string a,b;if(!(in>>a>>b)||a.size()!=6||a.find_first_not_of("0123456789abcdefABCDEF")!=std::string::npos)continue;U rva=static_cast<U>(std::stoul(a,nullptr,16));if(!((rva>=0xd9740&&rva<0xd9847)||(rva>=0xd96b0&&rva<0xd9733)))continue;for(size_t i=0;i<b.size();i+=2)mem[rva+i/2]=static_cast<unsigned char>(std::stoul(b.substr(i,2),nullptr,16));loaded+=static_cast<U>(b.size()/2);}
 if(loaded!=0x107+0x83)throw std::runtime_error("native byte range incomplete");
 for(auto p:{std::pair<U,U>{0x48090,addr(reinterpret_cast<void*>(&resize_zero))},{0x466f0,addr(reinterpret_cast<void*>(&copy_row))}}){Code c(p.first);c.bytes({0xb8});c.u32(p.second);c.bytes({0xff,0xe0});c.put(mem);}
 // Exhaustion helpers must remain unreachable with our preallocated vectors.
 Code fail(0x47530);fail.bytes({0xcc,0xc3});fail.put(mem);Code fail2(0xd9640);fail2.bytes({0xcc,0xc3});fail2.put(mem);
}
static int fixtureMain(int argc,char**argv){
 if(argc<3)return 2;double seconds=std::stod(argv[2]);std::string mode=argc>3?argv[3]:"normal";
 unsigned char*mem=nullptr;while(!(mem=jointImage.load()))Sleep(1);module=addr(mem);
 materialMode=isMaterialMode(mode);materialModeName=mode;materialPrepared=mode=="endpoint_material_block"||mode=="nonendpoint_material"?1u:0u;materialTarget=mode=="endpoint_material_block"?0u:1u;
 localTerminalMode=mode=="normal"||mode=="local_terminal"||mode=="async_local"||mode=="async_blocked"||materialMode;std::vector<unsigned char> originalRelease,originalReady;
 if(localTerminalMode){originalRelease.assign(mem+0x47de0,mem+0x47e6e);originalReady.assign(mem+0x47e70,mem+0x47ed7);}
 engine[0]=0x77777777;engine[1]=addr(vec);engine[2]=addr(vec+3);engine[3]=addr(vec+3);engine[8]=123;primary[0x34/4]=addr(engine);list[0]=0x10203040;list[2]=1;
 const U sites[]={0x47e95,0x47eb2,0x4b982,0x4b98d,0x4820f,0x47df3,0x47e24,0xb2ed0,0x4821d};
 const std::vector<std::vector<unsigned char>>original={{0x8b,0x4f,0x10,0x8b,0x44,0x24,0x14},{0xc7,6,1,0,0,0},{0x83,0xec,8,0xdd,0x1c,0x24},{0x8b,7,0x8b,0x4e,0x20},{0x51,0x8b,0x4c,0x24,0x30},{0x8b,0x50,0x1c,0x3b,0x54,0x24,0x14},{0xc7,6,0,0,0,0},{0x51,0x53,0x55,0x56,0x8b,0xf1},{0x8b,0x55,0x34,0x8b,0x42,4}};
 for(U i=0;i<9;++i){Code c(sites[i]);c.b=original[i];if(i==2)c.call(0x4b4e0);else if(i==4){c.bytes({0x51,0x8b,0x48,0x20});c.call(0xd9740);c.put(mem);continue;}else if(i==5){c.bytes({0x75,0x0d});c.jump(0x47e24);c.bytes({0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90});}else if(i==8){c.bytes({0x03,0xc6,0x8b,0,0x8b,0});}c.tail();c.put(mem);}
 Code callee(0x4b4e0);callee.bytes({0x83,0xec,0x0c,0x57,0x8b,0xf9,0x5f,0x83,0xc4,0x0c,0xb8});callee.u32(addr(reinterpret_cast<void*>(&advance)));callee.bytes({0xff,0xe0});callee.put(mem);
 native_code(mem);
 if(localTerminalMode){
  memcpy(mem+0x47de0,originalRelease.data(),originalRelease.size());memcpy(mem+0x47e70,originalReady.data(),originalReady.size());
  for(auto helper:{std::pair<U,U>{0x4814c,addr(&preparedRequest)},{0xd8e90,addr(&assignGoal)},{0x46770,addr(&noFrontierInsert)}}){Code c(helper.first);c.bytes({0xb8});c.u32(helper.second);c.bytes({0xff,0xe0});c.put(mem);}
  preparedEntry=module+0x481e1;
 }
 tree[0x68/4]=2;tree[0x80/4]=addr(rows);tree[0x90/4]=addr(neighbors);rows[0]=0x12340205;rows[1]=0;rows[5]=0xabcd0302;rows[6]=5;
 manager[0]=addr(tree);manager[1]=addr(goalnode);manager[0x20/4]=addr(scratch);manager[0x24/4]=addr(scratch);manager[0x28/4]=addr(scratch+256);manager[0x38/4]=addr(costobject);
 if(mode=="pending"||mode.find("sets")==0){make_sets();manager[0x2c/4]=addr(alt_object);manager[0x30/4]=addr(region_object);}
 memcpy(manager2,manager,sizeof(manager));manager2[0x20/4]=addr(scratch2);manager2[0x24/4]=addr(scratch2);manager2[0x28/4]=addr(scratch2+256);memcpy(list2,list,sizeof(list));list2[2]=2;
 cost[2]=0x3f400000;cost[3]=0x3fc00000;if(mode=="negative_start"){rows[0]=(rows[0]&0xffff00ff)|0x200;rows[5]=(rows[5]&0xffff00ff)|0x100;cost[2]=0xbf800000;cost[1]=0x3f800000;}for(U i=0;i<4;++i)costvec[i]=addr(cost+i);costobject[1]=addr(costvec);costobject[2]=addr(costvec+4);costobject[3]=addr(costvec+4);
 for(U i=0;i<3000;++i)check_words[i]=0xa5000000+i;
 const U counts[6]={1,2,2,7,7,7},pointers[6]={addr(mapnodes),addr(rows),addr(nodepolys),addr(vertices),addr(indices),addr(neighbors)};for(U i=0;i<6;++i){tree[0x64/4+i]=counts[i];tree[0x7c/4+i]=pointers[i];}neighbors[0]=mode=="async_blocked"?0xffffffffu:1u;for(U i=1;i<7;++i)neighbors[i]=0xffffffff;rows[3]=rows[8]=0x3f800000;
 startnode[4]=0;startnode[8]=0x3f800000;startnode[9]=0x40000000;startnode[10]=0x40400000;goalnode[4]=1;goalnode[8]=0x40800000;goalnode[9]=0x40a00000;goalnode[10]=0x40c00000;
 for(U i=0;i<3;++i){native_nodes[i]={};native_nodes[i].parent=i?&native_nodes[i-1]:nullptr;native_nodes[i].previous=native_nodes[i].parent;native_nodes[i].polygon=i?1:0;native_nodes[i].f=0x3fc00000;native_nodes[i].xyz[0]=0x3f800000+i;native_nodes[i].xyz[1]=0x40000000+i;native_nodes[i].xyz[2]=0x40400000+i;}
 if(mode=="alternate"){
  // Three overlapping square polygons: the owned graph's only useful chain is 0->1->2.
  tree[0x68/4]=3;tree[0x74/4]=12;tree[0x78/4]=12;
  for(U i=0;i<3;++i){rows[i*5]=0x00000104;rows[i*5+1]=i*4;rows[i*5+2]=0;rows[i*5+3]=0x3f800000;rows[i*5+4]=0;for(U j=0;j<4;++j){indices[i*4+j]=j;neighbors[i*4+j]=0xffffffff;}}
  neighbors[0]=mode=="async_blocked"?0xffffffffu:1u;neighbors[4]=2;goalnode[4]=2;cost[1]=0x3f800000;
  make_sets();tree_word(alt_nodes[0],0,addr(alt_head));tree_word(alt_nodes[0],4,addr(alt_head));tree_word(alt_nodes[0],8,addr(alt_head));tree_word(alt_nodes[0],12,1);tree_word(alt_head,0,addr(alt_nodes[0]));tree_word(alt_head,4,addr(alt_nodes[0]));tree_word(alt_head,8,addr(alt_nodes[0]));alt_object[2]=1;
  tree_word(region_nodes[0],0,addr(region_head));tree_word(region_nodes[0],4,addr(region_head));tree_word(region_nodes[0],8,addr(region_head));tree_word(region_nodes[0],12,0);tree_word(region_head,0,addr(region_nodes[0]));tree_word(region_head,4,addr(region_nodes[0]));tree_word(region_head,8,addr(region_nodes[0]));region_object[2]=1;
  manager[0x2c/4]=manager2[0x2c/4]=addr(alt_object);manager[0x30/4]=manager2[0x30/4]=addr(region_object);
 }
 if(localTerminalMode){
  // Two concurrent requests share one owned graph: 0->1 succeeds; 0->2 has
  // finite negative goal cost. The goal-node pointers remain distinct/stable.
  tree[0x68/4]=3;tree[0x74/4]=12;tree[0x78/4]=12;
  for(U i=0;i<3;++i){rows[i*5]=(i==2?0u:0x100u)|4u;rows[i*5+1]=i*4;rows[i*5+2]=0;rows[i*5+3]=0x3f800000;rows[i*5+4]=0;for(U j=0;j<4;++j){indices[i*4+j]=j;neighbors[i*4+j]=0xffffffff;}}
  neighbors[0]=mode=="async_blocked"?0xffffffffu:1u;neighbors[4]=2;cost[0]=0xbf800000;cost[1]=0x3f800000;
  memcpy(goalnode2,goalnode,sizeof(goalnode));goalnode2[4]=2;manager2[1]=addr(goalnode2);
  ownerVtable[0x20/4]=module+0x46c70;ownerVtable[0x98/4]=module+0x48380;ownerVtable[0x11c/4]=module+0x48120;primary[0]=addr(ownerVtable);
  costSelectorVtable[0xb0/4]=addr(&selectCost);costSelector[0]=addr(costSelectorVtable);*reinterpret_cast<U*>(mem+0x160e80)=addr(costSelector);
  botVtable[0xe4/4]=addr(&fixtureOwner);botObject[0]=addr(botVtable);pollEntry=module+0xb4150;resetEntry=module+0x44e60;
  releaseHead[0]=releaseHead[1]=releaseHead[2]=addr(releaseHead);engine[0x14/4]=addr(releaseHead);
  for(U i=0;i<2;++i){releaseNodes[i][0]=releaseNodes[i][1]=addr(releaseHead);}
 }
 if(materialMode){
  rows[10]=(rows[10]&0xffff00ff)|(materialPrepared<<8);
  if(mode=="nonendpoint_material")goalnode[4]=2;
  for(U i=0;i<3;++i){materialShape[i]=rows[i*5]&0xffff00ff;materialFirst[i]=rows[i*5+1];}
 }
 output.begin=output_rows;output.end=output_rows;output.cap=output_rows+256;FlushInstructionCache(GetCurrentProcess(),mem,0x100000);
 FILETIME a,b,c,d;GetProcessTimes(GetCurrentProcess(),&a,&b,&c,&d);uint64_t ticks=(uint64_t(a.dwHighDateTime)<<32)|a.dwLowDateTime;
 std::ostringstream metadata;metadata<<"{\"polygon_count\":"<<(mode=="alternate"||localTerminalMode?3:2)<<",\"check_words\":"<<addr(check_words)<<",\"check_count\":3000,\"pid\":"<<GetCurrentProcessId()<<",\"creation_ticks\":"<<ticks<<",\"module_base\":"<<module<<",\"resource\":"<<addr(&resource)<<",\"engine\":"<<addr(engine)<<",\"primary\":"<<addr(primary)<<",\"list\":"<<addr(list)<<",\"manager\":"<<addr(manager)<<",\"tree\":"<<addr(tree)<<",\"rows\":"<<addr(rows)<<",\"neighbors\":"<<addr(neighbors)<<",\"costobject\":"<<addr(costobject)<<",\"costbegin\":"<<addr(costvec)<<",\"costend\":"<<addr(costvec+4)<<",\"cost2\":"<<addr(cost+2)<<",\"cost3\":"<<addr(cost+3)<<",\"owner\":"<<reservation<<",\"output\":"<<addr(&output)<<",\"native_tail\":"<<addr(&native_nodes[2])<<",\"other_resource\":"<<addr(&other_resource)<<",\"resource2\":"<<addr(&other_resource)<<",\"manager2\":"<<addr(manager2)<<",\"owner2\":"<<(reservation+16)<<",\"list2\":"<<addr(list2)<<"}"<<std::endl;fixtureReady(true,metadata.str());
 auto started=std::chrono::steady_clock::now();while(std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count()<seconds){
  U p=argc>4?static_cast<U>(std::stoul(argv[4])):cycles%3==0?0:cycles%3==1?2:3;U extra=argc>5?static_cast<U>(std::stoul(argv[5])):cycles&1;
  // Both requests are ready before either is advanced, consumed, or retired.
  if(mode=="sets_rebuild"||mode=="sets_replace")make_sets();
  for(U which:{0u,1u}){
   select_resource(which);prepare();
   materialBeforeReady();
   if(localTerminalMode){
    current_manager[1]=addr(which?goalnode2:goalnode);current->other[1]=addr(opens[which]);current->other[2]=addr(closedA[which]);current->other[7]=addr(closedB[which]);if(which)current->result=addr(&native_nodes[2]);
    memset(nav,0,sizeof(nav));nav[0]=addr(botObject);nav[0x3c/4]=addr(primary);nav[0x4c/4]=which+1;nav[0x164/4]=0;nav[0x168/4]=which?2:1;
    memcpy(nav+0x14c/4,startnode+8,12);memcpy(nav+0x158/4,(which?goalnode2:goalnode)+8,12);
    preparedStart=addr(startnode);preparedGoal=addr(which?goalnode2:goalnode);bool pending=false,unavailable=false;
    if(!terminalPoll(p,extra,&pending,&unavailable)||!pending||unavailable||current->status!=1)++wrong_state;
   }else{invoke(mem,1,p,extra);invoke(mem,2,p,extra);}
  }
  if(mode.find("pending")==0||mode=="raw2"||mode=="raw3")for(U which:{0u,1u}){select_resource(which);current->iteration=17;if(mode=="pending_maxiter")current->maxiter=100;if(mode=="pending_maxdepth")current->maxdepth=100;U*slots=reinterpret_cast<U*>(current_manager[0x20/4]);slots[0]=addr(&native_nodes[0]);slots[1]=addr(&native_nodes[1]);current_manager[0x24/4]=addr(slots+2);if(mode=="raw2"){current->status=2;current->result=addr(&native_nodes[2]);}if(mode=="raw3")current->status=3;}
  if(mode=="sets_rebuild"||mode=="sets_replace"){Sleep(45);memcpy(alt_nodes_copy,alt_nodes,sizeof(alt_nodes));for(U i=0;i<3;++i){tree_word(alt_nodes_copy[i],0,addr(alt_head));tree_word(alt_nodes_copy[i],4,addr(alt_nodes_copy[1]));tree_word(alt_nodes_copy[i],8,addr(alt_head));}tree_word(alt_nodes_copy[1],0,addr(alt_nodes_copy[0]));tree_word(alt_nodes_copy[1],4,addr(alt_head));tree_word(alt_nodes_copy[1],8,addr(alt_nodes_copy[2]));if(mode=="sets_replace")tree_word(alt_nodes_copy[1],12,10);tree_word(alt_head,4,addr(alt_nodes_copy[1]));Sleep(45);}
  // Deliberately complete and release the second request before the first.
  for(U which:{1u,0u}){
   select_resource(which);
   if(mode=="cancel"){invoke(mem,6,p,extra);++canceled_cycles;continue;}
   Node savedNodes[3];memcpy(savedNodes,native_nodes,sizeof(savedNodes));U savedContainers[48];memcpy(savedContainers,opens[which],sizeof(opens[which]));memcpy(savedContainers+16,closedA[which],sizeof(closedA[which]));memcpy(savedContainers+32,closedB[which],sizeof(closedB[which]));
   // The two artificial resources share one navigation buffer. Restore the
   // current resource's saved slot before exercising its real pending poll.
   if(localTerminalMode){
    memset(nav,0,sizeof(nav));nav[0]=addr(botObject);nav[0x3c/4]=addr(primary);nav[0x4c/4]=which+1;
    nav[0x164/4]=0;nav[0x168/4]=which?2:1;
    memcpy(nav+0x14c/4,startnode+8,12);memcpy(nav+0x158/4,(which?goalnode2:goalnode)+8,12);
   }
   materialStaleBeforeAdvance();const bool terminalExpected=materialTerminal(which);
   U before=native_calls;const U initialResult=current->result,initialScratchEnd=current_manager[0x24/4];invoke(mem,3,p,extra);
   const auto pendingUntil=std::chrono::steady_clock::now()+std::chrono::seconds(3);
   while(current->status==1&&std::chrono::steady_clock::now()<pendingUntil){
    ++pendingSteps;
    if(current->iteration||current->result!=initialResult||current_manager[0x24/4]!=initialScratchEnd)++wrong_state;
    if(localTerminalMode){bool pending=false,unavailable=false;
     if(!terminalPoll(p,extra,&pending,&unavailable)||!pending||unavailable||current->status!=1||nav[0x4c/4]!=which+1)++wrong_state;
     else ++pendingPollsVerified;
    }
    Sleep(1);invoke(mem,3,p,extra);
   }
   if(current->status==1)throw std::runtime_error("private pending fixture exceeded its finite test window");
   bool selected=native_calls==before;
   if(localTerminalMode){const U pi=p==0?0:p==2?1:2;fpConfigurations|=1u<<(pi*2+extra);}
   if(localTerminalMode&&terminalExpected){
    if(current->status!=3||current->iteration||current->result!=initialResult||current_manager[0x24/4]!=initialScratchEnd)++wrong_state;
    output.end=output.begin+1;output.begin[0].polygon=0xdeadbeef;output.cost=0xaabbccdd;
    memset(nav,0,sizeof(nav));nav[0]=addr(botObject);nav[0x3c/4]=addr(primary);nav[0x4c/4]=which+1;
    bool pending=false,unavailable=false;
    if(terminalPoll(p,extra,&pending,&unavailable)||pending||unavailable||nav[0x38/4]!=3||nav[0x4c/4]!=0xffffffff)++wrong_state;
    if(current->status||current->owner!=0xffffffff||current->result!=initialResult||output.end!=output.begin+1||output.begin[0].polygon!=0xdeadbeef||output.cost!=0xaabbccdd||current_manager[0x24/4]!=initialScratchEnd)++wrong_state;
    if(memcmp(savedNodes,native_nodes,sizeof(savedNodes))||memcmp(savedContainers,opens[which],sizeof(opens[which]))||memcmp(savedContainers+16,closedA[which],sizeof(closedA[which]))||memcmp(savedContainers+32,closedB[which],sizeof(closedB[which])))++wrong_state;
    ++terminalConsumed;if(selected)++terminalAdopted;else ++terminalNative;if(cycles)++terminalReused;
    terminalPoll(p,extra,&pending,&unavailable,true);++terminalResets;
    if(current->status||current->iteration||current->result!=initialResult||current_manager[1]!=0)++wrong_state;
    if(memcmp(savedNodes,native_nodes,sizeof(savedNodes)))++wrong_state;
    continue;
   }
   if(selected){if(mode=="pending"&&current->iteration!=17)++wrong_state;++adopted_cycles;if(which)++adoptions2;else ++adoptions1;}
   if(mode=="raw3"){if(selected||current->status!=3)++wrong_state;invoke(mem,6,p,extra);continue;}
   if(current->status!=2||!current->result)++wrong_state;
   output.end=output.begin;output.cost=0;invoke(mem,5,p,extra);++consumes;
   if(selected){adopted_rows.assign(output.begin,output.end);adopted_cost=output.cost;adoption_log.push_back(Adoption{which,output.cost,std::vector<Row>(output.begin,output.end)});}
   U count=static_cast<U>(output.end-output.begin);if(!count||count>201)++wrong_state;
   if(mode=="held_adopted"&&selected&&adopted_cycles==1)Sleep(12500);
   if(mode=="mismatch"){U saved=current->result;invoke(mem,6,p,extra,true);if(current->result!=saved||snapshot[8]&0x40)++wrong_state;Sleep(100);}
   if(localTerminalMode){using Release=void(__thiscall*)(void*,U*,U);U slot=which+1;reinterpret_cast<Release>(mem+0x48380)(primary,&slot,current->owner);if(slot!=0xffffffff||current->status||current->owner!=0xffffffff)++wrong_state;using Reset=void(__thiscall*)(void*);reinterpret_cast<Reset>(mem+0x44e60)(current);}
   else{invoke(mem,6,p,extra);if(!(snapshot[8]&0x40))++wrong_state;}
  }
  ++reverse_pairs;++cycles;Sleep(5);
 }
 materialEvidence(std::string(argv[1])+".material.json");
 std::ofstream out(argv[1]);out<<"{\"fixture_case\":\""<<mode<<"\",\"pending_steps\":"<<pendingSteps<<",\"pending_polls_verified\":"<<pendingPollsVerified<<",\"terminal_adopted\":"<<terminalAdopted<<",\"terminal_consumed\":"<<terminalConsumed<<",\"terminal_native\":"<<terminalNative<<",\"terminal_reuses\":"<<terminalReused<<",\"terminal_resets\":"<<terminalResets<<",\"terminal_no_output\":true,\"terminal_result_preserved\":true,\"original_B4150_raw3\":true,\"original_46C70_raw3\":true,\"original_47DE0_release\":true,\"original_44E60_reset\":true,\"full_B2ED0_tested\":false,\"bounded_container_helpers\":true,\"fp_config_mask\":"<<fpConfigurations<<",\"cycles\":"<<cycles<<",\"native_calls\":"<<native_calls<<",\"other_calls\":"<<other_calls<<",\"adopted_cycles\":"<<adopted_cycles<<",\"adoptions1\":"<<adoptions1<<",\"adoptions2\":"<<adoptions2<<",\"reverse_pairs\":"<<reverse_pairs<<",\"consumes\":"<<consumes<<",\"canceled\":"<<canceled_cycles<<",\"wrong_gp\":"<<wrong_gp<<",\"wrong_fp\":"<<wrong_fp<<",\"wrong_pc\":"<<wrong_pc<<",\"wrong_args\":"<<wrong_args<<",\"wrong_state\":"<<wrong_state<<",\"last_cost\":"<<output.cost<<",\"last_rows\":[";for(Row*r=output.begin;r<output.end;++r){if(r!=output.begin)out<<",";out<<"["<<r->polygon<<","<<r->previous<<","<<r->xyz[0]<<","<<r->xyz[1]<<","<<r->xyz[2]<<"]";}out<<"],\"adopted_cost\":"<<adopted_cost<<",\"adopted_rows\":[";for(const Row&r:adopted_rows){if(&r!=adopted_rows.data())out<<",";out<<"["<<r.polygon<<","<<r.previous<<","<<r.xyz[0]<<","<<r.xyz[1]<<","<<r.xyz[2]<<"]";}out<<"],\"adoption_log\":[";for(size_t i=0;i<adoption_log.size();++i){if(i)out<<",";const Adoption&evidence=adoption_log[i];out<<"{\"resource_index\":"<<evidence.resource_index<<",\"cost\":"<<evidence.cost<<",\"rows\":[";for(size_t j=0;j<evidence.rows.size();++j){if(j)out<<",";const Row&r=evidence.rows[j];out<<"["<<r.polygon<<","<<r.previous<<","<<r.xyz[0]<<","<<r.xyz[1]<<","<<r.xyz[2]<<"]";}out<<"]}";}out<<"]}\n";
 return(wrong_gp||wrong_fp||wrong_pc||wrong_args||wrong_state)?4:0;
}


}
namespace cluster {
using U=uint32_t;
static U address(const void*p){return reinterpret_cast<U>(p);}
static void require(bool v,const char*s){if(!v)throw std::runtime_error(s);}
struct Node{U link0,link4;Node*parent;U costA,costB;uint16_t cluster,portal;U depth;};
static_assert(sizeof(Node)==0x1c,"cluster node");
struct Resource{U raw,p4,maxiter,maxdepth,iteration,p14,p18,owner,manager,p24,open,closed,p30,p34,p38,p3c,other,result;};
static_assert(sizeof(Resource)==0x48,"resource");
struct Output{U opaque[5];U*begin,*end,*cap;};
static_assert(offsetof(Output,begin)==0x14,"output begin");
static Resource resources[2];static Resource*resourceVector[2]={resources,resources+1};
static U managers[2][32],engines[2][24],opens[2][16],closedA[2][16],closedB[2][16],maps[2][16];
static U scratch[2][128],outRows[2][128],listHead[2][4],listNode[2][4],reservation[2]={0,1};
static U grownRows[2][128],growthCalls=0,relocations=0,prefixCount=1;static std::string vectorMode="normal";
static Output outputs[2];static Node nodes[2][3],nativeGoals[2];
static Node starts[2],goals[2];static U graph[12],tree[40],polygons[15],clusterPolygons[3]={0,1,2};
static unsigned char clusters[48],portals[80];static float weights[1]={1.f};
static Resource*currentResource;static U currentEngine,currentInflight,advanceEntry,savedStack;
static U inflightNodes[2][4],nativeCalls=0,adopted=0,adoptions[2]={0,0};static const double deadline=13.25;
static U currentIndex=0;
static U primary[48],ownerVtable[64],botObject[1],botVtable[64],navigation[96];
static U requestCallEntry,currentStart,currentGoal,currentSlot;
static U pendingPolls=0,cancelledPending=0;static std::string fixtureCase="normal";
static U terminalAdopted=0,terminalConsumed=0,terminalReused=0,terminalNative=0,cleanupCalls=0,cutAdopted=0,cutConsumed=0,cutNative=0,cutReopens=0;
static U wrongGp=0,pollEntry,guardSelf,guardPending,guardUnavailable,guardResult,guardBefore,guardAfter,guardGp[4];
// Preserve the native B33E0 body and its 48230/47F90 calls. The final B2ED0
// navigation cleanup is a bounded fixture substitute: no local reservation.
static void __fastcall boundedNavigationCleanup(U*self,U){
 require(self==navigation&&self[0x4c/4]==0xffffffff,"bounded cleanup has no local reservation");++cleanupCalls;
}
__declspec(naked) static void cleanupAfterPrologue(){__asm{
 pop esi
 pop ebp
 pop ebx
 pop ecx
 jmp boundedNavigationCleanup
}}
__declspec(naked) static U invokePollGuard(){__asm{
 push ebp
 push ebx
 push esi
 push edi
 mov guardBefore,esp
 mov ebp,13572468h
 mov ebx,24681357h
 mov esi,11223344h
 mov edi,55667788h
 mov ecx,guardSelf
 push guardUnavailable
 push guardPending
 call pollEntry
 mov guardResult,eax
 mov guardAfter,esp
 mov guardGp,ebp
 mov guardGp+4,ebx
 mov guardGp+8,esi
 mov guardGp+12,edi
 pop edi
 pop esi
 pop ebx
 pop ebp
 mov eax,guardResult
 ret
}}
static bool guardedPoll(U*self,bool*pending,bool*unavailable){
 guardSelf=address(self);guardPending=address(pending);guardUnavailable=address(unavailable);U result=invokePollGuard();
 if(guardBefore!=guardAfter||guardGp[0]!=0x13572468||guardGp[1]!=0x24681357||guardGp[2]!=0x11223344||guardGp[3]!=0x55667788)++wrongGp;
 return (result&255)!=0;
}
static U __fastcall fixtureOwner(void*,void*){return resources[currentIndex].owner;}
// B33E0 -> actual 48230 dispatch; only its first-request preparation is a
// bounded substitute. Preserve the real 48347 call/4834C and B3457 returns.
__declspec(naked) static void preparedRequest(){__asm{
 push ebx
 push ebp
 mov ecx,currentEngine
 push currentGoal
 push currentStart
 push currentSlot
 jmp requestCallEntry
}}
__declspec(align(16)) static unsigned char fpBefore[512],fpAfter[512];
static U wrongFp=0,fpConfigurations=0;static const double sentinel=3.25;
static void beginFp(U precision,U extra,unsigned char*saved){
 unsigned short cw=static_cast<unsigned short>(0x7f+(precision<<8));
 __asm{
  mov edx,saved
  fnsave [edx]
  fldcw cw
  cmp extra,0
  je no_sentinel
  fld sentinel
 no_sentinel:
  fxsave fpBefore
 }
}
static void endFp(unsigned char*saved){
 __asm{
  fxsave fpAfter
  mov edx,saved
  frstor [edx]
 }
 if(memcmp(fpBefore,fpAfter,2)||fpBefore[4]!=fpAfter[4]||
    ((*reinterpret_cast<unsigned short*>(fpBefore+2)^*reinterpret_cast<unsigned short*>(fpAfter+2))&0x3800)||
    memcmp(fpBefore+24,fpAfter+24,8))++wrongFp;
 U top=(*reinterpret_cast<unsigned short*>(fpBefore+2)>>11)&7;
 for(U i=0;i<8;++i)if((fpBefore[4]&(1u<<((top+i)&7)))&&memcmp(fpBefore+32+i*16,fpAfter+32+i*16,10))++wrongFp;
}
// Explicit bounded fixture helpers, not the game's allocator implementations.
__declspec(naked) static void resizeZero(){__asm{
 mov eax,[ecx+4]
 mov [ecx+8],eax
 ret 8
}}
__declspec(naked) static void copyDword(){__asm{
 mov eax,[esp+4]
 mov eax,[eax]
 mov [ecx],eax
 ret 12
}}
__declspec(naked) static void returnOne(){__asm{ret 4}}
__declspec(naked) static void noErase(){__asm{ret 4}}
static void __fastcall insertOutput(U*self,U,U position,U count,const U*value){
 U*begin=reinterpret_cast<U*>(self[1]);U*end=reinterpret_cast<U*>(self[2]);
 U size=begin?static_cast<U>(end-begin):0;
 require(count==1 && position==address(end) && size<127,"bounded output growth request");
 U*next=grownRows[currentIndex];if(size)memmove(next,begin,size*4);
 next[size]=*value;self[1]=address(next);self[2]=address(next+size+1);self[3]=address(next+128);
 ++growthCalls;if(next!=begin)++relocations;
}
static U __fastcall listInsert(void*self,void*,U,U,U){if(local::releaseContainer(self))return local::releaseNode();return address(listNode[currentIndex]);}
__declspec(naked) static void noOpen(){__asm{ret 4}}
static U __fastcall nativeAdvance(Resource*self,U,double){
 ++nativeCalls;
 if((fixtureCase=="goal_terminal"||fixtureCase=="cut_terminal"||fixtureCase=="cut_reopen")&&(!clusters[goals[currentIndex].cluster*16+14]||((fixtureCase=="cut_terminal"||fixtureCase=="cut_reopen")&&!clusters[16+14]))){self->raw=3;return 3;}
 self->result=address(&nodes[currentIndex][2]);self->raw=2;return 2;
}
__declspec(naked) static void advanceCapture(){__asm{
 mov esp,savedStack
 pop edi
 pop esi
 pop ebx
 pop ebp
 ret
}}
__declspec(naked) static void runAdvance(){__asm{
 push ebp
 push ebx
 push esi
 push edi
 mov savedStack,esp
 sub esp,40h
 mov ecx,currentResource
 mov esi,currentEngine
 mov edi,currentInflight
 fld deadline
 jmp advanceEntry
}}
static void jump(unsigned char*m,U rva,void*target){m[rva]=0xb8;U p=address(target);memcpy(m+rva+1,&p,4);m[rva+5]=0xff;m[rva+6]=0xe0;}
static unsigned char* image(){
 std::ifstream f("G:/Battlefield2/BF2AIDLLModifier/source/candidates/ai-aidll-bridge-20261024/output/AIDLL.dll",std::ios::binary);
 require(bool(f),"frozen image missing");std::vector<unsigned char>b((std::istreambuf_iterator<char>(f)),{});
 auto*d=reinterpret_cast<IMAGE_DOS_HEADER*>(b.data());auto*n=reinterpret_cast<IMAGE_NT_HEADERS32*>(b.data()+d->e_lfanew);
 require(n->FileHeader.Machine==IMAGE_FILE_MACHINE_I386,"x86 image required");
 auto*m=static_cast<unsigned char*>(VirtualAlloc(nullptr,n->OptionalHeader.SizeOfImage,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE));require(m!=nullptr,"fixture map");
 memset(m,0xcc,n->OptionalHeader.SizeOfImage);
 memcpy(m,b.data(),n->OptionalHeader.SizeOfHeaders);
 auto*s=IMAGE_FIRST_SECTION(n);for(U i=0;i<n->FileHeader.NumberOfSections;++i)memcpy(m+s[i].VirtualAddress,b.data()+s[i].PointerToRawData,s[i].SizeOfRawData);
 const U delta=address(m)-n->OptionalHeader.ImageBase;
 const auto reloc=n->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];
 if(delta){
  require(reloc.VirtualAddress&&reloc.Size,"fixture relocation directory required");
  U cursor=0;
  while(cursor<reloc.Size){
   auto*r=reinterpret_cast<IMAGE_BASE_RELOCATION*>(m+reloc.VirtualAddress+cursor);
   require(r->SizeOfBlock>=8&&r->SizeOfBlock<=reloc.Size-cursor,"fixture relocation bounds");
   auto* entries=reinterpret_cast<WORD*>(r+1);
   for(U i=0;i<(r->SizeOfBlock-8)/2;++i){
    const U kind=entries[i]>>12;
    if(kind==IMAGE_REL_BASED_HIGHLOW)*reinterpret_cast<U*>(m+r->VirtualAddress+(entries[i]&4095))+=delta;
    else require(kind==IMAGE_REL_BASED_ABSOLUTE,"unsupported fixture relocation");
   }
   cursor+=r->SizeOfBlock;
  }
 }
 require(m[0x10c190]==0xc3,"release no-op identity");
 jump(m,0x48090,reinterpret_cast<void*>(&resizeZero));jump(m,0x44f80,reinterpret_cast<void*>(&copyDword));
 jump(m,0x44d40,reinterpret_cast<void*>(&listInsert));jump(m,0xef3e0,reinterpret_cast<void*>(&returnOne));jump(m,0x46660,reinterpret_cast<void*>(&noErase));
 jump(m,0x467d0,reinterpret_cast<void*>(&noOpen));jump(m,0x4b6e0,reinterpret_cast<void*>(&nativeAdvance));
 // Real scheduler pre/post bytes; stop before unrelated scheduler list handling.
 jump(m,0x4baa2,reinterpret_cast<void*>(&advanceCapture));
 // Scratch stays preallocated; output growth uses an explicit bounded substitute.
 m[0x47530]=0xcc;jump(m,0x47bb0,reinterpret_cast<void*>(&insertOutput));
 FlushInstructionCache(GetCurrentProcess(),m,n->OptionalHeader.SizeOfImage);jointImage.store(m);return m;
}
static void prepare(U i){
 currentIndex=i;auto&r=resources[i];r={};r.owner=0x12345000+i;r.manager=address(managers[i]);r.raw=1;r.maxdepth=0xffffffff;
 r.open=address(opens[i]);r.closed=address(closedA[i]);r.other=address(closedB[i]);
 memset(managers[i],0,sizeof(managers[i]));memset(maps[i],0,sizeof(maps[i]));
 // Empty map cursor and sentinel are the same {page,entry} pair.
 maps[i][0]=maps[i][3]=address(maps[i]+12);maps[i][1]=maps[i][4]=address(maps[i]+12);maps[i][2]=maps[i][5]=0;
 managers[i][0x34/4]=address(maps[i]);managers[i][0x20/4]=address(nativeGoals+i);
 managers[i][0]=address(tree);managers[i][1]=address(graph);managers[i][0x48/4]=0;
 float xyz[6]={0,0,0,3,0,0};memcpy(managers[i]+2,xyz,sizeof(xyz));
 managers[i][0x3c/4]=address(scratch[i]);managers[i][0x40/4]=address(scratch[i]);managers[i][0x44/4]=address(scratch[i]+128);
 engines[i][1]=address(resourceVector);engines[i][0x14/4]=address(listHead[i]);listHead[i][1]=address(listHead[i]);listNode[i][1]=address(listHead[i]);
 for(U j=0;j<3;++j){nodes[i][j]={};auto&node=nodes[i][j];node.parent=j?&nodes[i][j-1]:nullptr;node.cluster=static_cast<uint16_t>(j);node.portal=static_cast<uint16_t>(j?0:0xffff);node.costA=0x7fc00000;node.costB=0xff800000;node.depth=j;}
 outputs[i]={};outputs[i].opaque[0]=0xaabbccdd;outputs[i].begin=outRows[i];outputs[i].end=outRows[i]+1;outputs[i].cap=outRows[i]+128;outRows[i][0]=0xdeadbeef;
 if(vectorMode=="grow")outputs[i].cap=outputs[i].end;
 if(vectorMode=="empty")outputs[i].begin=outputs[i].end=outputs[i].cap=nullptr;
 r.result=address(&nodes[i][2]);r.raw=2;reservation[i]=i;
 inflightNodes[i][2]=i;
 starts[i]={};goals[i]={};goals[i].cluster=2;starts[i].portal=goals[i].portal=0xffff;
}
static void put16(unsigned char*p,U off,uint16_t v){memcpy(p+off,&v,2);}
static void put32(unsigned char*p,U off,U v){memcpy(p+off,&v,4);}
static void makeGraph(){
 tree[0x68/4]=3;tree[0x80/4]=address(polygons);
 graph[0]=address(clusterPolygons);graph[1]=3;graph[2]=address(clusters);graph[3]=3;graph[4]=4;graph[5]=address(portals);graph[10]=1;graph[11]=address(weights);
 uint16_t first[3]={0,1,3},degree[3]={1,2,1},dst[4]={1,0,2,1};U poly[4]={0,0,1,1};
 for(U i=0;i<3;++i){put32(clusters,i*16,i);put32(clusters,i*16+4,1);put16(clusters,i*16+8,first[i]);put16(clusters,i*16+10,degree[i]);clusters[i*16+14]=1;reinterpret_cast<unsigned char*>(polygons)[i*20+1]=1;put16(reinterpret_cast<unsigned char*>(polygons),i*20+2,static_cast<uint16_t>(i));}
 for(U i=0;i<4;++i){float x=i<2?1.f:2.f;memcpy(portals+i*20,&x,4);put16(portals,i*20+12,dst[i]);put32(portals,i*20+16,poly[i]);}
}
// Test-owned graph change after an actual kind2 packet is published. The
// original live verifier and revision refresh path then execute unchanged.
static bool reopenPublishedCut(Resource*resource){
 if(fixtureCase!="cut_reopen")return false;
 bf2_bridge::Control control{};SIZE_T done=0;const U module=address(jointImage.load());
 if(!ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(module+bf2_bridge::DataRva),&control,sizeof(control),&done)||done!=sizeof(control)||control.active_cluster!=1)return false;
 const U base=control.cluster_base;U header[24]{};
 if(!ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(base),header,sizeof(header),&done)||done!=sizeof(header)||header[8]!=29||header[0x44/4]!=2||header[0x4c/4])return false;
 // Installation and activation are distinct. Only wait once the real ready
 // hook has admitted this exact resource to the asynchronous held set.
 bool held=false;
 for(U slot=0;slot<512;++slot){U generation[8]{};
  if(ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(base+0xB000+slot*32),generation,sizeof(generation),&done)&&done==sizeof(generation)&&generation[0]==address(resource)&&generation[7]==1){held=true;break;}
 }
 if(!held)return false;
 const auto until=std::chrono::steady_clock::now()+std::chrono::milliseconds(700);
 do{
  bf2_bridge::Control current{};U currentHeader[24]{};
  if(!ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(module+bf2_bridge::DataRva),&current,sizeof(current),&done)||done!=sizeof(current)||current.active_cluster!=1||current.cluster_base!=base)return false;
  if(!ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(base),currentHeader,sizeof(currentHeader),&done)||done!=sizeof(currentHeader)||currentHeader[0x4c/4])return false;
  for(U slot=0;slot<8;++slot){U packet[46]{};
   if(ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(base+0x410000+slot*0x10000),packet,sizeof(packet),&done)&&done==sizeof(packet)&&packet[0]==2&&packet[2]==address(resource)&&packet[0xB0/4]==2){clusters[16+14]=1;++cutReopens;return true;}
  }
  Sleep(1);
 }while(std::chrono::steady_clock::now()<until);
 throw std::runtime_error("test cut packet was not published before mutation checkpoint");
}
static int fixtureMain(int argc,char**argv){
 try{
  std::string path=argc>1?argv[1]:"fixture_cluster_result.json";double seconds=argc>2?std::stod(argv[2]):4.0;
  vectorMode=argc>3?argv[3]:"normal";fixtureCase=(vectorMode=="goal_terminal"||vectorMode=="cut_terminal"||vectorMode=="cut_reopen")?vectorMode:argc>6?argv[6]:"normal";
  if(vectorMode=="goal_terminal"||vectorMode=="cut_terminal"||vectorMode=="cut_reopen")vectorMode="normal";
  require(vectorMode=="normal"||vectorMode=="grow"||vectorMode=="empty","vector mode");prefixCount=vectorMode=="empty"?0u:1u;
  require(seconds>0&&seconds<=120,"bounded fixture duration");auto*m=image();makeGraph();
  jump(m,0x48278,reinterpret_cast<void*>(&preparedRequest));
  requestCallEntry=address(m)+0x48347;ownerVtable[0x24/4]=address(m)+0x48230;ownerVtable[0xa0/4]=address(m)+0x483b0;
  primary[0]=address(ownerVtable);botVtable[0xe4/4]=address(&fixtureOwner);botObject[0]=address(botVtable);
  using Consume=bool(__thiscall*)(void*,U,Output*);using Release=void(__thiscall*)(void*,U*,U);using Reset=void(__thiscall*)(void*);
  auto consume=reinterpret_cast<Consume>(m+0x46610);auto release=reinterpret_cast<Release>(m+0x47f90);auto reset=reinterpret_cast<Reset>(m+0x44ef0);
  pollEntry=address(m)+0xb33e0;advanceEntry=address(m)+0x4ba92;
  using Request=U(__thiscall*)(void*,U,Node*,Node*);auto directRequest=reinterpret_cast<Request>(m+0x48020);
  FILETIME a,b,c,d;GetProcessTimes(GetCurrentProcess(),&a,&b,&c,&d);uint64_t ticks=(uint64_t(a.dwHighDateTime)<<32)|a.dwLowDateTime;
  std::ostringstream metadata;metadata<<"{\"scope\":\"ARTIFICIAL_CLUSTER_NATIVE_OUTPUT_FIXTURE\",\"pid\":"<<GetCurrentProcessId()<<",\"creation_ticks\":"<<ticks<<",\"module_base\":"<<address(m)<<",\"resource\":"<<address(resources)<<",\"resource2\":"<<address(resources+1)<<",\"manager\":"<<address(managers[0])<<",\"manager2\":"<<address(managers[1])<<",\"engine\":"<<address(engines[0])<<",\"engine2\":"<<address(engines[1])<<",\"output\":"<<address(outputs)<<",\"native_tail\":"<<address(&nodes[0][2])<<",\"graph\":"<<address(graph)<<",\"tree\":"<<address(tree)<<",\"cluster_count\":3,\"cluster_ptr\":"<<address(clusters)<<",\"portal_count\":4,\"portal_ptr\":"<<address(portals)<<",\"owner\":305418240,\"owner2\":305418241}"<<std::endl;fixtureReady(false,metadata.str());
  U cycles=0,consumes=0,matched=0,mismatched=0,resets=0;auto started=std::chrono::steady_clock::now();
  do{
   for(U i:{0u,1u}){
    prepare(i);auto&r=resources[i];auto&out=outputs[i];Node saved[3];memcpy(saved,nodes[i],sizeof(saved));
    const bool goalTerminal=(fixtureCase=="goal_terminal"&&((cycles+i)&1)==1)||(fixtureCase=="cut_terminal"&&(cycles+i)%3==1);
    bool cutTerminal=(fixtureCase=="cut_terminal"&&(cycles+i)%3==2)||(fixtureCase=="cut_reopen"&&((cycles+i)&1)==1);
    clusters[16+14]=cutTerminal?0:1;
    clusters[2*16+14]=goalTerminal?0:1;
    if((goalTerminal||cutTerminal)&&cycles)++terminalReused;
    const U precisions[3]={0,2,3};U precision=argc>4?static_cast<U>(std::stoul(argv[4])):precisions[cycles%3];U extra=argc>5?static_cast<U>(std::stoul(argv[5])):cycles&1;
    require((precision==0||precision==2||precision==3)&&extra<=1,"FP fixture configuration");
    U precisionIndex=precision==0?0:precision==2?1:2;fpConfigurations|=1u<<(precisionIndex*2+extra);
    unsigned char priorFp[108];beginFp(precision,extra,priorFp);
    currentResource=&r;currentEngine=address(engines[i]);currentInflight=address(inflightNodes[i]);
    currentStart=address(starts+i);currentGoal=address(goals+i);currentSlot=i;primary[0x38/4]=currentEngine;
    memset(navigation,0,sizeof(navigation));navigation[0]=address(botObject);navigation[0x3c/4]=address(primary);navigation[0x4c/4]=0xffffffff;navigation[0x88/4]=i;navigation[0x84/4]=address(&out);r.raw=0;
    bool pending=false,unavailable=false;
    if(fixtureCase=="unknown_caller")require(directRequest(engines[i],i,starts+i,goals+i)==1,"unproven direct caller ready");
    else require(guardedPoll(navigation,&pending,&unavailable)&&pending&&r.raw==1,"real B33E0 first pending");
    const U initialResult=r.result,initialIteration=r.iteration,initialScratchEnd=managers[i][0x40/4];
    if(fixtureCase=="identity_fault")r.owner^=1;
    if(cutTerminal&&reopenPublishedCut(&r))cutTerminal=false;
    U before=nativeCalls;
    // First advance is immediate. Subsequent independent fixture simulation
    // steps are rate limited; this is protocol validation, not a claim about
    // real-game scheduling runway. No polling or sleep is injected into BF2.
    const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(2);
    do{
      runAdvance();if(r.raw!=1)break;
      if(fixtureCase=="cancel_pending")break;
      pending=false;require(guardedPoll(navigation,&pending,&unavailable)&&pending,"B33E0 retained pending");++pendingPolls;
      require(navigation[0x88/4]==i&&out.end==out.begin+prefixCount,"pending preserves reservation/output");
      Sleep(1);
    }while(std::chrono::steady_clock::now()<until);
    if(r.raw==1&&fixtureCase=="cancel_pending"){
      release(engines[i],reservation+i,r.owner);++cancelledPending;++matched;reset(&r);++resets;endFp(priorFp);continue;
    }
    bool external=nativeCalls==before;
    if(goalTerminal||cutTerminal){
      require(r.raw==3&&r.result==initialResult&&r.iteration==initialIteration,"raw3 preserves result and iteration");
      require(managers[i][0x40/4]==initialScratchEnd,"raw3 preserves native scratch");
      const U beforeCleanup=cleanupCalls;pending=false;unavailable=false;
      require(!guardedPoll(navigation,&pending,&unavailable)&&!pending&&!unavailable,"real B33E0 raw3 returns false");
      require(cleanupCalls==beforeCleanup+1,"real B33E0 reaches bounded navigation cleanup");
      require(navigation[0x38/4]==3&&navigation[0x88/4]==0xffffffff,"real B33E0 records raw3 and releases reservation");
      require(r.raw==0&&r.owner==0xffffffff&&r.result==initialResult,"matched raw3 release preserves original result");
      require(out.end==out.begin+prefixCount&&(!prefixCount||out.begin[0]==0xdeadbeef),"raw3 has no native output");
      require(managers[i][0x40/4]==initialScratchEnd&&!memcmp(saved,nodes[i],sizeof(saved)),"raw3 release never treats result as fake chain");
      ++matched;++terminalConsumed;if(external)++terminalAdopted;else ++terminalNative;
      if(cutTerminal){++cutConsumed;if(external)++cutAdopted;else ++cutNative;}
      reset(&r);++resets;
      require(!memcmp(saved,nodes[i],sizeof(saved)),"raw3 reset leaves synthetic result chain unchanged");
      require(managers[i][0x20/4]==0&&managers[i][0x24/4]==address(nativeGoals+i),"raw3 original reset recycles native target");
      endFp(priorFp);require(!wrongFp&&!wrongGp,"raw3 GP/FP/stack preservation");continue;
    }
    if(external){++adopted;++adoptions[i];}
    require(r.raw==2&&r.result,"advance terminal result");
    require(consume(engines[i],i,&out),"native consume");++consumes;
    require(static_cast<U>(out.end-out.begin)==3+prefixCount && (!prefixCount||out.begin[0]==0xdeadbeef),"prefix append");
    for(U j=0;j<3;++j)require(out.begin[j+prefixCount]==(U(nodes[i][j].cluster)|(U(nodes[i][j].portal)<<16)),"native ordered cluster/portal row");
    require(managers[i][0x40/4]-managers[i][0x3c/4]==12,"scratch three pointers");
    require(managers[i][0x24/4]==address(goals+i),"fake did not enter native goal free-list");
    const U head=r.result,owner=r.owner;release(engines[i],reservation+i,owner+1);++mismatched;
    require(r.raw==2&&r.result==head&&reservation[i]==i,"mismatched release must preserve");
    release(engines[i],reservation+i,owner);++matched;
    require(r.raw==0&&(r.result==head || external&&r.result==0)&&r.owner==0xffffffff&&reservation[i]==0xffffffff,"matched release no-op result cleanup");
    require(!memcmp(saved,nodes[i],sizeof(saved)),"release must not touch fake nodes");
    reset(&r);++resets;
    require(!memcmp(saved,nodes[i],sizeof(saved)),"next reset must not touch fake result chain");
    require(managers[i][0x20/4]==0 && managers[i][0x24/4]==address(nativeGoals+i),"reset recycles only native target");
    require(managers[i][0x40/4]-managers[i][0x3c/4]==(external?0u:12u),"reset preserves or owner clears scratch entries");
    // Proposed matched-owner retirement clears only our non-owned result refs.
    r.result=0;managers[i][0x40/4]=managers[i][0x3c/4];
    endFp(priorFp);require(!wrongFp&&!wrongGp,"GP/stack/CW/FTW/MXCSR/x87 preservation");
   }
   ++cycles;Sleep(1);
  }while(std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count()<seconds);
  std::ofstream out(path);out<<"{\"scope\":\"ARTIFICIAL_CLUSTER_NATIVE_OUTPUT_FIXTURE\",\"vector_mode\":\""<<vectorMode<<"\",\"fp_config_mask\":"<<fpConfigurations<<",\"fixture_case\":\""<<fixtureCase<<"\",\"cut_adopted\":"<<cutAdopted<<",\"cut_consumed\":"<<cutConsumed<<",\"cut_native\":"<<cutNative<<",\"cut_reopens\":"<<cutReopens<<",\"wrong_gp\":"<<wrongGp<<",\"terminal_adopted\":"<<terminalAdopted<<",\"terminal_consumed\":"<<terminalConsumed<<",\"terminal_native\":"<<terminalNative<<",\"terminal_reuses\":"<<terminalReused<<",\"bounded_navigation_cleanup_calls\":"<<cleanupCalls<<",\"terminal_no_output\":true,\"terminal_result_preserved\":true,\"full_B2ED0_tested\":false,\"wrong_fp\":"<<wrongFp<<",\"initial_prefix_count\":"<<prefixCount<<",\"vector_growth_calls\":"<<growthCalls<<",\"output_relocations\":"<<relocations<<",\"pending_polls\":"<<pendingPolls<<",\"cancelled_pending\":"<<cancelledPending<<",\"cycles\":"<<cycles<<",\"resources\":2,\"consumes\":"<<consumes<<",\"native_calls\":"<<nativeCalls<<",\"adopted_cycles\":"<<adopted<<",\"adoptions1\":"<<adoptions[0]<<",\"adoptions2\":"<<adoptions[1]<<",\"matched_releases\":"<<matched<<",\"mismatched_releases\":"<<mismatched<<",\"next_request_resets\":"<<resets<<",\"ordered_rows\":[4294901760,1,2],\"prefix_append\":true,\"cost_poison_not_read\":true,\"fake_not_in_pool\":true,\"native_rows_equal\":true,\"game_runtime\":false,\"native_allocator_tested\":false}"<<std::endl;
  return 0;
 }catch(const std::exception&e){std::cerr<<e.what()<<std::endl;return 1;}
}
}
int main(int argc,char**argv){
 if(argc<3)return 2;
 std::string stem=argv[1],duration=argv[2],mode=argc>3?argv[3]:"normal";
 for(char&ch:stem)if(ch=='\\')ch='/';
 std::string localPath=stem+".local.json",clusterPath=stem+".cluster.json";
 std::string localMode=mode=="local_pending"?"async_local":mode=="local_pending_blocked"?"async_blocked":mode=="endpoint_material_joint_cut"?"endpoint_material":mode=="local_terminal"||isMaterialMode(mode)?mode:"normal",clusterMode=(mode=="local_pending"||mode=="local_pending_blocked")?"normal":mode=="endpoint_material_joint_cut"?"cut_terminal":mode=="local_terminal"||isMaterialMode(mode)?"normal":mode;
 char*localArgs[]={argv[0],localPath.data(),duration.data(),localMode.data()};
 char*clusterArgs[]={argv[0],clusterPath.data(),duration.data(),clusterMode.data()};
 std::atomic<int> localExit{-1},clusterExit{-1};
 std::thread c([&]{clusterExit=cluster::fixtureMain(4,clusterArgs);});
 std::thread l([&]{localExit=local::fixtureMain(4,localArgs);});
 auto until=std::chrono::steady_clock::now()+std::chrono::seconds(10);
 while(readyCount.load()!=2){
  if(localExit.load()!=-1||clusterExit.load()!=-1||std::chrono::steady_clock::now()>until){
   std::cerr<<"joint fixture initialization failed"<<std::endl;ExitProcess(6);
  }
  Sleep(1);
 }
 // Fixture helpers synthesize continuations at original sites. Reapply the
 // candidate's permanent jumps after both helper sets are ready, before any
 // invocation, so all calls genuinely enter the new static dispatcher.
 auto* mapped=jointImage.load();unsigned hookIndex=0;
 // Both helpers share B2ED0. Its permanent local observation hook stays active;
 // replace only the artificial capture continuation after its real prologue.
 // B33E0 and 47F90 remain byte-for-byte native; complete navigation cleanup is
 // intentionally outside this fixture's contract.
 cluster::jump(mapped,0xb2ed6,reinterpret_cast<void*>(&cluster::cleanupAfterPrologue));
 for(const auto&h:bf2_bridge::HookRanges){memcpy(mapped+h.rva,bf2_bridge::PatchedBytes[hookIndex++],h.size);}
 FlushInstructionCache(GetCurrentProcess(),mapped,bf2_bridge::BridgeImageSize);
 std::cout<<"{\"scope\":\"ARTIFICIAL_JOINT_SAME_IMAGE_FIXTURE\",\"local\":"<<localMetadata<<",\"cluster\":"<<clusterMetadata<<"}"<<std::endl;
 startLoops=true;l.join();c.join();
 std::ofstream result(stem);result<<"{\"local_exit\":"<<localExit.load()<<",\"cluster_exit\":"<<clusterExit.load()<<",\"same_process\":true,\"same_module_base\":true,\"local_result\":\""<<localPath<<"\",\"cluster_result\":\""<<clusterPath<<"\",\"game_runtime\":false}"<<std::endl;
 VirtualFree(jointImage.load(),0,MEM_RELEASE);
 return localExit.load()||clusterExit.load()?4:0;
}
