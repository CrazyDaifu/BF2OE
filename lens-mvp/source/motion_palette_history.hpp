#pragma once
#include "motion_schedule_protocol.hpp"

// Separate request: never extend or reinterpret the legacy motion Snapshot.
namespace bf2oe_motion_palette {
constexpr unsigned ReadHistory=5, Capacity=4;
struct Entry {
    bf2oe_motion_schedule::Pose pose;
    uint32_t mesh, drops, update;
    uint32_t words[70][16];
    bool differs(const uint32_t* current) const {
        for(unsigned b=0;b<70;++b)for(unsigned i=0;i<16;++i)
            if(words[b][i]!=current[16*b+i])return true;
        return false;
    }
};
struct History {
    uint32_t count, newest;
    Entry entries[Capacity];
    void append(const bf2oe_motion_schedule::Snapshot& n,const uint32_t* palette,uint32_t drops) {
        const auto& h=n.hierarchy;
        if(!h.serial){count=0;return;}
        auto& e=entries[(h.serial-1)%Capacity];
        newest=h.serial;e.pose=h;e.mesh=n.mesh;e.drops=drops;
        const auto& u=n.update;
        e.update=u.epoch==h.epoch&&u.actor==h.actor&&u.weapon==h.weapon&&u.context==h.context&&
                 u.skeleton==h.skeleton&&u.thread==h.thread?u.serial:0;
        for(unsigned b=0;b<70;++b)for(unsigned i=0;i<16;++i)e.words[b][i]=palette[16*b+i];
        if(count<Capacity)++count;
    }
};
static_assert(sizeof(History)==18152,"x86 history layout");
}
