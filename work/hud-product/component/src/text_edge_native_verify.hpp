#pragma once
#include "text_edge_native_code.hpp"
#include <cstddef>
#include <cstdint>

namespace hudtextedge {
// Exact PE32 instruction bytes, never a hash. The four HIGHLOW operands in
// each color method address the same in-image value and must track exeBase.
// Word reads are bounded to each function's range, including the final tail.
template<std::size_t N> uint32_t expectedNativeWord(const uint8_t (&bytes)[N],std::size_t at,uint32_t exe,bool colorMethod)noexcept {
 static_assert(N>=4,"native code range must hold a word");
 const uint32_t relocated=exe+0x53c850;const std::size_t offsets[4]={0x2f,0x4d,0x68,0x83};
 uint32_t word=0;
 for(unsigned j=0;j<4;++j){const std::size_t byteIndex=at+j;uint8_t value=bytes[byteIndex];
  if(colorMethod)for(unsigned k=0;k<4;++k)if(byteIndex>=offsets[k]&&byteIndex<offsets[k]+4){value=uint8_t(relocated>>(8*(byteIndex-offsets[k])));break;}
  word|=uint32_t(value)<<(8*j);
 }
 return word;
}
template<std::size_t N,class Read> bool matchesNativeRange(uint32_t exe,uint32_t rva,const uint8_t (&bytes)[N],bool colorMethod,Read& read)noexcept {
 static_assert(N>=4,"native code range must hold a word");
 if(!exe||rva>UINT32_MAX-(N-1)||exe>UINT32_MAX-(rva+N-1))return false;
 uint32_t actual=0;std::size_t at=0;
 for(;at+4<=N;at+=4)if(!read(exe+rva+uint32_t(at),actual)||actual!=expectedNativeWord(bytes,at,exe,colorMethod))return false;
 if(at<N){at=N-4;if(!read(exe+rva+uint32_t(at),actual)||actual!=expectedNativeWord(bytes,at,exe,colorMethod))return false;}
 return true;
}
template<class Read> bool verifyNativeColorCode(uint32_t exe,Read& read)noexcept {
 using namespace nativecode;
 if(!exe||exe>UINT32_MAX-0x53c850)return false;
 return matchesNativeRange(exe,TextRva,TextBytes,true,read)&&matchesNativeRange(exe,PictureRva,PictureBytes,true,read)&&
  matchesNativeRange(exe,WriterRva,WriterBytes,false,read)&&matchesNativeRange(exe,TextDispatchRva,TextDispatchBytes,false,read)&&
  matchesNativeRange(exe,PictureDispatchRva,PictureDispatchBytes,false,read)&&matchesNativeRange(exe,TextChainRva,TextChainBytes,false,read)&&
  matchesNativeRange(exe,PictureChainRva,PictureChainBytes,false,read);
}
}
