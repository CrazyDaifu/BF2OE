#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>

namespace hudnative {
struct BarGeometry {
 uint32_t words[7];
 uint32_t value;
};
struct BarGeometryCheck {
 bool valid;
 uint32_t observed;
 bool readable;
};
inline constexpr uint32_t BarGeometryOffsets[7]={0x64,0x68,0x6c,0x70,0x74,0x8c,0x88};

// The callers verify the native Bar callback and code. With an integral
// parent, unit step and contained borders, the clamped fill and its rounding
// stay inside the authored rectangle in all four native orientations.
template<class Read> BarGeometryCheck readBarGeometry(uint32_t node,const float* parent,
 Read& read,BarGeometry& bar)noexcept {
 if(!parent||!node||node>UINT32_MAX-0x8f)return {false,0,false};
 for(unsigned i=0;i<7;++i)if(!read(node+BarGeometryOffsets[i],bar.words[i]))return {false,0,false};
 int32_t borders[4];std::memcpy(borders,bar.words,sizeof borders);
 for(unsigned i=0;i<4;++i)if(borders[i]<0)return {false,bar.words[i],true};
 if(bar.words[4]!=1)return {false,bar.words[4],true};
 if(bar.words[5]>3)return {false,bar.words[5],true};
 const uint32_t binding=bar.words[6];
 if(!binding||binding>UINT32_MAX-3)return {false,binding,true};
 if(!read(binding,bar.value))return {false,0,false};
 float value;std::memcpy(&value,&bar.value,sizeof value);
 if(!std::isfinite(value))return {false,bar.value,true};
 for(unsigned i=0;i<4;++i)if(!std::isfinite(parent[i])||std::fabs(parent[i])>1048576.f||
                              std::floor(parent[i])!=parent[i])return {false,0,false};
 if(parent[2]<0||parent[3]<0||double(borders[2])+borders[3]>parent[2]||
    double(borders[0])+borders[1]>parent[3])return {false,0,true};
 return {true,0,true};
}

template<class Read> bool sameBarGeometry(uint32_t node,const BarGeometry& bar,Read& read)noexcept {
 uint32_t word=0;
 for(unsigned i=0;i<7;++i)if(!read(node+BarGeometryOffsets[i],word)||word!=bar.words[i])return false;
 return read(bar.words[6],word)&&word==bar.value;
}
}
