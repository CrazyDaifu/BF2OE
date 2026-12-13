#pragma once
#include "text_edge_effect.hpp"
#include <cstdint>

// A behavior contract for the Picture/Text/Bar paths only. No user resources,
// mod identifiers, node names, cross-frame cache, or callbacks are invoked.
namespace widepicture {
struct ColorEffectStamp {hudtextedge::ColorEffectStamp color;uint32_t setter,getter;};
template<class Read> bool captureColorEffect(uint32_t object,uint32_t exe,Read& read,ColorEffectStamp& out)noexcept {
 out={};if(!exe||exe>UINT32_MAX-0x3c2190)return false;
 hudtextedge::ColorEffectStamp color{};
 if(!hudtextedge::captureColorEffect(object,exe,read,color))return false;
 uint32_t setter=0,getter=0;
 if(!read(color.vptr+0x40,setter)||!read(color.vptr+0x44,getter)||
    setter!=exe+0x3c2190||getter!=exe+0x2b5900)return false;
 out.color=color;out.setter=setter;out.getter=getter;return true;
}
template<class Read> bool verifyColorEffect(const ColorEffectStamp& expected,Read& read)noexcept {
 if(!hudtextedge::verifyColorEffect(expected.color,read))return false;
 uint32_t setter=0,getter=0;
 return read(expected.color.vptr+0x40,setter)&&setter==expected.setter&&
        read(expected.color.vptr+0x44,getter)&&getter==expected.getter;
}
}
