#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <vector>
#include <iostream>
#include <fstream>
#include <chrono>
#include <string>
static uint32_t ptr(const void*p){return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(p));}
static uint32_t wrong=0,leafcalls=0;
static uint32_t expectedpc=0;
__declspec(naked) static void leaf(){__asm {
 inc leafcalls
 push eax
 mov eax,[esp+4]
 cmp eax,expectedpc
 je pc_ok
 inc wrong
 pc_ok: pop eax
 cmp dword ptr [ecx],0x3f800000
 jne bad
 cmp dword ptr [edx],0x40800000
 je args_ok
 bad: inc wrong
 args_ok:
 mov eax,[esp+12]
 mov dword ptr [eax],0x40e00000
 cmp dword ptr [esp+4],0
 je failure
 mov eax,[esp+8]
 mov dword ptr [eax],0x41000000
 mov eax,0xaabbcc01
 ret 12
 failure: mov eax,0xaabbcc00
 ret 12
}}
static void __cdecl check(uint32_t a,uint32_t b,uint32_t mode,uint32_t result){
 if(a!=(mode?0x41000000u:0x3f000000u)||b!=0x40e00000u||result!=(mode?0xaabbcc01u:0xaabbcc00u))++wrong;
}
struct Code {std::vector<unsigned char>b;uint32_t off;Code(uint32_t o):off(o){}
 void bytes(std::initializer_list<unsigned char>x){b.insert(b.end(),x);}void u32(uint32_t x){for(unsigned n=0;n<4;++n)b.push_back(static_cast<unsigned char>(x>>(8*n)));}
 void push(uint32_t x){bytes({0x68});u32(x);}void jump(uint32_t r){bytes({0xe9});u32(r-off-static_cast<uint32_t>(b.size())-4);}
 void local(unsigned char d,uint32_t x){bytes({0xc7,0x45,d});u32(x);}void put(unsigned char*m){memcpy(m+off,b.data(),b.size());}
};
using Fn=uint32_t(__cdecl*)(uint32_t);
static uint32_t invoke(Fn fn,uint32_t mode,uint32_t*bad){uint32_t answer=0,before=0,after=0;double result=0;double sentinel=3.25;unsigned short oldcw=0,newcw=(mode&1)?0x027f:0x037f,readcw=0;
 __asm {
 fnstcw oldcw
 fldcw newcw
 push ebx
 push esi
 push edi
 mov ebx,0x11223344
 mov esi,0x55667788
 mov edi,0x12345678
 fld qword ptr sentinel
 mov before,esp
 push mode
 call fn
 add esp,4
 mov answer,eax
 mov after,esp
 fstp qword ptr result
 fnstcw readcw
 cmp ebx,0x11223344
 jne badgp
 cmp esi,0x55667788
 jne badgp
 cmp edi,0x12345678
 je okay
 badgp: mov eax,bad
 inc dword ptr [eax]
 okay: pop edi
 pop esi
 pop ebx
 fldcw oldcw
 }
 if(before!=after||result!=sentinel||readcw!=newcw)++*bad;return answer;}
