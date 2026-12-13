#include <windows.h>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <vector>
#include <string>
#include <iostream>
#include <stdexcept>
#include <chrono>
#include <intrin.h>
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
static U scratch[2][1024],outRows[2][1024],listHead[2][4],listNode[2][4],reservation[2]={0,1};
static U grownRows[2][1024],growthCalls=0,relocations=0,prefixCount=1;static std::string vectorMode="normal";
static Output outputs[2];static Node nodes[2][512],nativeGoals[2];
static Node starts[2],goals[2];static U graph[12],tree[40],polygons[512*5],clusterPolygons[512];
static unsigned char clusters[512*16],portals[1022*20];static float weights[512];
static Resource*currentResource;static U currentEngine,currentInflight,advanceEntry,savedStack;
static U inflightNodes[2][4],nativeCalls=0,adopted=0,adoptions[2]={0,0};static const double deadline=13.25;
static U currentIndex=0,nodeCount=3;
static U primary[48],ownerVtable[64],botObject[1],botVtable[64],navigation[96];
static U requestCallEntry,currentStart,currentGoal,currentSlot;
static U pendingPolls=0,cancelledPending=0;static std::string fixtureCase="normal";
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
 require(count==1 && position==address(end) && size<1023,"bounded output growth request");
 U*next=grownRows[currentIndex];if(size)memmove(next,begin,size*4);
 next[size]=*value;self[1]=address(next);self[2]=address(next+size+1);self[3]=address(next+1024);
 ++growthCalls;if(next!=begin)++relocations;
}
static U __fastcall listInsert(void*,void*,U,U,U){return address(listNode[currentIndex]);}
__declspec(naked) static void noOpen(){__asm{ret 4}}
static U __fastcall nativeAdvance(Resource*self,U,double){++nativeCalls;self->result=address(&nodes[currentIndex][nodeCount-1]);self->raw=2;return 2;}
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
 std::ifstream f("G:/Battlefield2/BF2AIDLLModifier/releases/published/V022/AIDLL.dll",std::ios::binary);
 require(bool(f),"frozen image missing");std::vector<unsigned char>b((std::istreambuf_iterator<char>(f)),{});
 auto*d=reinterpret_cast<IMAGE_DOS_HEADER*>(b.data());auto*n=reinterpret_cast<IMAGE_NT_HEADERS32*>(b.data()+d->e_lfanew);
 require(n->FileHeader.Machine==IMAGE_FILE_MACHINE_I386,"x86 image required");
 auto*m=static_cast<unsigned char*>(VirtualAlloc(nullptr,n->OptionalHeader.SizeOfImage,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE));require(m!=nullptr,"fixture map");
 memset(m,0xcc,n->OptionalHeader.SizeOfImage);
 auto*s=IMAGE_FIRST_SECTION(n);for(U i=0;i<n->FileHeader.NumberOfSections;++i)memcpy(m+s[i].VirtualAddress,b.data()+s[i].PointerToRawData,s[i].SizeOfRawData);
 require(m[0x10c190]==0xc3,"release no-op identity");
 jump(m,0x48090,reinterpret_cast<void*>(&resizeZero));jump(m,0x44f80,reinterpret_cast<void*>(&copyDword));
 jump(m,0x44d40,reinterpret_cast<void*>(&listInsert));jump(m,0xef3e0,reinterpret_cast<void*>(&returnOne));jump(m,0x46660,reinterpret_cast<void*>(&noErase));
 jump(m,0x467d0,reinterpret_cast<void*>(&noOpen));jump(m,0x4b6e0,reinterpret_cast<void*>(&nativeAdvance));
 // Real scheduler pre/post bytes; stop before unrelated scheduler list handling.
 jump(m,0x4baa2,reinterpret_cast<void*>(&advanceCapture));
 // Scratch stays preallocated; output growth uses an explicit bounded substitute.
 m[0x47530]=0xcc;jump(m,0x47bb0,reinterpret_cast<void*>(&insertOutput));
 FlushInstructionCache(GetCurrentProcess(),m,n->OptionalHeader.SizeOfImage);return m;
}
static void prepare(U i){
 currentIndex=i;auto&r=resources[i];r={};r.owner=0x12345000+i;r.manager=address(managers[i]);r.raw=1;r.maxdepth=0xffffffff;
 r.open=address(opens[i]);r.closed=address(closedA[i]);r.other=address(closedB[i]);
 memset(managers[i],0,sizeof(managers[i]));memset(maps[i],0,sizeof(maps[i]));
 // Empty map cursor and sentinel are the same {page,entry} pair.
 maps[i][0]=maps[i][3]=address(maps[i]+12);maps[i][1]=maps[i][4]=address(maps[i]+12);maps[i][2]=maps[i][5]=0;
 managers[i][0x34/4]=address(maps[i]);managers[i][0x20/4]=address(nativeGoals+i);
 managers[i][0]=address(tree);managers[i][1]=address(graph);managers[i][0x48/4]=0;
 float xyz[6]={0,0,0,float(nodeCount-1),0,0};memcpy(managers[i]+2,xyz,sizeof(xyz));
 managers[i][0x3c/4]=address(scratch[i]);managers[i][0x40/4]=address(scratch[i]);managers[i][0x44/4]=address(scratch[i]+1024);
 engines[i][1]=address(resourceVector);engines[i][0x14/4]=address(listHead[i]);listHead[i][1]=address(listHead[i]);listNode[i][1]=address(listHead[i]);
 for(U j=0;j<nodeCount;++j){nodes[i][j]={};auto&node=nodes[i][j];node.parent=j?&nodes[i][j-1]:nullptr;node.cluster=static_cast<uint16_t>(j);node.portal=static_cast<uint16_t>(j?0:0xffff);node.costA=0x7fc00000;node.costB=0xff800000;node.depth=j;}
 outputs[i]={};outputs[i].opaque[0]=0xaabbccdd;outputs[i].begin=outRows[i];outputs[i].end=outRows[i]+1;outputs[i].cap=outRows[i]+1024;outRows[i][0]=0xdeadbeef;
 if(vectorMode=="grow")outputs[i].cap=outputs[i].end;
 if(vectorMode=="empty")outputs[i].begin=outputs[i].end=outputs[i].cap=nullptr;
 r.result=address(&nodes[i][nodeCount-1]);r.raw=2;reservation[i]=i;
 inflightNodes[i][2]=i;
 starts[i]={};goals[i]={};goals[i].cluster=static_cast<uint16_t>(nodeCount-1);starts[i].portal=goals[i].portal=0xffff;
}
static void put16(unsigned char*p,U off,uint16_t v){memcpy(p+off,&v,2);}
static void put32(unsigned char*p,U off,U v){memcpy(p+off,&v,4);}
static void makeGraph(){
 tree[0x68/4]=nodeCount;tree[0x80/4]=address(polygons);
 graph[0]=address(clusterPolygons);graph[1]=nodeCount;graph[2]=address(clusters);graph[3]=nodeCount;
 graph[4]=2*(nodeCount-1);graph[5]=address(portals);graph[10]=nodeCount;graph[11]=address(weights);
 U at=0;
 for(U i=0;i<nodeCount;++i){
  clusterPolygons[i]=i;weights[i]=1.f;
  U degree=(i>0?1u:0u)+(i+1<nodeCount?1u:0u);
  put32(clusters,i*16,i);put32(clusters,i*16+4,1);put16(clusters,i*16+8,static_cast<uint16_t>(at));
  put16(clusters,i*16+10,static_cast<uint16_t>(degree));put16(clusters,i*16+12,static_cast<uint16_t>(i));clusters[i*16+14]=1;
  reinterpret_cast<unsigned char*>(polygons)[i*20+1]=1;put16(reinterpret_cast<unsigned char*>(polygons),i*20+2,static_cast<uint16_t>(i));
  if(i>0){float x=float(i)-.5f;memcpy(portals+at*20,&x,4);put16(portals,at*20+12,static_cast<uint16_t>(i-1));put32(portals,at*20+16,i-1);++at;}
  if(i+1<nodeCount){float x=float(i)+.5f;memcpy(portals+at*20,&x,4);put16(portals,at*20+12,static_cast<uint16_t>(i+1));put32(portals,at*20+16,i);++at;}
 }
}

