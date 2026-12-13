#include <stdint.h>
#include <stdio.h>
#include "ai_bridge_identity_contract.hpp"
#include "ai_bridge_identity.generated.hpp"
using bf2oe_ai_identity::Identity;
static const uint8_t old004eSha256[32]={
    0x00,0x4e,0x74,0x1d,0x33,0xc4,0x52,0xbe,0x91,0xeb,0x0a,0x23,0x20,0xc2,0x18,0xb1,
    0x68,0x01,0x3e,0x0b,0xbe,0x07,0x58,0x20,0x12,0xad,0x6a,0x54,0xfb,0x48,0xd2,0x91};
static const uint8_t r5Sha256[32]={BF2OE_AI_BRIDGE_SHA256_BYTES};
int main(){
    const Identity r5={BF2OE_AI_BRIDGE_FILE_BYTES,{BF2OE_AI_BRIDGE_SHA256_BYTES},BF2OE_AI_BRIDGE_INIT_RVA,BF2OE_AI_BRIDGE_DEINIT_RVA};
    if(!bf2oe_ai_identity::matches_size(r5,BF2OE_AI_BRIDGE_FILE_BYTES))return 1;
    if(!bf2oe_ai_identity::matches_digest(r5,r5Sha256))return 2;
    if(bf2oe_ai_identity::matches_size(r5,BF2OE_AI_BRIDGE_FILE_BYTES-1))return 3;
    if(bf2oe_ai_identity::matches_digest(r5,old004eSha256))return 4;
    const Identity oldMixed={BF2OE_AI_BRIDGE_FILE_BYTES,{
        0x00,0x4e,0x74,0x1d,0x33,0xc4,0x52,0xbe,0x91,0xeb,0x0a,0x23,0x20,0xc2,0x18,0xb1,
        0x68,0x01,0x3e,0x0b,0xbe,0x07,0x58,0x20,0x12,0xad,0x6a,0x54,0xfb,0x48,0xd2,0x91},BF2OE_AI_BRIDGE_INIT_RVA,BF2OE_AI_BRIDGE_DEINIT_RVA};
    if(!bf2oe_ai_identity::matches_size(oldMixed,BF2OE_AI_BRIDGE_FILE_BYTES))return 5;
    if(bf2oe_ai_identity::matches_digest(oldMixed,r5Sha256))return 6;
    puts("PASS native preflight: current size+SHA accepted; old SHA, mixed SHA, wrong size rejected");
    return 0;
}
