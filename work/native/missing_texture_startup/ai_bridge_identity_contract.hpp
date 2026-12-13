#pragma once
#include <stdint.h>
namespace bf2oe_ai_identity {
struct Identity { uint32_t bytes; uint8_t digest[32]; uint32_t initRva,deinitRva; };
inline bool matches_size(const Identity& identity,uint32_t actualBytes) {
    return actualBytes==identity.bytes;
}
inline bool matches_digest(const Identity& identity,const uint8_t* actualDigest) {
    if(!actualDigest)return false;
    for(uint32_t i=0;i<32;++i)if(actualDigest[i]!=identity.digest[i])return false;
    return true;
}
}
