#pragma once
#include "math/finite_float.hpp"
#include <cstdint>
#include <cstring>

namespace hudnative {
struct Rect {float x,y,w,h;};
inline constexpr uint32_t TransformRectOffset=0x0cu;
inline constexpr uint32_t ParentRectSlot=0x10u;

inline bool finiteRect(const float* rect)noexcept {
 for(unsigned i=0;i<4;++i)if(!hudmath::finiteFloat(rect[i]))return false;
 return true;
}
inline bool isCenteredCanvas(const void* rectWords)noexcept {
 constexpr float canvas[4]={-400.f,-300.f,800.f,600.f};
 return rectWords&&std::memcmp(rectWords,canvas,sizeof canvas)==0;
}
template<class Read> bool readParentAddress(uint32_t frame,Read& read,uint32_t& address)noexcept {
 return frame&&frame<=UINT32_MAX-ParentRectSlot-3&&read(frame+ParentRectSlot,address)&&
  address&&address<=UINT32_MAX-19;
}
template<class Read> bool readParentRect(uint32_t address,Read& read,float* rect)noexcept {
 if(!address||address>UINT32_MAX-19||!rect)return false;
 for(unsigned i=0;i<5;++i){
  uint32_t word=0;
  if(!read(address+4*i,word))return false;
  std::memcpy(rect+i,&word,4);
 }
 return finiteRect(rect);
}
// Require the original stack argument and all five original words. Only the
// first four words represent coordinates. A failed read cannot certify them.
template<class Read> bool readOriginalHudParent(uint32_t frame,uint32_t storage,const float* expected,
                                                float* current,Read& read)noexcept {
 uint32_t address=0;
 return expected&&readParentAddress(frame,read,address)&&address==storage&&readParentRect(address,read,current)&&
  std::memcmp(current,expected,20)==0;
}
template<class Read> bool sameOriginalHudParent(uint32_t frame,uint32_t storage,const float* expected,Read& read)noexcept {
 float current[5];
 return readOriginalHudParent(frame,storage,expected,current,read);
}

// Native Transform::Draw adds the child origin to the parent origin and
// replaces the dimensions. Siblings still receive the original parent.
inline Rect composeTransform(const Rect& parent,const Rect& local)noexcept {
 return {parent.x+local.x,parent.y+local.y,local.w,local.h};
}
inline void composeTransform(float (&parent)[5],const Rect& local)noexcept {
 const auto composed=composeTransform({parent[0],parent[1],parent[2],parent[3]},local);
 parent[0]=composed.x;parent[1]=composed.y;parent[2]=composed.w;parent[3]=composed.h;
 // The fifth native parent word belongs to the caller and is forwarded as-is.
}

// The reader may also record every observed word. A caller still proves the
// node's Draw type, and decides which dimensions its geometry permits.
template<class Read> bool readTransformRect(uint32_t node,Read& read,Rect& rect,uint32_t* words=nullptr)noexcept {
 if(!node||node>UINT32_MAX-0x1bu)return false;
 float coords[4];
 for(unsigned i=0;i<4;++i){uint32_t bits=0;
  if(!read(node+TransformRectOffset+4*i,bits))return false;
  if(words)words[i]=bits;
  std::memcpy(&coords[i],&bits,4);
  if(!hudmath::finiteFloat(coords[i]))return false;
 }
 rect={coords[0],coords[1],coords[2],coords[3]};
 return true;
}
}
