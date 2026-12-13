#pragma once
#include <cstdint>
#include <cstddef>
// UNBUILT experiment: display-only, after full-resolution selection and scaling.
namespace bf2oe_display_mask {
constexpr uint32_t DefaultDivisor=2;
inline bool valid_divisor(uint32_t value) { return value==1||value==2||value==4; }
inline uint32_t sanitize_divisor(int64_t value) {
    return value==1||value==2||value==4?uint32_t(value):DefaultDivisor;
}
inline uint32_t extent(uint32_t full,uint32_t divisor=DefaultDivisor) {
    divisor=sanitize_divisor(divisor);
    return full/divisor+(full%divisor!=0);
}
// Include every source pixel whose center can map into this normalized POINT
// texel, plus fractional-boundary support. This deliberately erodes edges.
inline uint32_t begin(uint32_t cell,uint32_t full,uint32_t reducedExtent) {
    return uint32_t(uint64_t(cell)*full/reducedExtent);
}
inline uint32_t end(uint32_t cell,uint32_t full,uint32_t reducedExtent) {
    return uint32_t((uint64_t(cell+1)*full+reducedExtent-1)/reducedExtent);
}
inline bool covered(const uint8_t* pixels,uint32_t width,uint32_t height,
                    uint32_t x,uint32_t y,uint32_t divisor=DefaultDivisor) {
    const uint32_t dw=extent(width,divisor),dh=extent(height,divisor);
    if(!pixels||!dw||!dh||x>=dw||y>=dh)return false;
    for(uint32_t sy=begin(y,height,dh);sy<end(y,height,dh);++sy)
        for(uint32_t sx=begin(x,width,dw);sx<end(x,width,dw);++sx)
            if(pixels[size_t(sy)*width+sx]!=1)return false;
    return true;
}
}
