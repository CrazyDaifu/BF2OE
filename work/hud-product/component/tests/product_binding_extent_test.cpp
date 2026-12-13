#include "../src/product_binding_core.hpp"
#include <cassert>
#include <cstring>
#include <vector>
using namespace hud_product;
struct Memory {
 std::vector<uint8_t> bytes;uint32_t lastError=0;
 bool operator()(uint32_t address,void* out,uint32_t count){if(address<0x400000||uint64_t(address-0x400000)+count>bytes.size())return false;memcpy(out,bytes.data()+address-0x400000,count);return true;}
};
static void w16(std::vector<uint8_t>& b,size_t p,uint16_t v){memcpy(b.data()+p,&v,2);}static void w32(std::vector<uint8_t>& b,size_t p,uint32_t v){memcpy(b.data()+p,&v,4);}
static void build(Memory& m,uint32_t size){m.bytes.assign(size,0);auto& b=m.bytes;b[0]='M';b[1]='Z';w32(b,60,0x80);size_t nt=0x80;w32(b,nt,0x4550);w16(b,nt+4,0x14c);w16(b,nt+6,2);w32(b,nt+8,0x12345678);w16(b,nt+20,224);
 size_t o=nt+24;w16(b,o,0x10b);w32(b,o+16,0x1100);w32(b,o+28,0x400000);w32(b,o+32,0x1000);w32(b,o+56,size);w32(b,o+60,0x400);
 size_t s=o+224;b[s]='.';memcpy(b.data()+s,".text",5);w32(b,s+8,0x1000);w32(b,s+12,0x1000);w32(b,s+16,0x1000);w32(b,s+20,0x400);w32(b,s+36,0x60000020);
 s+=40;memcpy(b.data()+s,".wfcfg",6);w32(b,s+8,size-0x2000);w32(b,s+12,0x2000);w32(b,s+16,size-0x2000);w32(b,s+20,0x1400);w32(b,s+36,0xe0000060);
 b[0x1100]=0xc3;w32(b,0x2200,0x32434642);w32(b,0x2204,133);w32(b,0x2200+660,2);
 memcpy(b.data()+0x2100,"BF2OEAIHOOKMETA1",16);uint32_t fields[]={0x31484941,1,80,0x400000,size,0x12345678,0x1100,0,2,0x400,224,0x2100};memcpy(b.data()+0x2110,fields,sizeof fields);for(unsigned i=0;i<32;++i)b[0x2140+i]=uint8_t(i+1);
}
static const uint8_t query[]={0xc3};static const Window windows[]={{0x1100,1,query,nullptr,0}};
static Binding binding={2,0x3000,0x400000,0x2200,676,133,660,0x1100,windows,1,0x12345678,0x1100,2,0x400,224,0x2100};
int main(){Memory m;InspectFailure failure{};build(m,0x3000);assert(Inspect(m,binding,0x400000,0x3000,true,&failure));build(m,0x4000);assert(Inspect(m,binding,0x400000,0x4000,true,&failure));
 auto bad=m;w32(bad.bytes,0x178+40+8,0x3000);assert(!Inspect(bad,binding,0x400000,0x4000,true,&failure));
 auto wrong=binding;wrong.timestamp++;assert(!Inspect(m,wrong,0x400000,0x4000,true,&failure));assert(!Inspect(m,binding,0x400000,0x3000,true,&failure)); // caller supplies actual loaded extent
 auto unsealed=m;unsealed.bytes[0x2140]=0;for(unsigned i=0;i<32;++i)unsealed.bytes[0x2140+i]=0;assert(!Inspect(unsealed,binding,0x400000,0x4000,true,&failure));
}