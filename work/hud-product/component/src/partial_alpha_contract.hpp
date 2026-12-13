#pragma once
#include "native_predicate_code.hpp"
#include "wide_picture_effect.hpp"
#include "wide_picture_native_verify.hpp"
#include <cstdint>

// Experimental contract for 82c4e0 effects encountered during a partial Show.
// It establishes native method/code identity only; it does not invoke the
// effect, inspect texture pixels, or assert a final submitted draw.
namespace partialalpha {
enum class Kind : uint32_t { Invalid, Alpha, Color };
struct Effect {uint32_t object=0,vptr=0,slots[4]{};Kind kind=Kind::Invalid;};
template<class Read> bool capture(uint32_t object,uint32_t exe,Read& read,Effect& out)noexcept {
 out=Effect{};if(!object||object>UINT32_MAX-3||!exe||exe>UINT32_MAX-0x434f70u)return false;
 if(!read(object,out.vptr)||!out.vptr||out.vptr>UINT32_MAX-0x53u)return false;
 const uint32_t offsets[4]={0x40,0x44,0x4c,0x50};
 for(unsigned i=0;i<4;++i)if(!read(out.vptr+offsets[i],out.slots[i]))return false;
 using namespace fadepredicate_native;
 if(out.slots[0]==exe+AlphaSetterRva&&out.slots[1]==exe+AlphaGetterRva&&
    out.slots[2]==exe+AlphaTextRva&&out.slots[3]==exe+AlphaPictureRva)out.kind=Kind::Alpha;
 else if(out.slots[0]==exe+0x3c2190u&&out.slots[1]==exe+0x2b5900u&&
         out.slots[2]==exe+0x3c21f0u&&out.slots[3]==exe+0x3c22c0u)out.kind=Kind::Color;
 else return false;
 out.object=object;return true;
}
template<class Read> bool recheck(const Effect& e,Read& read)noexcept {
 uint32_t v=0;if(!e.object||!e.vptr||e.vptr>UINT32_MAX-0x53u||!read(e.object,v)||v!=e.vptr)return false;
 const uint32_t offsets[4]={0x40,0x44,0x4c,0x50};
 for(unsigned i=0;i<4;++i)if(!read(e.vptr+offsets[i],v)||v!=e.slots[i])return false;
 return true;
}
template<class Read> bool verifyPartialCode(uint32_t exe,bool hasBar,Read& read)noexcept {
 using namespace fadepredicate_native;
 return widepicture::matchesWideNativeRange(exe,ShowDrawRva,ShowDrawBytes,ShowDrawRelocs,ShowDrawRelocCount,read)&&
  widepicture::matchesWideNativeRange(exe,AlphaWrapperRva,AlphaWrapperBytes,AlphaWrapperRelocs,AlphaWrapperRelocCount,read)&&
  widepicture::matchesWideNativeRange(exe,SharedDrawRva,SharedDrawBytes,SharedDrawRelocs,SharedDrawRelocCount,read)&&
  widepicture::matchesWideNativeRange(exe,DefaultCallbackRva,DefaultCallbackBytes,DefaultCallbackRelocs,DefaultCallbackRelocCount,read)&&
  widepicture::matchesWideNativeRange(exe,AlphaTextRva,AlphaTextBytes,AlphaTextRelocs,AlphaTextRelocCount,read)&&
  widepicture::matchesWideNativeRange(exe,AlphaPictureRva,AlphaPictureBytes,AlphaPictureRelocs,AlphaPictureRelocCount,read)&&
  widepicture::matchesWideNativeRange(exe,AlphaSetterRva,AlphaSetterBytes,AlphaSetterRelocs,AlphaSetterRelocCount,read)&&
  widepicture::matchesWideNativeRange(exe,AlphaGetterRva,AlphaGetterBytes,AlphaGetterRelocs,AlphaGetterRelocCount,read)&&
  (hasBar?widepicture::verifyWideColorBarCode(exe,read):hudtextedge::verifyNativeColorCode(exe,read));
}
}
