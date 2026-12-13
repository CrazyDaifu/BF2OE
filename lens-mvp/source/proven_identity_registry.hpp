#pragma once
#include <array>
#include <cstdint>
namespace bf2oe_proven_identity {
using Key=std::array<std::uint32_t,37>;
// This stores exact previously successful identities, NOT a screen mask or an
// authorization ticket. Caller owns COM pins/material metadata per matching slot,
// clears them on owner/domain/ADS/reset invalidation, and captures current pixels.
struct Registry {
    static constexpr unsigned Capacity=4;
    struct Slot {Key key{};bool used=false;unsigned age=0;};
    std::array<Slot,Capacity> slots{};
    void clear(){*this=Registry{};}
    void erase(unsigned slot){if(slot<Capacity)slots[slot]=Slot{};}
    int find(const Key& key) const {
        for(unsigned i=0;i<Capacity;++i)if(slots[i].used&&slots[i].key==key)return int(i);
        return -1;
    }
    // No mutation: caller may prepare new COM references before replacing a slot.
    unsigned slot_for(const Key& key) const {
        const int found=find(key);if(found>=0)return unsigned(found);
        for(unsigned i=0;i<Capacity;++i)if(!slots[i].used)return i;
        unsigned oldest=0;for(unsigned i=1;i<Capacity;++i)if(slots[i].age>slots[oldest].age)oldest=i;
        return oldest;
    }
    // Call only after a successful current composite and successful pin setup.
    // Lookup/failed attempts/pending identities do not change LRU age.
    bool commit(unsigned slot,const Key& key){
        if(slot>=Capacity||slot!=slot_for(key))return false;
        std::array<unsigned,Capacity> ages{};
        for(unsigned i=0;i<Capacity;++i)ages[i]=slots[i].age;
        for(unsigned i=0;i<Capacity;++i)if(i!=slot&&slots[i].used){
            unsigned rank=1;
            for(unsigned j=0;j<Capacity;++j)if(j!=slot&&j!=i&&slots[j].used&&
                (ages[j]<ages[i]||(ages[j]==ages[i]&&j<i)))++rank;
            slots[i].age=rank;
        }
        slots[slot].key=key;slots[slot].used=true;slots[slot].age=0;return true;
    }
};
}