int main(int argc,char**argv){if(argc!=3)return 2;const double seconds=std::stod(argv[2]);constexpr uint32_t size=0x420000;
 auto mem=static_cast<unsigned char*>(VirtualAlloc(nullptr,size,MEM_RESERVE|MEM_COMMIT,PAGE_EXECUTE_READWRITE));if(!mem)return 3;memset(mem,0xcc,size);const uint32_t base=ptr(mem);expectedpc=base+0x321e2d;
 // Outer -> scan return is exact bound lineage, or a deliberately unmatched sibling.
 Code outer(0x1000);outer.bytes({0x55,0x8b,0xec,0xff,0x75,0x08});outer.jump(0x418b1a);outer.put(mem);
 Code outercall(0x418b1a);outercall.bytes({0xe8});outercall.u32(0x326f40u-0x418b1fu);outercall.bytes({0x8b,0xe5,0x5d,0xc3});outercall.put(mem);
 Code alternate(0x1100);alternate.bytes({0x55,0x8b,0xec,0xff,0x75,0x08,0xe8});alternate.u32(0x326f40-0x110b);alternate.bytes({0x8b,0xe5,0x5d,0xc3});alternate.put(mem);
 Code scan(0x326f40);scan.bytes({0x55,0x8b,0xec});for(int i=13;i>=0;--i){if(i==0)scan.bytes({0xff,0x75,0x08});else scan.push(i==7?0x40a00000u:i==8?0x40c00000u:0x40800000u);}scan.jump(0x3271c5);scan.put(mem);
 Code scancall(0x3271c5);scancall.bytes({0xe8});scancall.u32(0x321d40u-0x3271cau);scancall.bytes({0x8b,0xe5,0x5d,0xc2,0x04,0});scancall.put(mem);
 Code helper(0x321d40);helper.bytes({0x55,0x8b,0xec,0x83,0xec,0x40});helper.local(0xd0,0x3f800000);helper.local(0xd4,0x40000000);helper.local(0xd8,0x40400000);helper.local(0xfc,0x3f000000);helper.local(0xf8,0xbf000000);
 helper.bytes({0x8d,0x45,0xf8,0x50,0x8d,0x45,0xfc,0x50,0xff,0x75,0x08,0x8d,0x4d,0xd0,0x8d,0x55,0x20});helper.jump(0x321e28);helper.put(mem);
 Code call(0x321e28);call.bytes({0xe8,0xb3,0xf2,0xff,0xff,0x84,0xc0,0x74,0xd1,0xd9,0x45,0xfc});call.jump(0x2000);call.put(mem);
 Code failed(0x321e02);failed.jump(0x2100);failed.put(mem);
 Code success(0x2000);success.bytes({0xdd,0xd8});success.jump(0x2100);success.put(mem);
 Code finish(0x2100);finish.bytes({0x50,0x50,0xff,0x75,0x08,0xff,0x75,0xf8,0xff,0x75,0xfc,0xb8});finish.u32(ptr(reinterpret_cast<void*>(&check)));finish.bytes({0xff,0xd0,0x83,0xc4,0x10,0x58,0x8b,0xe5,0x5d,0xc2,0x38,0});finish.put(mem);
 Code target(0x3210e0);target.bytes({0xb8});target.u32(ptr(reinterpret_cast<void*>(&leaf)));target.bytes({0xff,0xe0});target.put(mem);FlushInstructionCache(GetCurrentProcess(),mem,size);
 FILETIME a,b,c,d;GetProcessTimes(GetCurrentProcess(),&a,&b,&c,&d);const uint64_t ticks=(uint64_t(a.dwHighDateTime)<<32)|a.dwLowDateTime;
 std::cout<<"{\"pid\":"<<GetCurrentProcessId()<<",\"creation_ticks\":"<<ticks<<",\"module_base\":"<<base<<"}"<<std::endl;
 uint32_t bad=0;uint64_t calls=0,filtered=0;const auto start=std::chrono::steady_clock::now();while(std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count()<seconds){for(unsigned n=0;n<100;++n){const uint32_t mode=static_cast<uint32_t>(calls&1);const bool alt=(calls%3)==0;if(alt)++filtered;if(invoke(reinterpret_cast<Fn>(mem+(alt?0x1100:0x1000)),mode,&bad)!=(mode?0xaabbcc01u:0xaabbcc00u))++bad;++calls;}Sleep(1);}
 std::ofstream out(argv[1]);out<<"{\"calls\":"<<calls<<",\"filtered_calls\":"<<filtered<<",\"leaf_calls\":"<<leafcalls<<",\"wrong_inputs_outputs_pc\":"<<wrong<<",\"wrong_gp_stack_x87_cw_returns\":"<<bad<<"}";VirtualFree(mem,0,MEM_RELEASE);return(wrong||bad)?4:0;}

