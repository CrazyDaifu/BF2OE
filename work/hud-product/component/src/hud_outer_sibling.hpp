#pragma once
#include "math/finite_float.hpp"
#include <cstdint>
#include <cstring>

namespace hudanchor {
struct HudOuterSibling {uint32_t node,vptr,draw,next,showAlpha;};

// Capture only the common native header. Each caller decides which callbacks
// and effect wrappers can prove traversal of its layout tree.
template<class Read> bool readHudOuterSibling(uint32_t node,Read& read,HudOuterSibling& link)noexcept {
 link={node,0,0,0,0};
 return read(node,link.vptr)&&link.vptr&&link.vptr<=UINT32_MAX-0x68u&&
  read(link.vptr+0x54u,link.draw)&&read(node+4u,link.next);
}

enum class HudShowAlpha { Unreadable, Invalid, Hidden, Visible };
template<class Read> HudShowAlpha readHudShowAlpha(uint32_t node,Read& read,uint32_t& bits,float& alpha)noexcept {
 if(!read(node+0x14u,bits))return HudShowAlpha::Unreadable;
 std::memcpy(&alpha,&bits,4);
 if(!hudmath::finiteFloat(alpha))return HudShowAlpha::Invalid;
 return alpha<=0.f?HudShowAlpha::Hidden:HudShowAlpha::Visible;
}
template<class Read> HudShowAlpha readHudOuterShowAlpha(HudOuterSibling& link,Read& read)noexcept {
 float alpha=0;
 return readHudShowAlpha(link.node,read,link.showAlpha,alpha);
}

template<class Read> bool sameHudOuterSibling(uint32_t exe,const HudOuterSibling& link,Read& read)noexcept {
 uint32_t again=0;
 return read(link.node,again)&&again==link.vptr&&read(link.vptr+0x54u,again)&&again==link.draw&&
  read(link.node+4u,again)&&again==link.next&&
  (link.draw!=exe+0x435df0u||(read(link.node+0x14u,again)&&again==link.showAlpha));
}
}
