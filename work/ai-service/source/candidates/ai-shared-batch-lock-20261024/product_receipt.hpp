#pragma once
#include <cstdint>
#include <cstring>

// Versioned product-only extension. Existing 004E Control/dispatch ABI and
// the common QPC at E0 are unchanged. Fresh allocation, never hot mode toggle.
namespace bf2_product_receipt {
constexpr uint32_t ModeOffset=0x1800,ModeMagic=0x314D4941,Version=1;
constexpr uint32_t Magic=0x31435241,Size=1024;
struct Range {uint32_t source,destination,size;};
constexpr Range Local[]={{0,32,256},{0xD000,288,128},{0xD200,416,128},{0x4400,736,64}};
constexpr Range Cluster[]={{0,32,256},{0xCB408,544,128},{0xCB388,672,64}};
inline void word(unsigned char*out,uint32_t offset,uint32_t value){memcpy(out+offset,&value,4);}
template<class Copy> bool collect(unsigned char*out,uint32_t variant,uint32_t slot,
                                  uint32_t cookie,uint64_t nonce,Copy copy){
 memset(out,0,Size);
 word(out,0,Magic);word(out,4,Version);word(out,8,Size);word(out,12,variant);
 word(out,16,slot);word(out,20,cookie);memcpy(out+24,&nonce,8);
 if(variant==26){for(const auto&r:Local)if(!copy(out+r.destination,r.source,r.size))return false;}
 else if(variant==30){for(const auto&r:Cluster)if(!copy(out+r.destination,r.source,r.size))return false;}
 else return false;
 return true;
}
}
