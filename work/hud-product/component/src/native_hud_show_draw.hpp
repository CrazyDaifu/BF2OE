#pragma once
#include <cstdint>

namespace hudnative {
constexpr uint32_t ShowDrawSlotRva=0x5386c8u+0x54u;
constexpr uint32_t ShowDrawEntryRva=0x435df0u;

// Only layout/proof reads use the original identity. Actual draw calls,
// patching, and diagnostics of the physical address retain the live slot.
template<class Resolve> void normalizeShowDraw(uint32_t exe,uint32_t address,uint32_t& draw,Resolve&& resolve)noexcept {
 if(!exe||exe>UINT32_MAX-ShowDrawSlotRva||address!=exe+ShowDrawSlotRva)return;
 const uint32_t original=exe+ShowDrawEntryRva;
 if(draw&&draw!=original&&resolve(exe,draw)==original)draw=original;
}
}
