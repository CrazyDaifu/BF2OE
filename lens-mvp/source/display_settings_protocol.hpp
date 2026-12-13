#pragma once
namespace bf2oe_lens_display {
static const unsigned VersionTag=0x4c010000u;
static const unsigned DefaultPercent=25;
struct Parameters { unsigned divisor=2,percent=DefaultPercent; };
inline unsigned encode(unsigned mode,unsigned percent) {
    if(mode>2)mode=1;
    if(percent>100)percent=DefaultPercent;
    return VersionTag | (percent<<8) | (1u<<mode);
}
inline bool decode(unsigned raw,Parameters& p) {
    p=Parameters{};const unsigned d=raw&255u,t=(raw>>8)&255u;
    if((raw&0xffff0000u)!=VersionTag||(d!=1&&d!=2&&d!=4)||t>100)return false;
    p.divisor=d;p.percent=t;return true;
}
}
