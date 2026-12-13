#include <windows.h>
#include <cstdint>
#include <cstring>
#include <vector>
#include <iostream>
#include <fstream>
#include <chrono>
#include <intrin.h>
#include <string>
using U=uint32_t;
static U addr(const void*p){return reinterpret_cast<U>(p);}
struct Resource{U status,p4,maxiter,maxdepth,iteration,p14,p18,owner,manager,other[8],result;};
static_assert(offsetof(Resource,result)==0x44,"layout");
static Resource resource;
static Resource* vec[2]={nullptr,&resource};
static U engine[96],primary[32],list[8],nav[64],reservation=1;
static U tree[40],rows[10],neighbors[8],manager[20],startnode[12],goalnode[12],cost[4],costvec[4],costobject[4];
static U nodes[5][202][11],roots[5];
static U entry,wrapper_sp,reg_eax,reg_ecx,reg_esi,reg_edi,reg_ebp,release_token;
static U snapshot[9],expected[8][4][2][9];
static U wrong_gp,wrong_fp,wrong_pc,wrong_args,wrong_state,calls,expected_pc,kind_now;
static const double deadline=13.25,sentinel=3.25;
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
static U __fastcall advance(Resource*self,U,double value){
 if(addr(_ReturnAddress())!=expected_pc)++wrong_pc;
 const U*bits=reinterpret_cast<const U*>(&value);if(self!=&resource||bits[0]!=0||bits[1]!=0x402a8000)++wrong_args;
 ++self->iteration;self->status=2;self->result=0x12345678;++calls;__asm {cmp eax,eax} return 0x87654321;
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
 mov eax,release_token
 mov [esp+14h],eax
 mov eax,11223344h
 mov [esp+0ch],eax
 mov eax,55667788h
 mov [esp+4],eax
 mov eax,offset nav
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
struct Code{U off;std::vector<unsigned char>b;explicit Code(U o):off(o){}
 void bytes(std::initializer_list<unsigned char>x){b.insert(b.end(),x);}
 void u32(U x){for(U i=0;i<4;++i)b.push_back(static_cast<unsigned char>(x>>(8*i)));}
 void jump(U target){bytes({0xe9});u32(target-off-static_cast<U>(b.size())-4);}
 void call(U target){bytes({0xe8});u32(target-off-static_cast<U>(b.size())-4);}
 void tail(){bytes({0xff,0x25});u32(addr(&capture_ptr));}
 void put(unsigned char*m){memcpy(m+off,b.data(),b.size());}
 static U capture_ptr;
};U Code::capture_ptr=addr(reinterpret_cast<void*>(&capture));
static void check_fp(){
 if(memcmp(before_fp,after_fp,5)||memcmp(before_fp+24,after_fp+24,8)||memcmp(before_fp+160,after_fp+160,128))++wrong_fp;
 const U top=(*reinterpret_cast<unsigned short*>(before_fp+2)>>11)&7;
 for(U i=0;i<8;++i)if((before_fp[4]&(1u<<((top+i)&7)))&&memcmp(before_fp+32+i*16,after_fp+32+i*16,10))++wrong_fp;
}
__declspec(noinline) static void invoke(unsigned char*mem,U k,U precision,U extra,bool baseline){
 static const U sites[]={0x47e95,0x47eb2,0x4b982,0x4b98d,0x4820f,0x47df3,0x47e24,0xb2ed0};
 resource={};resource.manager=addr(manager);resource.status=0;resource.iteration=17;resource.owner=addr(&reservation);resource.maxiter=0;resource.maxdepth=0xffffffff;resource.result=0x12345678;
 memset(nav,0,sizeof(nav));nav[0x38/4]=0x11111111;nav[0x3c/4]=addr(primary);nav[0x48/4]=0x22222222;nav[0x4c/4]=1;nav[0x50/4]=5;nav[0x54/4]=6;nav[0x88/4]=0x33333333;goalnode[4]=extra?3:1;
 reg_eax=addr(&resource);reg_ecx=addr(&resource);reg_esi=addr(&resource);reg_edi=addr(list);reg_ebp=addr(primary);
 if(k==0||k==1){reg_esi=addr(&resource);reg_edi=addr(startnode);}
 if(k==2||k==3){reg_esi=addr(engine);}
 if(k==4){U pc=((precision==0?0:precision==2?2:4)+extra)%5;resource.result=roots[pc];reg_esi=4;reg_ecx=resource.result;}
 if(k==7){reg_ecx=addr(nav);reg_eax=2;}
 release_token=k<2?addr(goalnode):addr(&reservation)+extra*4;kind_now=k+1;entry=addr(mem)+sites[k];expected_pc=addr(mem)+0x4b98d;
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
 // XOR in reset leaves AF undefined; ignore only AF and fixed/reserved bits.
 snapshot[8]&=0x00000ed5u;
 
 if(baseline)memcpy(expected[k][precision][extra],snapshot,sizeof(snapshot));
 else if(memcmp(expected[k][precision][extra],snapshot,sizeof(snapshot))){if(!wrong_gp){std::cerr<<"mismatch kind "<<k<<" p "<<precision<<" x "<<extra;for(U i=0;i<9;++i)std::cerr<<" "<<std::hex<<expected[k][precision][extra][i]<<":"<<snapshot[i];std::cerr<<std::endl;}++wrong_gp;}
 if(k==2&&(resource.status!=2||resource.iteration!=18))++wrong_state;
 if(k==6&&resource.status!=0)++wrong_state;
 if(k==7&&snapshot[1]!=addr(nav))++wrong_state;
 if(k==5&&bool(snapshot[8]&0x40)!=(extra==0))++wrong_state;
}
int main(int argc,char**argv){
 if(argc!=3)return 2;double seconds=std::stod(argv[2]);
 auto*mem=static_cast<unsigned char*>(VirtualAlloc(nullptr,0x100000,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE));if(!mem)return 3;
 memset(mem,0xcc,0x100000);engine[0]=0x77777777;engine[1]=addr(vec);engine[2]=addr(vec+2);engine[3]=addr(vec+2);engine[8]=123;primary[0x34/4]=addr(engine);list[0]=0x10203040;list[2]=1;
 const U sites[]={0x47e95,0x47eb2,0x4b982,0x4b98d,0x4820f,0x47df3,0x47e24,0xb2ed0};
 const std::vector<std::vector<unsigned char>>original={{0x8b,0x4f,0x10,0x8b,0x44,0x24,0x14},{0xc7,6,1,0,0,0},{0x83,0xec,8,0xdd,0x1c,0x24},{0x8b,7,0x8b,0x4e,0x20},{0x51,0x8b,0x4c,0x24,0x30},{0x8b,0x50,0x1c,0x3b,0x54,0x24,0x14},{0xc7,6,0,0,0,0},{0x51,0x53,0x55,0x56,0x8b,0xf1}};
 for(U k=0;k<8;++k){Code c(sites[k]);c.b=original[k];if(k==2){c.call(0x4b4e0);c.put(mem);continue;}c.tail();c.put(mem);}
 Code target(0x4b4e0);target.bytes({0xb8});target.u32(addr(reinterpret_cast<void*>(&advance)));target.bytes({0xff,0xe0});target.put(mem);
 tree[0x68/4]=2;tree[0x80/4]=addr(rows);tree[0x90/4]=addr(neighbors);rows[0]=0x12340205;rows[1]=0;rows[5]=0xabcd0302;rows[6]=5;
 manager[0]=addr(tree);manager[1]=addr(goalnode);manager[0x38/4]=addr(costobject);manager[0x2c/4]=0x11112222;manager[0x30/4]=0x33334444;manager[0x34/4]=0x55556666;
 cost[2]=0x3f400000;cost[3]=0x3fc00000;for(U i=0;i<4;++i)costvec[i]=addr(cost+i);costobject[1]=addr(costvec);
 startnode[4]=0;startnode[8]=0x3f800000;startnode[9]=0x40000000;startnode[10]=0x40400000;goalnode[8]=0x40800000;goalnode[9]=0x40a00000;goalnode[10]=0x40c00000;
 for(U c=0;c<5;++c){U n=c==0?3:c==1?0:c==2?201:c==3?202:3;roots[c]=n?addr(nodes[c][n-1]):0;for(U i=0;i<n;++i){U*r=nodes[c][i];r[0]=0x10000000+c*1000+i;r[1]=0x20000000+i;r[2]=i?addr(nodes[c][i-1]):c==4?addr(nodes[c][n-1]):0;r[3]=0x30000000+i;r[4]=i%2;r[5]=0x3f800000+i;r[6]=0x40000000+i;r[7]=i;r[8]=0x40400000+i;r[9]=0x40800000+i;r[10]=0x40a00000+i;}}
 FlushInstructionCache(GetCurrentProcess(),mem,0x100000);
 for(U p:{0u,2u,3u})for(U x:{0u,1u})for(U k=0;k<8;++k)invoke(mem,k,p,x,true);
 FILETIME a,b,c,d;GetProcessTimes(GetCurrentProcess(),&a,&b,&c,&d);uint64_t ticks=(uint64_t(a.dwHighDateTime)<<32)|a.dwLowDateTime;
 std::cout<<"{\"pid\":"<<GetCurrentProcessId()<<",\"creation_ticks\":"<<ticks<<",\"module_base\":"<<addr(mem)<<",\"resource\":"<<addr(&resource)<<",\"engine\":"<<addr(engine)<<",\"primary\":"<<addr(primary)<<",\"list\":"<<addr(list)<<",\"nav\":"<<addr(nav)<<",\"reservation\":"<<addr(&reservation)<<",\"tree\":"<<addr(tree)<<",\"rows\":"<<addr(rows)<<",\"neighbors\":"<<addr(neighbors)<<",\"manager\":"<<addr(manager)<<",\"costobject\":"<<addr(costobject)<<",\"native_sp\":"<<(snapshot[3]+20)<<",\"nodes\":"<<addr(nodes)<<",\"roots\":["<<roots[0]<<","<<roots[1]<<","<<roots[2]<<","<<roots[3]<<","<<roots[4]<<"]}"<<std::endl;
 uint64_t cycles=0;auto start=std::chrono::steady_clock::now();while(std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count()<seconds){for(U p:{0u,2u,3u})for(U x:{0u,1u})for(U k=0;k<8;++k)invoke(mem,k,p,x,false);++cycles;Sleep(1);}
 std::ofstream out(argv[1]);out<<"{\"cycles\":"<<cycles<<",\"calls\":"<<calls<<",\"wrong_gp\":"<<wrong_gp<<",\"wrong_fp\":"<<wrong_fp<<",\"wrong_pc\":"<<wrong_pc<<",\"wrong_args\":"<<wrong_args<<",\"wrong_state\":"<<wrong_state<<"}\n";
 VirtualFree(mem,0,MEM_RELEASE);return(wrong_gp||wrong_fp||wrong_pc||wrong_args||wrong_state)?4:0;
}





