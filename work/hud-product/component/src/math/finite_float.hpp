#pragma once
#include <cstdint>
#include <cstring>
#include <limits>
namespace hudmath {
static_assert(sizeof(float)==sizeof(uint32_t)&&std::numeric_limits<float>::is_iec559&&
              std::numeric_limits<float>::radix==2&&std::numeric_limits<float>::digits==24,
              "HUD finite checks require IEEE binary32");
// Preserve the finite/nonfinite decision without classifying zero, subnormal,
// normal, infinity and each NaN subtype. memcpy preserves signaling NaN bits
// and avoids floating-point arithmetic or a type-punned load.
inline bool finiteFloat(float value)noexcept {
 uint32_t bits;std::memcpy(&bits,&value,sizeof bits);
 return (bits&0x7f800000u)!=0x7f800000u;
}
}
