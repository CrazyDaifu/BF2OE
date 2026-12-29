#pragma once
#include <cstdint>

namespace bf2oe_world_heat {
// Numeric identities only. No retained native pointers or prior-frame pixels.
struct SoldierSample {
    uintptr_t actor=0;
    uint32_t serial=0;
    bool down=false;
};

class SoldierCooling {
    struct Track {
        uintptr_t actor=0;
        uint32_t serial=0, lastLive=0, start=0, team=0;
        bool cooling=false;
    };
    Track tracks[128][2]{};
public:
    // 0 = fully hot, 255 = cold. A new corpse never lights up on first ADS.
    unsigned cold(const SoldierSample& sample,uint32_t now,unsigned localTeam=0) noexcept {
        if(!sample.actor)return 0; // unknown layout or non-infantry
        auto& pair=tracks[((sample.actor>>5)^(sample.serial*37u))&127];
        Track* target=nullptr;
        for(auto& t:pair)
            if(t.actor==sample.actor&&t.serial==sample.serial){target=&t;break;}
        if(!sample.down){
            if(!target)target=!pair[0].actor||(pair[1].actor&&
                now-pair[0].lastLive>=now-pair[1].lastLive)?&pair[0]:&pair[1];
            *target={sample.actor,sample.serial,now,0,localTeam,false};
            return 0;
        }
        if(!target||localTeam!=target->team)return 255;
        if(!target->cooling){
            if(now-target->lastLive>500u)return 255;
            target->cooling=true;
            target->start=now;
        }
        const uint32_t elapsed=now-target->start;
        if(elapsed>=1200u)return 255;
        const float t=float(elapsed)/1200.f;
        return unsigned(255.f*t*t*(3.f-2.f*t)+.5f);
    }
};
}
