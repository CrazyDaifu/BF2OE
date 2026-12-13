#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <vector>
#include <iostream>
#include <fstream>
#include <chrono>
#include <string>
#include <intrin.h>
static uint32_t ptr(const void*p){return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(p));}
static uint32_t badbranch=0,badcall=0,badgp=0,badfp=0,nativepc=0,basevalues[3]={0x3f700001,0x3f700002,0x3f700003};
static uint32_t badsentinel=0,badprefix=0,badregister=0,firstcw=0,aftercw=0,firstsw=0,aftersw=0,firstftw=0,afterftw=0;
static uint64_t returnedbits=0,sentinelbits=0;
__declspec(align(16)) static unsigned char fpbefore[512]{},fpafter[512]{};
static uint32_t rawq(uint32_t node,uint32_t item,uint32_t i){return 0x3f000000+node*0x10000+item*0x1000+i;}
static uint32_t rawp(uint32_t node,uint32_t item,uint32_t i){return 0x40000000+node*0x10000+item*0x1000+i;}
static void __cdecl setup(uint32_t*f,uint32_t node,uint32_t ordinal){
 f[-16]=ordinal;f[-17]=0x11223344;f[-5]=0x3e800000;f[-4]=(node&1)?0x3f000000:0;
 for(uint32_t i=0;i<4;++i){f[-25+i]=rawq(node,ordinal,i);f[-29+i]=0x3f600000+i;}
 for(uint32_t i=0;i<3;++i)f[-14+i]=rawp(node,ordinal,i);
}
static void __cdecl item(uint32_t*f,uint32_t branch){
 if((f[-16]==0)!=(branch==0))++badbranch;
 for(unsigned i=0;i<4;++i)f[-11+i]=f[-25+i];
 for(unsigned i=0;i<3;++i)f[-3+i]=f[-14+i];
}
static void __cdecl base(uint32_t*f,uint32_t edx,uint32_t ecx){
 if(edx!=f[-10]||ecx!=f[-11])++badcall;
 for(unsigned i=0;i<4;++i)f[-11+i]=f[-29+i];
 for(unsigned i=0;i<3;++i)f[-3+i]=basevalues[i];
}
static void __fastcall output(uint32_t*q,uint32_t,uint32_t*destination){
 if(ptr(_ReturnAddress())!=nativepc)++badcall;
 auto f=q+11;const auto node=f[2];const auto count=1+node%3;
 if(ptr(destination)!=f[-6])++badcall;
 for(uint32_t i=0;i<4;++i){const auto expected=(node&1)?0x3f600000+i:rawq(node,count-1,i);if(q[i]!=expected)++badcall;destination[i]=q[i];}
 for(uint32_t i=0;i<3;++i){const auto expected=(node&1)?basevalues[i]:rawp(node,count-1,i);if(f[-3+i]!=expected)++badcall;}
}
struct Code {
 std::vector<unsigned char>b;uint32_t base,off;
 Code(uint32_t a,uint32_t o):base(a),off(o){}
 void bytes(std::initializer_list<unsigned char>x){b.insert(b.end(),x);}
 void u32(uint32_t x){for(unsigned n=0;n<4;++n)b.push_back(static_cast<unsigned char>(x>>(n*8)));}
 void push(uint32_t x){bytes({0x68});u32(x);}
 void jump(uint32_t r){bytes({0xe9});u32(r-off-static_cast<uint32_t>(b.size())-4);}
 void branch(unsigned char op,uint32_t r){bytes({0x0f,op});u32(r-off-static_cast<uint32_t>(b.size())-4);}
 void call(void*p){bytes({0xb8});u32(ptr(p));bytes({0xff,0xd0});}
 void put(unsigned char*m){memcpy(m+off,b.data(),b.size());}
};
using Blend=uint32_t(__cdecl*)(uint32_t,uint32_t*);
static void invoke(Blend fn,uint32_t node,bool empty){
 uint32_t before=0,after=0,answer=0,destination[4]{};const double sentinel=3.25;double returned=0;
 __asm {
  push ebx
  push esi
  push edi
  mov ebx,0x11223344
  mov esi,0x55667788
  mov edi,0x12345678
  cmp empty,0
  jne no_sentinel
  fld qword ptr sentinel
 no_sentinel:
  fxsave fpbefore
  mov before,esp
  lea eax,destination
  push eax
  push node
  call fn
  add esp,8
  mov answer,eax
  mov after,esp
  fxsave fpafter
  cmp empty,0
  jne after_pop
  fstp qword ptr returned
 after_pop:
  cmp ebx,0x11223344
  jne failed
  cmp esi,0x55667788
  jne failed
  cmp edi,0x12345678
  je okay
 failed:
  inc badgp
 okay:
  pop edi
  pop esi
  pop ebx
 }
 if(before!=after||answer!=1)++badgp;
 // Compare stored bits: do not introduce another floating comparison into
 // the checker around hand-managed x87 state.
 memcpy(&returnedbits,&returned,8);memcpy(&sentinelbits,&sentinel,8);
 if(!empty&&sentinelbits!=returnedbits){++badfp;++badsentinel;}
 if(memcmp(fpbefore,fpafter,5)!=0){++badfp;++badprefix;}
 for(unsigned i=0;i<8;++i)if(memcmp(fpbefore+32+i*16,fpafter+32+i*16,10)!=0){++badfp;++badregister;}
 firstcw=*reinterpret_cast<uint16_t*>(fpbefore);aftercw=*reinterpret_cast<uint16_t*>(fpafter);
 firstsw=*reinterpret_cast<uint16_t*>(fpbefore+2);aftersw=*reinterpret_cast<uint16_t*>(fpafter+2);firstftw=fpbefore[4];afterftw=fpafter[4];
}
int main(int argc,char**argv){
 if(argc<3||argc>4)return 2;const double seconds=std::stod(argv[2]);const bool empty=argc==4&&std::string(argv[3])=="empty";constexpr uint32_t size=0x400000;
 auto mem=static_cast<unsigned char*>(VirtualAlloc(nullptr,size,MEM_RESERVE|MEM_COMMIT,PAGE_EXECUTE_READWRITE));if(!mem)return 3;
 memset(mem,0xcc,size);const uint32_t module=ptr(mem);nativepc=module+0x3f5268;
 Code head(module,0x1000);head.bytes({0x55,0x8b,0xec,0x81,0xec,0x00,0x02,0,0,0x53,0x56,0x57,0x8b,0x7d,0x08,0xbb});head.u32(ptr(basevalues+2));head.bytes({0xc7,0x45,0xc0,0,0,0,0,0x8b,0x45,0x0c,0x89,0x45,0xe8});head.jump(0x1100);head.put(mem);
 Code prepare(module,0x1100);prepare.bytes({0xff,0x75,0xc0,0x57,0x55});prepare.call(reinterpret_cast<void*>(&setup));prepare.bytes({0x83,0xc4,0x0c});prepare.jump(0x3f5048);prepare.put(mem);
 Code entry(module,0x3f5048);entry.bytes({0x83,0x7d,0xc0,0x00,0x0f,0x8e,0x97,0,0,0});entry.jump(0x1200);entry.put(mem);
 Code first(module,0x3f50e9);first.push(0);first.bytes({0x55});first.call(reinterpret_cast<void*>(&item));first.bytes({0x83,0xc4,0x08});first.jump(0x1300);first.put(mem);
 Code later(module,0x1200);later.push(1);later.bytes({0x55});later.call(reinterpret_cast<void*>(&item));later.bytes({0x83,0xc4,0x08});later.jump(0x1300);later.put(mem);
 Code next(module,0x1300);next.bytes({0xff,0x45,0xc0,0x8b,0x45,0x08,0x31,0xd2,0xb9});next.u32(3);next.bytes({0xf7,0xf1,0x83,0xc2,0x01,0x39,0x55,0xc0});next.branch(0x8c,0x1100);next.bytes({0xf7,0xc7,0x01,0,0,0});next.branch(0x84,0x3f525c);next.jump(0x3f51af);next.put(mem);
 Code baseload(module,0x3f51af);baseload.bytes({0x8b,0x55,0xd8,0x8b,0x4d,0xd4,0x51,0x52,0x55});baseload.call(reinterpret_cast<void*>(&base));baseload.bytes({0x83,0xc4,0x0c});baseload.jump(0x3f525c);baseload.put(mem);
 Code final(module,0x3f525c);final.bytes({0x8b,0x45,0xe8,0x50,0x8d,0x4d,0xd4,0xe8});final.u32(0x1500u-0x3f5268u);final.jump(0x1800);final.put(mem);
 Code outcall(module,0x1500);outcall.bytes({0xb8});outcall.u32(ptr(reinterpret_cast<void*>(&output)));outcall.bytes({0xff,0xe0});outcall.put(mem);
 Code ret(module,0x1800);ret.bytes({0xb8,0x01,0,0,0,0x5f,0x5e,0x5b,0x8b,0xe5,0x5d,0xc3});ret.put(mem);
 FlushInstructionCache(GetCurrentProcess(),mem,size);
 FILETIME created,exited,kernel,user;GetProcessTimes(GetCurrentProcess(),&created,&exited,&kernel,&user);const uint64_t ticks=(uint64_t(created.dwHighDateTime)<<32)|created.dwLowDateTime;
 std::cout<<"{\"pid\":"<<GetCurrentProcessId()<<",\"creation_ticks\":"<<ticks<<",\"module_base\":"<<module<<"}"<<std::endl;
 uint64_t calls=0;const auto started=std::chrono::steady_clock::now();
 while(std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count()<seconds){for(unsigned i=0;i<12;++i){invoke(reinterpret_cast<Blend>(mem+0x1000),static_cast<uint32_t>(calls%6),empty);++calls;}Sleep(1);}
 std::ofstream out(argv[1]);out<<"{\"calls\":"<<calls<<",\"wrong_branch\":"<<badbranch<<",\"wrong_call_returnpc_output\":"<<badcall<<",\"wrong_gp_stack\":"<<badgp<<",\"wrong_x87\":"<<badfp<<",\"empty_fp\":"<<(empty?"true":"false")<<",\"bad_sentinel\":"<<badsentinel<<",\"bad_prefix\":"<<badprefix<<",\"bad_register\":"<<badregister<<",\"before_cw\":"<<firstcw<<",\"after_cw\":"<<aftercw<<",\"before_sw\":"<<firstsw<<",\"after_sw\":"<<aftersw<<",\"before_ftw\":"<<firstftw<<",\"after_ftw\":"<<afterftw<<"}\n";
 VirtualFree(mem,0,MEM_RELEASE);return(badbranch||badcall||badgp||badfp)?4:0;
}

