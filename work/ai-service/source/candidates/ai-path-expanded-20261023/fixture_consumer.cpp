#include <windows.h>
#include <cstdint>
#include <cstring>
#include <vector>
#include <iostream>
#include <fstream>
#include <sstream>
#include <chrono>
#include <string>
#include <intrin.h>
using U=uint32_t;static U addr(const void*p){return reinterpret_cast<U>(p);}
struct Node{U opaque0,opaque4;Node*parent;Node*previous;U polygon,g,f,depth,xyz[3];};static_assert(sizeof(Node)==44,"node");
struct Resource{U status,p4,maxiter,maxdepth,iteration,p14,p18,owner,manager,other[8],result;};
struct Row{U polygon,previous,xyz[3];};
struct Output{U pad,vtable;Row*begin;Row*end;Row*cap;U pad14,cost;};
static Resource resource,other_resource;static Resource*vec[3]={nullptr,&resource,&other_resource};static Resource*current=&resource;static U which_resource=0;static U engine[96],primary[32],list[8],nav[64],reservation=0x12345678;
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
static U check_words[3000];static U tree[40],rows[15],neighbors[12],manager[20],startnode[12],goalnode[12],cost[4],costvec[4],costobject[4];
static std::vector<Row> adopted_rows;static U adopted_cost=0;
static U manager2[20],scratch2[256],list2[8];static U*current_manager=manager;static U*current_list=list;
static U adoptions1=0,adoptions2=0,reverse_pairs=0;
struct Adoption{U resource_index,cost;std::vector<Row>rows;};static std::vector<Adoption>adoption_log;
static Node native_nodes[3];static U scratch[256];static Row output_rows[256];static Output output;
static U entry,wrapper_sp,reg_eax,reg_ecx,reg_esi,reg_edi,reg_ebp,stack_token,kind_now,module;
static U snapshot[9],wrong_gp,wrong_fp,wrong_pc,wrong_args,wrong_state,native_calls,consumes,cycles,adopted_cycles,canceled_cycles;
static U expected_pc,skip_gp,subject_override=0,other_calls=0;static const double deadline=13.25,sentinel=3.25;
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
 ++native_calls;if(self->status!=1)return self->status;self->status=2;self->result=addr(&native_nodes[2]);return 2;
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
 stack_token=kind<3?addr(goalnode):bad_owner?current->owner+1:current->owner;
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
static void native_code(unsigned char*mem){
 std::ifstream f("G:/Battlefield2/BF2AIDLLModifier/research/ai-heavy-compute-20261021/NATIVE_PATH_OUTPUT_CONTRACT_excerpt.txt");if(!f)throw std::runtime_error("native excerpt missing");std::string line;U loaded=0;
 while(std::getline(f,line)){std::istringstream in(line);std::string a,b;if(!(in>>a>>b)||a.size()!=6||a.find_first_not_of("0123456789abcdefABCDEF")!=std::string::npos)continue;U rva=static_cast<U>(std::stoul(a,nullptr,16));if(!((rva>=0xd9740&&rva<0xd9847)||(rva>=0xd96b0&&rva<0xd9733)))continue;for(size_t i=0;i<b.size();i+=2)mem[rva+i/2]=static_cast<unsigned char>(std::stoul(b.substr(i,2),nullptr,16));loaded+=static_cast<U>(b.size()/2);}
 if(loaded!=0x107+0x83)throw std::runtime_error("native byte range incomplete");
 for(auto p:{std::pair<U,U>{0x48090,addr(reinterpret_cast<void*>(&resize_zero))},{0x466f0,addr(reinterpret_cast<void*>(&copy_row))}}){Code c(p.first);c.bytes({0xb8});c.u32(p.second);c.bytes({0xff,0xe0});c.put(mem);}
 // Exhaustion helpers must remain unreachable with our preallocated vectors.
 Code fail(0x47530);fail.bytes({0xcc,0xc3});fail.put(mem);Code fail2(0xd9640);fail2.bytes({0xcc,0xc3});fail2.put(mem);
}
int main(int argc,char**argv){
 if(argc<3)return 2;double seconds=std::stod(argv[2]);std::string mode=argc>3?argv[3]:"normal";
 auto*mem=static_cast<unsigned char*>(VirtualAlloc(nullptr,0x100000,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE));if(!mem)return 3;memset(mem,0xcc,0x100000);module=addr(mem);
 engine[0]=0x77777777;engine[1]=addr(vec);engine[2]=addr(vec+3);engine[3]=addr(vec+3);engine[8]=123;primary[0x34/4]=addr(engine);list[0]=0x10203040;list[2]=1;
 const U sites[]={0x47e95,0x47eb2,0x4b982,0x4b98d,0x4820f,0x47df3,0x47e24,0xb2ed0,0x4821d};
 const std::vector<std::vector<unsigned char>>original={{0x8b,0x4f,0x10,0x8b,0x44,0x24,0x14},{0xc7,6,1,0,0,0},{0x83,0xec,8,0xdd,0x1c,0x24},{0x8b,7,0x8b,0x4e,0x20},{0x51,0x8b,0x4c,0x24,0x30},{0x8b,0x50,0x1c,0x3b,0x54,0x24,0x14},{0xc7,6,0,0,0,0},{0x51,0x53,0x55,0x56,0x8b,0xf1},{0x8b,0x55,0x34,0x8b,0x42,4}};
 for(U i=0;i<9;++i){Code c(sites[i]);c.b=original[i];if(i==2)c.call(0x4b4e0);else if(i==4){c.bytes({0x51,0x8b,0x48,0x20});c.call(0xd9740);c.put(mem);continue;}else if(i==5){c.bytes({0x75,0x0d});c.jump(0x47e24);c.bytes({0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90});}else if(i==8){c.bytes({0x03,0xc6,0x8b,0,0x8b,0});}c.tail();c.put(mem);}
 Code callee(0x4b4e0);callee.bytes({0x83,0xec,0x0c,0x57,0x8b,0xf9,0x5f,0x83,0xc4,0x0c,0xb8});callee.u32(addr(reinterpret_cast<void*>(&advance)));callee.bytes({0xff,0xe0});callee.put(mem);
 native_code(mem);
 tree[0x68/4]=2;tree[0x80/4]=addr(rows);tree[0x90/4]=addr(neighbors);rows[0]=0x12340205;rows[1]=0;rows[5]=0xabcd0302;rows[6]=5;
 manager[0]=addr(tree);manager[1]=addr(goalnode);manager[0x20/4]=addr(scratch);manager[0x24/4]=addr(scratch);manager[0x28/4]=addr(scratch+256);manager[0x38/4]=addr(costobject);
 if(mode=="pending"||mode.find("sets")==0){make_sets();manager[0x2c/4]=addr(alt_object);manager[0x30/4]=addr(region_object);}
 memcpy(manager2,manager,sizeof(manager));manager2[0x20/4]=addr(scratch2);manager2[0x24/4]=addr(scratch2);manager2[0x28/4]=addr(scratch2+256);memcpy(list2,list,sizeof(list));list2[2]=2;
 cost[2]=0x3f400000;cost[3]=0x3fc00000;if(mode=="negative_start"){rows[0]=(rows[0]&0xffff00ff)|0x200;rows[5]=(rows[5]&0xffff00ff)|0x100;cost[2]=0xbf800000;cost[1]=0x3f800000;}for(U i=0;i<4;++i)costvec[i]=addr(cost+i);costobject[1]=addr(costvec);costobject[2]=addr(costvec+4);costobject[3]=addr(costvec+4);
 for(U i=0;i<3000;++i)check_words[i]=0xa5000000+i;
 const U counts[6]={1,2,2,7,7,7},pointers[6]={addr(mapnodes),addr(rows),addr(nodepolys),addr(vertices),addr(indices),addr(neighbors)};for(U i=0;i<6;++i){tree[0x64/4+i]=counts[i];tree[0x7c/4+i]=pointers[i];}neighbors[0]=1;for(U i=1;i<7;++i)neighbors[i]=0xffffffff;rows[3]=rows[8]=0x3f800000;
 startnode[4]=0;startnode[8]=0x3f800000;startnode[9]=0x40000000;startnode[10]=0x40400000;goalnode[4]=1;goalnode[8]=0x40800000;goalnode[9]=0x40a00000;goalnode[10]=0x40c00000;
 for(U i=0;i<3;++i){native_nodes[i]={};native_nodes[i].parent=i?&native_nodes[i-1]:nullptr;native_nodes[i].previous=native_nodes[i].parent;native_nodes[i].polygon=i?1:0;native_nodes[i].f=0x3fc00000;native_nodes[i].xyz[0]=0x3f800000+i;native_nodes[i].xyz[1]=0x40000000+i;native_nodes[i].xyz[2]=0x40400000+i;}
 if(mode=="alternate"){
  // Three overlapping square polygons: the owned graph's only useful chain is 0->1->2.
  tree[0x68/4]=3;tree[0x74/4]=12;tree[0x78/4]=12;
  for(U i=0;i<3;++i){rows[i*5]=0x00000104;rows[i*5+1]=i*4;rows[i*5+2]=0;rows[i*5+3]=0x3f800000;rows[i*5+4]=0;for(U j=0;j<4;++j){indices[i*4+j]=j;neighbors[i*4+j]=0xffffffff;}}
  neighbors[0]=1;neighbors[4]=2;goalnode[4]=2;cost[1]=0x3f800000;
  make_sets();tree_word(alt_nodes[0],0,addr(alt_head));tree_word(alt_nodes[0],4,addr(alt_head));tree_word(alt_nodes[0],8,addr(alt_head));tree_word(alt_nodes[0],12,1);tree_word(alt_head,0,addr(alt_nodes[0]));tree_word(alt_head,4,addr(alt_nodes[0]));tree_word(alt_head,8,addr(alt_nodes[0]));alt_object[2]=1;
  tree_word(region_nodes[0],0,addr(region_head));tree_word(region_nodes[0],4,addr(region_head));tree_word(region_nodes[0],8,addr(region_head));tree_word(region_nodes[0],12,0);tree_word(region_head,0,addr(region_nodes[0]));tree_word(region_head,4,addr(region_nodes[0]));tree_word(region_head,8,addr(region_nodes[0]));region_object[2]=1;
  manager[0x2c/4]=manager2[0x2c/4]=addr(alt_object);manager[0x30/4]=manager2[0x30/4]=addr(region_object);
 }
 output.begin=output_rows;output.end=output_rows;output.cap=output_rows+256;FlushInstructionCache(GetCurrentProcess(),mem,0x100000);
 FILETIME a,b,c,d;GetProcessTimes(GetCurrentProcess(),&a,&b,&c,&d);uint64_t ticks=(uint64_t(a.dwHighDateTime)<<32)|a.dwLowDateTime;
 std::cout<<"{\"polygon_count\":"<<(mode=="alternate"?3:2)<<",\"check_words\":"<<addr(check_words)<<",\"check_count\":3000,\"pid\":"<<GetCurrentProcessId()<<",\"creation_ticks\":"<<ticks<<",\"module_base\":"<<module<<",\"resource\":"<<addr(&resource)<<",\"engine\":"<<addr(engine)<<",\"primary\":"<<addr(primary)<<",\"list\":"<<addr(list)<<",\"manager\":"<<addr(manager)<<",\"tree\":"<<addr(tree)<<",\"rows\":"<<addr(rows)<<",\"neighbors\":"<<addr(neighbors)<<",\"costobject\":"<<addr(costobject)<<",\"costbegin\":"<<addr(costvec)<<",\"costend\":"<<addr(costvec+4)<<",\"cost2\":"<<addr(cost+2)<<",\"cost3\":"<<addr(cost+3)<<",\"owner\":"<<reservation<<",\"output\":"<<addr(&output)<<",\"native_tail\":"<<addr(&native_nodes[2])<<",\"other_resource\":"<<addr(&other_resource)<<",\"resource2\":"<<addr(&other_resource)<<",\"manager2\":"<<addr(manager2)<<",\"owner2\":"<<(reservation+16)<<",\"list2\":"<<addr(list2)<<"}"<<std::endl;
 auto started=std::chrono::steady_clock::now();while(std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count()<seconds){
  U p=argc>4?static_cast<U>(std::stoul(argv[4])):cycles%3==0?0:cycles%3==1?2:3;U extra=argc>5?static_cast<U>(std::stoul(argv[5])):cycles&1;
  // Both requests are ready before either is advanced, consumed, or retired.
  if(mode=="sets_rebuild"||mode=="sets_replace")make_sets();
  for(U which:{0u,1u}){select_resource(which);prepare();invoke(mem,1,p,extra);invoke(mem,2,p,extra);}
  if(mode.find("pending")==0||mode=="raw2"||mode=="raw3")for(U which:{0u,1u}){select_resource(which);current->iteration=17;if(mode=="pending_maxiter")current->maxiter=100;if(mode=="pending_maxdepth")current->maxdepth=100;U*slots=reinterpret_cast<U*>(current_manager[0x20/4]);slots[0]=addr(&native_nodes[0]);slots[1]=addr(&native_nodes[1]);current_manager[0x24/4]=addr(slots+2);if(mode=="raw2"){current->status=2;current->result=addr(&native_nodes[2]);}if(mode=="raw3")current->status=3;}
  if(mode=="sets_rebuild"||mode=="sets_replace"){Sleep(45);memcpy(alt_nodes_copy,alt_nodes,sizeof(alt_nodes));for(U i=0;i<3;++i){tree_word(alt_nodes_copy[i],0,addr(alt_head));tree_word(alt_nodes_copy[i],4,addr(alt_nodes_copy[1]));tree_word(alt_nodes_copy[i],8,addr(alt_head));}tree_word(alt_nodes_copy[1],0,addr(alt_nodes_copy[0]));tree_word(alt_nodes_copy[1],4,addr(alt_head));tree_word(alt_nodes_copy[1],8,addr(alt_nodes_copy[2]));if(mode=="sets_replace")tree_word(alt_nodes_copy[1],12,10);tree_word(alt_head,4,addr(alt_nodes_copy[1]));Sleep(45);}else Sleep(90);
  // Deliberately complete and release the second request before the first.
  for(U which:{1u,0u}){
   select_resource(which);
   if(mode=="cancel"){invoke(mem,6,p,extra);++canceled_cycles;continue;}
   U before=native_calls;invoke(mem,3,p,extra);bool selected=native_calls==before;
   if(selected){if(mode=="pending"&&current->iteration!=17)++wrong_state;++adopted_cycles;if(which)++adoptions2;else ++adoptions1;}
   if(mode=="raw3"){if(selected||current->status!=3)++wrong_state;invoke(mem,6,p,extra);continue;}
   if(current->status!=2||!current->result)++wrong_state;
   output.end=output.begin;output.cost=0;invoke(mem,5,p,extra);++consumes;
   if(selected){adopted_rows.assign(output.begin,output.end);adopted_cost=output.cost;adoption_log.push_back(Adoption{which,output.cost,std::vector<Row>(output.begin,output.end)});}
   U count=static_cast<U>(output.end-output.begin);if(!count||count>201)++wrong_state;
   if(mode=="held_adopted"&&selected&&adopted_cycles==1)Sleep(12500);
   if(mode=="mismatch"){U saved=current->result;invoke(mem,6,p,extra,true);if(current->result!=saved||snapshot[8]&0x40)++wrong_state;Sleep(100);}
   invoke(mem,6,p,extra);if(!(snapshot[8]&0x40))++wrong_state;
  }
  ++reverse_pairs;++cycles;Sleep(5);
 }
 std::ofstream out(argv[1]);out<<"{\"cycles\":"<<cycles<<",\"native_calls\":"<<native_calls<<",\"other_calls\":"<<other_calls<<",\"adopted_cycles\":"<<adopted_cycles<<",\"adoptions1\":"<<adoptions1<<",\"adoptions2\":"<<adoptions2<<",\"reverse_pairs\":"<<reverse_pairs<<",\"consumes\":"<<consumes<<",\"canceled\":"<<canceled_cycles<<",\"wrong_gp\":"<<wrong_gp<<",\"wrong_fp\":"<<wrong_fp<<",\"wrong_pc\":"<<wrong_pc<<",\"wrong_args\":"<<wrong_args<<",\"wrong_state\":"<<wrong_state<<",\"last_cost\":"<<output.cost<<",\"last_rows\":[";for(Row*r=output.begin;r<output.end;++r){if(r!=output.begin)out<<",";out<<"["<<r->polygon<<","<<r->previous<<","<<r->xyz[0]<<","<<r->xyz[1]<<","<<r->xyz[2]<<"]";}out<<"],\"adopted_cost\":"<<adopted_cost<<",\"adopted_rows\":[";for(const Row&r:adopted_rows){if(&r!=adopted_rows.data())out<<",";out<<"["<<r.polygon<<","<<r.previous<<","<<r.xyz[0]<<","<<r.xyz[1]<<","<<r.xyz[2]<<"]";}out<<"],\"adoption_log\":[";for(size_t i=0;i<adoption_log.size();++i){if(i)out<<",";const Adoption&evidence=adoption_log[i];out<<"{\"resource_index\":"<<evidence.resource_index<<",\"cost\":"<<evidence.cost<<",\"rows\":[";for(size_t j=0;j<evidence.rows.size();++j){if(j)out<<",";const Row&r=evidence.rows[j];out<<"["<<r.polygon<<","<<r.previous<<","<<r.xyz[0]<<","<<r.xyz[1]<<","<<r.xyz[2]<<"]";}out<<"]}";}out<<"]}\n";
 return(wrong_gp||wrong_fp||wrong_pc||wrong_args||wrong_state)?4:0;
}


