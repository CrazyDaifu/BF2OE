#pragma once
#include "../src/text_edge_native_code.hpp"
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace testnativecolor {
template<class Memory,std::size_t N> void installRange(Memory& m,uint32_t exe,uint32_t rva,const uint8_t (&bytes)[N],bool relocated){
 uint8_t image[N];std::memcpy(image,bytes,N);
 if(relocated){const uint32_t value=exe+0x53c850;for(unsigned at:{0x2fu,0x4du,0x68u,0x83u})std::memcpy(image+at,&value,4);}
 auto put=[&](std::size_t at){uint32_t word=0;std::memcpy(&word,image+at,4);m.words[exe+rva+uint32_t(at)]=word;};
 std::size_t at=0;for(;at+4<=N;at+=4)put(at);if(at<N)put(N-4);
}
template<class Memory> void install(Memory& m,uint32_t exe){using namespace hudtextedge::nativecode;
 installRange(m,exe,TextRva,TextBytes,true);installRange(m,exe,PictureRva,PictureBytes,true);
 installRange(m,exe,WriterRva,WriterBytes,false);installRange(m,exe,TextDispatchRva,TextDispatchBytes,false);
 installRange(m,exe,PictureDispatchRva,PictureDispatchBytes,false);installRange(m,exe,TextChainRva,TextChainBytes,false);
 installRange(m,exe,PictureChainRva,PictureChainBytes,false);
}
}
