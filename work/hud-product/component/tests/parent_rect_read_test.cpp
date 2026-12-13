#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../src/native_hud_rect.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <initializer_list>
#include "parent_rect_read.inc"
static unsigned checks=0;
static void fill(float* values,uint32_t word){for(unsigned i=0;i<5;++i)std::memcpy(values+i,&word,4);}
static uint32_t bits(float value){uint32_t word;std::memcpy(&word,&value,4);return word;}
int main(){
 SYSTEM_INFO si{};GetSystemInfo(&si);const SIZE_T page=si.dwPageSize;
 auto* memory=static_cast<BYTE*>(VirtualAlloc(nullptr,page*2,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));assert(memory);
 const DWORD address=reinterpret_cast<DWORD>(memory);float out[5];
 const uint32_t values[5]={0xc3c80000,0xc3960000,0x44480000,0x44160000,0xdeadbeef};
 std::memcpy(memory,values,sizeof values);fill(out,0xa5a5a5a5);
 assert(ReadParentRect(address,out)&&hudnative::finiteRect(out)&&hudnative::isCenteredCanvas(out));
 for(unsigned i=0;i<5;++i)assert(bits(out[i])==values[i]);++checks;
 // The fifth DWORD has never been a finiteness condition or converted value.
 for(uint32_t tail:{0u,0x7fc12345u,0x7f800000u,0xff800000u}){
  std::memcpy(memory+16,&tail,4);assert(ReadParentRect(address,out)&&hudnative::finiteRect(out)&&hudnative::isCenteredCanvas(out)&&bits(out[4])==tail);++checks;
 }
 for(unsigned bad=0;bad<4;++bad){
  std::memcpy(memory,values,sizeof values);const uint32_t nan=0x7fc12345;std::memcpy(memory+4*bad,&nan,4);
  assert(ReadParentRect(address,out)&&!hudnative::finiteRect(out)&&!hudnative::isCenteredCanvas(out)&&bits(out[bad])==nan);++checks;
 }
 DWORD prior=0;assert(VirtualProtect(memory+page,page,PAGE_NOACCESS,&prior));
 for(unsigned readable=1;readable<5;++readable){
  BYTE* source=memory+page-4*readable;std::memcpy(source,values,4*readable);fill(out,0xa5a5a5a5);
  assert(!ReadParentRect(reinterpret_cast<DWORD>(source),out));
  for(unsigned i=0;i<5;++i)assert(bits(out[i])==(i<readable?values[i]:0xa5a5a5a5));++checks;
 }
 fill(out,0xa5a5a5a5);assert(!ReadParentRect(address+static_cast<DWORD>(page),out));
 for(float value:out)assert(bits(value)==0xa5a5a5a5);++checks;
 fill(out,0xa5a5a5a5);assert(!ReadParentRect(0,out));
 for(float value:out)assert(bits(value)==0xa5a5a5a5);++checks;
 assert(VirtualFree(memory,0,MEM_RELEASE));
 std::printf("PARENT_RECT_READ_PASS %u production-helper cases; exact five DWORDs, tail preserved, first-four finite boundary, ordered partial output across four NOACCESS page splits, inaccessible/null\n",checks);
}
