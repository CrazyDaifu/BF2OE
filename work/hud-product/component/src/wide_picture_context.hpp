#pragma once
#include "text_edge_context.hpp"
#include "wide_picture_effect.hpp"
#include "wide_picture_native_verify.hpp"
#include <cstdint>

// The additional color-only context contract applies only to a complete
// Picture/Text/Bar group. Other groups keep the existing strict no-effect
// policy. All state is fresh and bounded; no callbacks are invoked.
namespace widepicture {
template<class Read> hudtextedge::ContextProof inspectContext(uint32_t frame,Read& read,uint32_t exe,
                                                              bool colorEligible,bool hasBar)noexcept {
 if(!colorEligible)return hudtextedge::inspectContext(frame,read);
 using hudtextedge::context_detail::Alpha;
 return hudtextedge::context_detail::inspect<ColorEffectStamp>(frame,read,Alpha::Opaque,
  [&](uint32_t effect,ColorEffectStamp& stamp)noexcept {return captureColorEffect(effect,exe,read,stamp);},
  [&](const ColorEffectStamp& stamp)noexcept {return verifyColorEffect(stamp,read);},
  [&]()noexcept {return hasBar?verifyWideColorBarCode(exe,read):hudtextedge::verifyNativeColorCode(exe,read);});
}
}
