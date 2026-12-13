#pragma once
#include "fullcanvas.hpp"
#include "../batch_core.hpp"
namespace hudapply {
inline bool acceptPlaneCapture(hud_batch::Core& core,bool readable)noexcept {
    if(!readable){core.batch.poisoned=true;core.ticket.valid=false;}
    return readable;
}
// A successfully captured production POSITION packet must not change before
// the upload. A mismatch is NOT simply 'not fullscreen': reject every policy.
inline bool verifyPlaneUpload(hud_batch::Core& core,bool captured,uint64_t generation,
    const hudcanvas::Plane& expected,bool readable,const hudcanvas::Plane& current)noexcept {
    if(!captured||generation!=core.batch.generation)return false;
    if(!readable||std::memcmp(&expected,&current,sizeof expected)!=0){
        core.batch.poisoned=true;core.ticket.valid=false;return false;
    }
    return true;
}
}
