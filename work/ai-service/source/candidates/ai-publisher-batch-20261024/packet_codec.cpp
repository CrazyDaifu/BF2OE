#include "packet_codec.hpp"
extern "C" __declspec(dllexport) uint32_t __cdecl pwb2_encode(const unsigned char* raw,uint32_t size,unsigned char* encoded,uint32_t capacity){
 try{auto b=packet_codec::encode(raw,size);if(b.size()>capacity)return 0;memcpy(encoded,b.data(),b.size());return static_cast<uint32_t>(b.size());}catch(...){return 0;}
}
extern "C" __declspec(dllexport) uint32_t __cdecl pwb2_decode(const unsigned char* encoded,uint32_t size,unsigned char* raw,uint32_t capacity){
 try{if(capacity!=packet_codec::SIZE)return 0;auto b=packet_codec::decode(encoded,size);memcpy(raw,b.data(),b.size());return static_cast<uint32_t>(b.size());}catch(...){return 0;}
}
