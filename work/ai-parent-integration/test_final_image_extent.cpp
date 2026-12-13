#include "live_binding_core.hpp"
#include <cassert>
#include <cstring>
#include <vector>
using namespace bf2oe_live;
struct Memory {std::vector<unsigned char> bytes;void read(Module m,uintptr_t address,void* out,size_t n){if(address<m.base||address-m.base>m.bytes||n>m.bytes-(address-m.base))throw std::runtime_error("mapped read bounds");memcpy(out,bytes.data()+address-m.base,n);}};
static void w16(std::vector<unsigned char>& b,size_t p,uint16_t x){memcpy(b.data()+p,&x,2);}static void w32(std::vector<unsigned char>& b,size_t p,uint32_t x){memcpy(b.data()+p,&x,4);}
static const unsigned char code[]={0xc3};static const Window windows[]={{0x1100,code,1,nullptr,0}};
static const Image expected={0x3000,0x400000,windows,1,0x12345678,0x1100,2,0x400,224,0x2100};
static void build(Memory& m,uint32_t size){m.bytes.assign(0x4000,0);auto& b=m.bytes;b[0]='M';b[1]='Z';w32(b,60,0x80);size_t nt=0x80;w32(b,nt,0x4550);w16(b,nt+4,0x14c);w16(b,nt+6,2);w32(b,nt+8,0x12345678);w16(b,nt+20,224);
 size_t o=nt+24;w16(b,o,0x10b);w32(b,o+16,0x1100);w32(b,o+28,0x400000);w32(b,o+32,0x1000);w32(b,o+56,size);w32(b,o+60,0x400);
 size_t s=o+224;memcpy(b.data()+s,".text",5);w32(b,s+8,0x1000);w32(b,s+12,0x1000);w32(b,s+16,0x1000);w32(b,s+20,0x400);w32(b,s+36,0x60000020);
 s+=40;memcpy(b.data()+s,".wfcfg",6);w32(b,s+8,size-0x2000);w32(b,s+12,0x2000);w32(b,s+16,size-0x2000);w32(b,s+20,0x1400);w32(b,s+36,0xe0000060);b[0x1100]=0xc3;
 memcpy(b.data()+0x2100,"BF2OEAIHOOKMETA1",16);uint32_t fields[]={0x31484941,1,80,0x400000,size,0x12345678,0x1100,0,2,0x400,224,0x2100};memcpy(b.data()+0x2110,fields,sizeof fields);for(unsigned i=0;i<32;++i)b[0x2140+i]=uint8_t(i+1);}
static bool rejects(Memory& m,Module module,const Image& meta){try{image(m,module,meta,true);return false;}catch(const std::runtime_error&){return true;}}
int main(){Memory m;build(m,0x3000);image(m,{0x400000,0x3000},expected,true);build(m,0x4000);image(m,{0x400000,0x4000},expected,true);
 auto corrupt=m;w32(corrupt.bytes,0x178+40+8,0x3000);assert(rejects(corrupt,{0x400000,0x4000},expected));
 auto wrong=expected;wrong.timestamp++;assert(rejects(m,{0x400000,0x4000},wrong));
 wrong=expected;wrong.preferredBase=0x500000;assert(rejects(m,{0x400000,0x4000},wrong));
 assert(rejects(m,{0x400000,0x3000},expected));
 auto unsealed=m;memset(unsealed.bytes.data()+0x2140,0,32);assert(rejects(unsealed,{0x400000,0x4000},expected));
 auto noExec=m;w32(noExec.bytes,0x178+36,0x40000020);assert(rejects(noExec,{0x400000,0x4000},expected));}