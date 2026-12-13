#pragma once
#include "wide_picture_native_code.hpp"
#include "text_edge_native_verify.hpp"
#include <cstddef>
#include <cstdint>

namespace widepicture {
// Native PE32 bytes rather than a hash. HIGHLOW values are reconstructed
// from the frozen preferred image at the current module base.
template<std::size_t N,std::size_t R,class Read>
bool matchesWideNativeRange(uint32_t exe,uint32_t rva,const uint8_t (&bytes)[N],
                           const uint16_t (&relocs)[R],unsigned count,Read& read)noexcept {
 static_assert(N>=4,"native code range must hold a word");
 if(!exe||count>R||rva>UINT32_MAX-(N-1)||exe>UINT32_MAX-(rva+N-1))return false;
 for(unsigned k=0;k<count;++k){const std::size_t p=relocs[k];if(p+4>N)return false;
  uint32_t preferred=0;for(unsigned j=0;j<4;++j)preferred|=uint32_t(bytes[p+j])<<(8*j);
  if(preferred<0x400000u||exe>UINT32_MAX-(preferred-0x400000u))return false;
 }
 auto expected=[&](std::size_t at)noexcept {
  uint32_t word=0;
  for(unsigned j=0;j<4;++j){const std::size_t pos=at+j;uint8_t value=bytes[pos];
   for(unsigned k=0;k<count;++k){const std::size_t p=relocs[k];if(pos>=p&&pos<p+4){
    uint32_t preferred=0;for(unsigned q=0;q<4;++q)preferred|=uint32_t(bytes[p+q])<<(8*q);
    value=uint8_t((exe+(preferred-0x400000u))>>(8*(pos-p)));break;
   }}
   word|=uint32_t(value)<<(8*j);
  }
  return word;
 };
 uint32_t got=0;std::size_t at=0;
 for(;at+4<=N;at+=4)if(!read(exe+rva+uint32_t(at),got)||got!=expected(at))return false;
 if(at<N){at=N-4;if(!read(exe+rva+uint32_t(at),got)||got!=expected(at))return false;}
 return true;
}
template<class Read> bool verifyWideColorBarCode(uint32_t exe,Read& read)noexcept {
 using namespace nativecode;
 return hudtextedge::verifyNativeColorCode(exe,read)&&
  matchesWideNativeRange(exe,BarDrawRva,BarDrawBytes,BarDrawRelocs,BarDrawRelocCount,read)&&
  matchesWideNativeRange(exe,BarJumpRva,BarJumpBytes,BarJumpRelocs,BarJumpRelocCount,read)&&
  matchesWideNativeRange(exe,SetterRva,SetterBytes,SetterRelocs,SetterRelocCount,read)&&
  matchesWideNativeRange(exe,GetterRva,GetterBytes,GetterRelocs,GetterRelocCount,read);
}
}
