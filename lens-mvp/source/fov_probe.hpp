#pragma once
#include <cstdint>
namespace bf2oe_fov_probe {
// Raw producer observation. Neither a camera-call serial nor a Player tick is a
// render-frame identity. The consumer must retain Unknown angle/projection facts.
struct Sample {
    std::uint32_t size=sizeof(Sample),ads=0,player=0,actor=0,weapon=0,zoom=0,level=0;
    std::uint32_t cameraCallSerial=0,cameraPlayer=0,cameraMatched=0;
    std::uint32_t setterSerial=0,setterCaller=0,setterMatched=0;
    std::uint32_t angleSemanticsKnown=0,renderFrameKnown=0,compensationApplied=0;
    float nativeDefault=0,nativeTarget=0,nativeCurrent=0,nativeRate=0;
    float setterTarget=0,setterDuration=0,cameraCurrent=0;
    std::uint32_t receiverSerial=0,receiver=0,receiverVptr=0,receiverSlot18=0;
    std::uint32_t receiverRawBits=0,receiverThread=0;
};
static_assert(sizeof(Sample)==116,"FOV raw sample ABI");
using Read=int(__cdecl*)(Sample*);
}
