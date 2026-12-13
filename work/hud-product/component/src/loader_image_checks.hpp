#pragma once
#include <stdint.h>
#include <stddef.h>
namespace hud_loader_checks {
inline bool Range(uint32_t offset,size_t length,size_t size){return offset<=size&&length<=size-offset;}
// Full mapped-image HIGHLOW operand is authoritative even when only part of its
// four bytes intersects the compared window. Never omit an intersecting byte.
inline bool ApplyHighlowSlice(const uint8_t* image,size_t imageSize,uint32_t windowRva,
 size_t windowLength,uint32_t operandRva,uint32_t delta,uint8_t* expected,size_t expectedSize){
 if(!image||!expected||imageSize>UINT32_MAX||expectedSize!=windowLength||
    !Range(windowRva,windowLength,imageSize)||!Range(operandRva,4,imageSize))return false;
 uint32_t value=0;for(unsigned i=0;i<4;++i)value|=uint32_t(image[operandRva+i])<<(8*i);
 value+=delta; // PE32 HIGHLOW arithmetic intentionally wraps modulo 2^32.
 for(unsigned i=0;i<4;++i){uint32_t at=operandRva+i;
  if(at>=windowRva&&size_t(at-windowRva)<windowLength)expected[at-windowRva]=uint8_t(value>>(8*i));
 }
 return true;
}
inline bool MatchBytes(const uint8_t* expected,size_t expectedSize,const uint8_t* actual,size_t actualSize){
 if(!expected||!actual||expectedSize!=actualSize)return false;
 for(size_t i=0;i<expectedSize;++i)if(expected[i]!=actual[i])return false;
 return true;
}
// The caller must first prove same file/path, PE/exports and original game windows,
// then RPM the entire returned Status. Every byte (including padding) must be zero.
inline bool VirginStatus(const uint8_t* bytes,size_t length,uint32_t address,uint32_t moduleBase,uint32_t moduleSize){
 if(!bytes||!length||!moduleSize||moduleBase>UINT32_MAX-moduleSize||address<moduleBase||
    (address&3)||!Range(address-moduleBase,length,moduleSize))return false;
 for(size_t i=0;i<length;++i)if(bytes[i])return false;
 return true;
}
}
