#pragma once
#include <array>
#include <cstdint>
#include <cmath>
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
// A sight/LOD change may replace the scene target and both draw spans
// together. Only schedule a centered proof on a confirmed scene surface.
inline bool disjoint_lod_ranges(const std::array<std::uint32_t,37>& current,
                             const std::array<std::uint32_t,37>& locked){
    if(!current[20]||!locked[20]||!current[21]||
       current[8]!=4||!current[4]||!current[5]||!current[6]||!current[7]||!current[35]||
       !current[11]||!locked[11]||!current[13]||!locked[13]||
       (current[11]==locked[11]&&current[13]==locked[13]))return false;
    for(unsigned i=0;i<37;++i)
        if(i!=9&&i!=11&&i!=12&&i!=13&&i!=20&&current[i]!=locked[i])return false;
    const auto before=[](const auto& a,const auto& b){
        return std::int64_t(std::int32_t(a[9]))+a[11]<=std::int64_t(std::int32_t(b[9]))&&
               std::uint64_t(a[12])+3ull*a[13]<=b[12];
    };
    return before(current,locked)||before(locked,current);
}
struct State {
    using Key=std::array<std::uint32_t,37>;
    Key key{};bool active=false,seen=false;unsigned missing=0;
    // Only successful composites set the reference. A target still in
    // motion must not become a reference for a different view.
    unsigned level=0;
    float settledTarget=0;
    static constexpr unsigned MissingLimit=8;
    void presented(unsigned currentLevel,float current,float target){
        level=currentLevel;
        settledTarget=current==target&&target>0.f&&std::isfinite(target)?target:0.f;
    }
    bool may_reprove_lod(const Key& incoming,unsigned currentLevel,float target) const {
        if(!active||seen||!level||!currentLevel)return false;
        // Without a surface/level switch, require both a missing original
        // draw and a new camera goal. A neighboring pane alone is insufficient.
        if(incoming[20]==key[20]&&level==currentLevel&&
           !(missing&&settledTarget>0.f&&target>0.f&&std::isfinite(target)&&
             (target<settledTarget*.99f||target>settledTarget*1.01f)))return false;
        return disjoint_lod_ranges(incoming,key);
    }
    void clear(){key={};active=seen=false;missing=level=0;settledTarget=0;}
    void acquire(const Key& value){key=value;active=seen=true;missing=level=0;settledTarget=0;}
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
