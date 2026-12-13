#pragma once
#include <stdint.h>
// Read-only role hint, not a mask, material, camera or FOV permission.
// Unknown/older producers return zero. No settings or Sample ABI is extended.
namespace bf2oe_mcx_optic {
constexpr int Request=38;
enum State : unsigned {Unknown=0,Base=1,Combined=2,Transition=3};
inline uint32_t encode(unsigned state){return state>=Base&&state<=Transition?0x4d430100u|state:0u;}
inline State decode(uint32_t word){return (word&~3u)==0x4d430100u&&(word&3u)?State(word&3u):Unknown;}
}
