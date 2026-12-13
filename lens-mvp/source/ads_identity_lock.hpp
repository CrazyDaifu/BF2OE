#pragma once
#include <array>
#include <cstdint>
namespace bf2oe_ads_lock {
// A different sort range can request a fresh proof. Never reuse its sibling mask.
inline bool only_first_index_differs(const std::array<std::uint32_t,37>& a,const std::array<std::uint32_t,37>& b){
    if(a[12]==b[12])return false;
    for(unsigned i=0;i<37;++i)if(i!=12&&a[i]!=b[i])return false;
    return true;
}

// A K1 transparent sort occupies a whole triangle-list range. A partial
// overlap or a change to any other binding is still a competing draw.
inline bool legacy_sort_candidate(const std::array<std::uint32_t,37>& a,const std::array<std::uint32_t,37>& b){
    if(a[8]!=4u||!a[13]||!only_first_index_differs(a,b))return false;
    const auto distance=a[12]>b[12]?a[12]-b[12]:b[12]-a[12];
    return distance%(3ull*a[13])==0;
}

// Admission for a fresh proof only. Packed24 can express the same vertex
// origin with a different stream byte offset and signed BaseVertexIndex.
inline bool only_draw_range_differs(const std::array<std::uint32_t,37>& a,const std::array<std::uint32_t,37>& b){
    if(a[36]!=b[36]){
        const auto origin=[](const auto& key){
            return std::int64_t(key[36])+24*std::int64_t(static_cast<std::int32_t>(key[9]));
        };
        if(origin(a)!=origin(b))return false;
    }else if(a[9]==b[9]&&a[12]==b[12])return false;
    for(unsigned i=0;i<37;++i)if(i!=9&&i!=12&&i!=36&&a[i]!=b[i])return false;
    return true;
}

// The caller proves the current color target belongs to the main scene.
// Only the color surface and a previously allowed draw-range variant may differ.
inline bool color_target_reproof_matches(const std::array<std::uint32_t,37>& current,const std::array<std::uint32_t,37>& locked){
    if(!current[20]||!locked[20]||current[20]==locked[20]||!current[21])return false;
    auto updated=locked;
    updated[20]=current[20];
    return current==updated||only_draw_range_differs(current,updated);
}
struct State {
    using Key=std::array<std::uint32_t,37>;
    Key key{};bool active=false,seen=false;unsigned missing=0;
    static constexpr unsigned MissingLimit=8;
    void clear(){key={};active=seen=false;missing=0;}
    void acquire(const Key& value){key=value;active=seen=true;missing=0;}
    bool same_owner_domain(const Key& other)const{
        for(unsigned i=0;i<4;++i)if(key[i]!=other[i])return false;
        for(unsigned i=14;i<=26;++i)if(key[i]!=other[i])return false;
        for(unsigned i=30;i<=34;++i)if(key[i]!=other[i])return false;
        return true;
    }
    bool same_draw_args(const Key& other)const{for(unsigned i=8;i<=13;++i)if(key[i]!=other[i])return false;return true;}
    bool same_geometry(const Key& other)const{return same_draw_args(other)&&key[4]==other[4]&&key[5]==other[5]&&key[36]==other[36];}
    // Other passes may share geometry. Only exact current identity follows;
    // mismatches wait briefly, without rendering an old mask.
    bool match(const Key& other){
        if(!active)return false;
        for(unsigned i=0;i<4;++i)if(key[i]!=other[i]){clear();return false;}
        if(!same_geometry(other))return false;
        if(!same_owner_domain(other))return false;
        if(other==key){seen=true;missing=0;return true;}
        return false;
    }
    void end_frame(){if(active){if(seen)missing=0;else if(++missing>=MissingLimit)clear();}seen=false;}
};
}