int main(int argc,char**argv){
 try{
  std::string path=argc>1?argv[1]:"fixture_cluster_result.json";double seconds=argc>2?std::stod(argv[2]):4.0;
  vectorMode=argc>3?argv[3]:"normal";require(vectorMode=="normal"||vectorMode=="grow"||vectorMode=="empty","vector mode");prefixCount=vectorMode=="empty"?0u:1u;
  fixtureCase=argc>6?argv[6]:"normal";
  nodeCount=argc>7?static_cast<U>(std::stoul(argv[7])):3;require(nodeCount>=2&&nodeCount<=512,"fixture node count");require(seconds>0&&seconds<=120,"bounded fixture duration");auto*m=image();makeGraph();
  jump(m,0x48278,reinterpret_cast<void*>(&preparedRequest));
  requestCallEntry=address(m)+0x48347;ownerVtable[0x24/4]=address(m)+0x48230;ownerVtable[0xa0/4]=address(m)+0x483b0;
  primary[0]=address(ownerVtable);botVtable[0xe4/4]=address(&fixtureOwner);botObject[0]=address(botVtable);
  using Consume=bool(__thiscall*)(void*,U,Output*);using Release=void(__thiscall*)(void*,U*,U);using Reset=void(__thiscall*)(void*);
  auto consume=reinterpret_cast<Consume>(m+0x46610);auto release=reinterpret_cast<Release>(m+0x47f90);auto reset=reinterpret_cast<Reset>(m+0x44ef0);
  using Poll=bool(__thiscall*)(void*,bool*,bool*);auto poll=reinterpret_cast<Poll>(m+0xb33e0);advanceEntry=address(m)+0x4ba92;
  using Request=U(__thiscall*)(void*,U,Node*,Node*);auto directRequest=reinterpret_cast<Request>(m+0x48020);
  FILETIME a,b,c,d;GetProcessTimes(GetCurrentProcess(),&a,&b,&c,&d);uint64_t ticks=(uint64_t(a.dwHighDateTime)<<32)|a.dwLowDateTime;
  std::cout<<"{\"scope\":\"ARTIFICIAL_CLUSTER_NATIVE_OUTPUT_FIXTURE\",\"pid\":"<<GetCurrentProcessId()<<",\"creation_ticks\":"<<ticks<<",\"module_base\":"<<address(m)<<",\"resource\":"<<address(resources)<<",\"resource2\":"<<address(resources+1)<<",\"manager\":"<<address(managers[0])<<",\"manager2\":"<<address(managers[1])<<",\"engine\":"<<address(engines[0])<<",\"engine2\":"<<address(engines[1])<<",\"output\":"<<address(outputs)<<",\"native_tail\":"<<address(&nodes[0][nodeCount-1])<<",\"graph\":"<<address(graph)<<",\"tree\":"<<address(tree)<<",\"cluster_count\":"<<nodeCount<<",\"cluster_ptr\":"<<address(clusters)<<",\"portal_count\":"<<2*(nodeCount-1)<<",\"portal_ptr\":"<<address(portals)<<",\"owner\":305418240,\"owner2\":305418241}"<<std::endl;
  U cycles=0,consumes=0,matched=0,mismatched=0,resets=0;auto started=std::chrono::steady_clock::now();
  do{
   for(U i:{0u,1u}){
    prepare(i);auto&r=resources[i];auto&out=outputs[i];Node saved[512];memcpy(saved,nodes[i],sizeof(saved));
    const U precisions[3]={0,2,3};U precision=argc>4?static_cast<U>(std::stoul(argv[4])):precisions[cycles%3];U extra=argc>5?static_cast<U>(std::stoul(argv[5])):cycles&1;
    require((precision==0||precision==2||precision==3)&&extra<=1,"FP fixture configuration");
    U precisionIndex=precision==0?0:precision==2?1:2;fpConfigurations|=1u<<(precisionIndex*2+extra);
    unsigned char priorFp[108];beginFp(precision,extra,priorFp);
    currentResource=&r;currentEngine=address(engines[i]);currentInflight=address(inflightNodes[i]);
    currentStart=address(starts+i);currentGoal=address(goals+i);currentSlot=i;primary[0x38/4]=currentEngine;
    memset(navigation,0,sizeof(navigation));navigation[0]=address(botObject);navigation[0x3c/4]=address(primary);navigation[0x88/4]=i;navigation[0x84/4]=address(&out);r.raw=0;
    bool pending=false,unavailable=false;
    if(fixtureCase=="unknown_caller")require(directRequest(engines[i],i,starts+i,goals+i)==1,"unproven direct caller ready");
    else require(poll(navigation,&pending,&unavailable)&&pending&&r.raw==1,"real B33E0 first pending");
    if(fixtureCase=="identity_fault")r.owner^=1;
    U before=nativeCalls;
    // First advance is immediate. Subsequent independent fixture simulation
    // steps are rate limited; this is protocol validation, not a claim about
    // real-game scheduling runway. No polling or sleep is injected into BF2.
    const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(2);
    do{
      runAdvance();if(r.raw!=1)break;
      if(fixtureCase=="cancel_pending")break;
      pending=false;require(poll(navigation,&pending,&unavailable)&&pending,"B33E0 retained pending");++pendingPolls;
      require(navigation[0x88/4]==i&&out.end==out.begin+prefixCount,"pending preserves reservation/output");
      Sleep(1);
    }while(std::chrono::steady_clock::now()<until);
    if(r.raw==1&&fixtureCase=="cancel_pending"){
      release(engines[i],reservation+i,r.owner);++cancelledPending;++matched;reset(&r);++resets;endFp(priorFp);continue;
    }
    bool external=nativeCalls==before;if(external){++adopted;++adoptions[i];}
    require(r.raw==2&&r.result,"advance terminal result");
    require(consume(engines[i],i,&out),"native consume");++consumes;
    require(static_cast<U>(out.end-out.begin)==nodeCount+prefixCount && (!prefixCount||out.begin[0]==0xdeadbeef),"prefix append");
    for(U j=0;j<nodeCount;++j)require(out.begin[j+prefixCount]==(U(nodes[i][j].cluster)|(U(nodes[i][j].portal)<<16)),"native ordered cluster/portal row");
    require(managers[i][0x40/4]-managers[i][0x3c/4]==nodeCount*4,"scratch all pointers");
    require(managers[i][0x24/4]==address(goals+i),"fake did not enter native goal free-list");
    const U head=r.result,owner=r.owner;release(engines[i],reservation+i,owner+1);++mismatched;
    require(r.raw==2&&r.result==head&&reservation[i]==i,"mismatched release must preserve");
    release(engines[i],reservation+i,owner);++matched;
    require(r.raw==0&&(r.result==head || external&&r.result==0)&&r.owner==0xffffffff&&reservation[i]==0xffffffff,"matched release no-op result cleanup");
    require(!memcmp(saved,nodes[i],sizeof(saved)),"release must not touch fake nodes");
    reset(&r);++resets;
    require(!memcmp(saved,nodes[i],sizeof(saved)),"next reset must not touch fake result chain");
    require(managers[i][0x20/4]==0 && managers[i][0x24/4]==address(nativeGoals+i),"reset recycles only native target");
    require(managers[i][0x40/4]-managers[i][0x3c/4]==(external?0u:nodeCount*4),"reset preserves or owner clears scratch entries");
    // Proposed matched-owner retirement clears only our non-owned result refs.
    r.result=0;managers[i][0x40/4]=managers[i][0x3c/4];
    endFp(priorFp);require(wrongFp==0,"CW/FTW/MXCSR/x87 stack preservation");
   }
   ++cycles;Sleep(1);
  }while(std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count()<seconds);
  std::ofstream out(path);out<<"{\"scope\":\"ARTIFICIAL_CLUSTER_NATIVE_OUTPUT_FIXTURE\",\"vector_mode\":\""<<vectorMode<<"\",\"fp_config_mask\":"<<fpConfigurations<<",\"wrong_fp\":"<<wrongFp<<",\"initial_prefix_count\":"<<prefixCount<<",\"vector_growth_calls\":"<<growthCalls<<",\"output_relocations\":"<<relocations<<",\"pending_polls\":"<<pendingPolls<<",\"cancelled_pending\":"<<cancelledPending<<",\"cycles\":"<<cycles<<",\"resources\":2,\"consumes\":"<<consumes<<",\"native_calls\":"<<nativeCalls<<",\"adopted_cycles\":"<<adopted<<",\"adoptions1\":"<<adoptions[0]<<",\"adoptions2\":"<<adoptions[1]<<",\"matched_releases\":"<<matched<<",\"mismatched_releases\":"<<mismatched<<",\"next_request_resets\":"<<resets<<",\"node_count\":"<<nodeCount<<",\"ordered_rows\":[4294901760,1,2],\"prefix_append\":true,\"cost_poison_not_read\":true,\"fake_not_in_pool\":true,\"native_rows_equal\":true,\"game_runtime\":false,\"native_allocator_tested\":false}"<<std::endl;
  VirtualFree(m,0,MEM_RELEASE);return 0;
 }catch(const std::exception&e){std::cerr<<e.what()<<std::endl;return 1;}
}
