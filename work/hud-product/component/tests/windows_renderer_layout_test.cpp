// Standalone x86 fixture. All reads and mutations use owned, non-executable memory.
#include "../src/preflight.hpp"
#include <cassert>
int main(){
 using namespace hud_preflight;
 const DWORD size=0x2d1000;
 auto image=static_cast<BYTE*>(VirtualAlloc(nullptr,size,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));
 assert(image);
 const DWORD base=reinterpret_cast<DWORD>(image);
 std::vector<CodeSection> sections={{0x1000,0x1d9894,IMAGE_SCN_MEM_EXECUTE}};
 auto accepted=[&]{return ResetLayoutMatches(GetCurrentProcess(),base,size,sections);};
 const BYTE stock[]={0x55,0x8b,0xec,0x81,0xec,0xf8,0,0,0,0x8b,0x41,0x0c,0x8b,0x10,0x56,0x83,0xc1,0x24,0x51,0x50,0xff,0x52,0x40};
 memcpy(image+0x9930,stock,sizeof stock);
 assert(accepted());
 const BYTE redirect[]={0xe8,0xb9,0x28,0x2c,0};
 memcpy(image+0x9942,redirect,sizeof redirect);
 assert(!accepted());
 // ShaderRedux V1 A4C4063E, image RVA 2cc200 through the final RET.
 const BYTE bridge[]={
  0x52,0x51,0x50,0x53,0x8b,0x5c,0x24,0x10,0x81,0xeb,0x47,0x99,0,0,0x83,0xbb,
  4,0xd0,0x2c,0,0,0x74,0x1e,0xff,0x74,0x24,4,0xff,0x93,0x0c,0xd0,0x2c,
  0,0xc7,0x83,0x14,0xd0,0x2c,0,0,0,0,0,0xc7,0x83,0x18,0xd0,0x2c,
  0,0,0,0,0,0x5b,0x58,0x59,0x5a,0x51,0x50,0xff,0x52,0x40,0xc3};
 memcpy(image+0x2cc200,bridge,sizeof bridge);
 sections.push_back({0x2cc000,0x38a,IMAGE_SCN_MEM_EXECUTE});
 assert(!accepted());
 sections.push_back({0x2cd000,0x20,IMAGE_SCN_MEM_READ|IMAGE_SCN_MEM_WRITE});
 assert(accepted());
 auto rejectChange=[&](DWORD offset){
  image[offset]^=1;assert(!accepted());image[offset]^=1;
 };
 for(unsigned i=0;i<sizeof stock;++i)rejectChange(0x9930+i);
 for(unsigned i=0;i<sizeof bridge;++i)rejectChange(0x2cc200+i);
 sections[1].characteristics=IMAGE_SCN_MEM_READ;assert(!accepted());
 sections[1].characteristics=IMAGE_SCN_MEM_EXECUTE;
 sections[2].characteristics=IMAGE_SCN_MEM_READ;assert(!accepted());
 VirtualFree(image,0,MEM_RELEASE);
 puts("PASS stock and ShaderRedux V1 Reset windows, redirected call, bridge and section guards");
 return 0;
}
