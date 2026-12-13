#pragma once
#include <cstdint>

namespace bf2oe_visual {
// Visual opacity only. Never changes a native FOV ticket or keeps old geometry
// alive. The caller must reset on owner/domain invalidation and missing draws.
struct Transition {
    bool initialized=false,entering=true;
    std::uint32_t started=0;
    float origin=0.f;
    void reset() noexcept {*this=Transition{};}
    float value(std::uint32_t now) const noexcept {
        if(!initialized)return 0.f;
        const float duration=entering?120.f:100.f;
        const float t=float(std::uint32_t(now-started))/duration;
        const float u=t>=1.f?1.f:t;
        const float smooth=u*u*(3.f-2.f*u);
        return origin+((entering?1.f:0.f)-origin)*smooth;
    }
    float sample(bool ads,std::uint32_t now) noexcept {
        if(!initialized){initialized=true;entering=ads;started=now;origin=0.f;}
        else if(entering!=ads){origin=value(now);entering=ads;started=now;}
        return value(now);
    }
    bool exit_live(std::uint32_t now) noexcept {
        if(!initialized)return false;
        sample(false,now);
        return std::uint32_t(now-started)<100u;
    }
};
}
