#include "../src/loader_image_checks.hpp"
#include <cassert>
#include <vector>
#include <cstdio>
using namespace hud_loader_checks;
int main(){
 std::vector<uint8_t> image(32,0xa5);image[3]=0xfe;image[4]=0xff;image[5]=0xff;image[6]=0x10;
 auto check=[&](uint32_t rva,size_t len,const std::vector<uint8_t>& want){
  std::vector<uint8_t> out(image.begin()+rva,image.begin()+rva+len);
  assert(ApplyHighlowSlice(image.data(),image.size(),rva,len,3,3,out.data(),out.size()));
  assert(MatchBytes(out.data(),out.size(),want.data(),want.size()));
  auto bad=want;bad[0]^=1;assert(!MatchBytes(out.data(),out.size(),bad.data(),bad.size()));
  assert(!MatchBytes(out.data(),out.size(),want.data(),want.size()-1));
 };
 check(5,3,{0x00,0x11,0xa5}); // left partial: invisible lower bytes carry into visible bytes
 check(2,3,{0xa5,0x01,0x00}); // right partial
 check(2,6,{0xa5,0x01,0x00,0x00,0x11,0xa5}); // full operand
 check(10,2,{0xa5,0xa5}); // no intersection, operand still range-validated
 uint8_t out[4]={9,9,9,9};
 assert(!ApplyHighlowSlice(image.data(),image.size(),0xfffffffeu,4,3,3,out,4));
 assert(!ApplyHighlowSlice(image.data(),image.size(),0,4,0xfffffffeu,3,out,4));
 assert(!ApplyHighlowSlice(image.data(),image.size(),0,4,30,3,out,4));
 assert(!ApplyHighlowSlice(image.data(),image.size(),0,4,3,3,out,3));
 assert(out[0]==9&&out[3]==9); // invalid inputs do not partially modify expected
 if(sizeof(size_t)>4)assert(!ApplyHighlowSlice(image.data(),size_t(UINT32_MAX)+1,0,4,3,3,out,4));
 for(unsigned i=0;i<4;++i)image[i]=0xff;
 assert(ApplyHighlowSlice(image.data(),image.size(),0,4,0,2,out,4));assert(out[0]==1&&out[1]==0&&out[2]==0&&out[3]==0);
 // Entire uninitialized Status is required, not just its size/version prefix.
 std::vector<uint8_t> tx(276,0);const uint32_t base=0x10000000,sz=0x1000,at=base+0x100;
 assert(VirginStatus(tx.data(),tx.size(),at,base,sz));
 for(size_t i=0;i<tx.size();++i){tx[i]=1;assert(!VirginStatus(tx.data(),tx.size(),at,base,sz));tx[i]=0;}
 assert(!VirginStatus(tx.data(),tx.size(),base-4,base,sz));
 assert(!VirginStatus(tx.data(),tx.size(),base+sz-4,base,sz));
 assert(!VirginStatus(tx.data(),tx.size(),at+1,base,sz));
 assert(!VirginStatus(tx.data(),tx.size(),0xfffff100,0xfffff000,sz));
 assert(VirginStatus(tx.data(),tx.size(),base+sz-276,base,sz));
 puts("loader checks: left/right/full/no-overlap HIGHLOW, carry/wrap/bounds/bad bytes, entire-zero status/module bounds passed");
}
