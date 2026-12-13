#pragma once
#include <cstdint>

// The native color effect is a behavior contract, not an object type or MOD
// identity: its Text and Picture methods only adjust color and continue the
// native context chain. Other effect methods are not covered by this proof.
namespace hudtextedge {
struct ColorEffectStamp {uint32_t object,vptr,text,picture;};
template<class Read> bool captureColorEffect(uint32_t object,uint32_t exe,Read& read,ColorEffectStamp& out)noexcept {
 out={};if(!object||object>UINT32_MAX-3||!exe||exe>UINT32_MAX-0x3c22c0)return false;
 uint32_t vptr=0,text=0,picture=0;
 if(!read(object,vptr)||!vptr||vptr>UINT32_MAX-0x53||!read(vptr+0x4c,text)||!read(vptr+0x50,picture)||
    text!=exe+0x3c21f0||picture!=exe+0x3c22c0)return false;
 out={object,vptr,text,picture};return true;
}
template<class Read> bool verifyColorEffect(const ColorEffectStamp& expected,Read& read)noexcept {
 if(!expected.object||!expected.vptr||expected.object>UINT32_MAX-3||expected.vptr>UINT32_MAX-0x53)return false;
 uint32_t vptr=0,text=0,picture=0;
 return read(expected.object,vptr)&&vptr==expected.vptr&&read(vptr+0x4c,text)&&text==expected.text&&
        read(vptr+0x50,picture)&&picture==expected.picture;
}
}
