#pragma once
#include "ads_identity_lock.hpp"
#include "region_selection.hpp"

namespace bf2oe_xm4_sort {
constexpr unsigned Vertices=16,Primitives=12,IndexCount=Primitives*3,Variants=8;
struct Scope {
    uintptr_t geometry=0,material=0,instance=0;
    uint32_t rangeBase=0;
    bool operator==(const Scope& other)const {
        return geometry&&geometry==other.geometry&&material==other.material&&
            instance==other.instance&&rangeBase==other.rangeBase;
    }
};
struct History {
    bf2oe_ads_lock::State::Key key{};
    Scope scope{};
    uintptr_t texture=0;
    bf2oe_region::Bounds footprint{};
    bool matches(const bf2oe_ads_lock::State::Key& current,const Scope& draw,uintptr_t boundTexture)const {
        return texture&&texture==boundTexture&&scope==draw&&bf2oe_ads_lock::only_first_index_differs(current,key);
    }
};
}
