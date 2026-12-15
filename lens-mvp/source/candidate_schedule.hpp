#pragma once
#include <array>
#include <cstdint>
#include "ads_identity_lock.hpp"
namespace bf2oe_candidate_schedule {
using Key=std::array<std::uint32_t,37>;
// The interim glass and the zoom LOD must belong to the same pinned mesh
// and renderer domain. Their programs, textures and draw ranges may differ.
inline bool same_zoom_domain(const Key& glass,const Key& zoom){
    if(!glass[0]||!glass[4]||!glass[5]||!glass[20]||!glass[21])return false;
    for(unsigned i=0;i<glass.size();++i){
        if(i==6||i==7||(i>=9&&i<=13)||(i>=27&&i<=29)||i==35)continue;
        if(glass[i]!=zoom[i])return false;
    }
    return std::uint64_t(glass[9])+glass[11]<=zoom[9];
}
inline bool glass_topology(const Key& glass,const Key& zoom){
    // Reject other transparent details sharing the buffers. A transition
    // mesh can draw the two faces together before the zoom LOD splits them.
    const bool single=glass[11]==zoom[11]&&glass[13]==zoom[13];
    const bool pair=glass[11]==2ull*zoom[11]&&glass[13]==2ull*zoom[13];
    return (single||pair)&&glass[11]&&glass[13];
}
// A transition draw can span both faces. The next LOD splits them
// into independent draws in the same pinned vertex and index buffers.
// This is permission to test the current pixels, never a mask or FOV ticket.
inline bool ring_counts(unsigned vertices,unsigned triangles){
    // A triangulated disk with n boundary vertices and r concentric rings.
    if(vertices<4||triangles<2||triangles>=2ull*(vertices-1))return false;
    const auto segments=2ull*(vertices-1)-triangles;
    if(segments<8||segments>128||(vertices-1)%segments)return false;
    const auto rings=(vertices-1)/segments;
    return rings>=2&&rings<=16;
}
inline bool aperture_counts(unsigned vertices,unsigned triangles){
    // Counts only shortlist likely glass. They cannot certify a lens.
    if(triangles<8||vertices<8||vertices>2049)return false;
    return vertices==triangles+2ull||vertices==triangles+1ull||
           ring_counts(vertices,triangles);
}
inline bool standalone_draw(const Key& key){
    return key[8]==4&&key[6]&&key[7]&&key[4]&&key[5]&&key[20]&&key[21]&&
           key[27]&&key[35]&&aperture_counts(key[11],key[13]);
}
inline bool paired_counts(unsigned vertices,unsigned triangles,const Key& glass){
    if(vertices<4||triangles<2)return false;
    if(glass[11]==2ull*vertices&&glass[13]==2ull*triangles)return true;
    // A simple fan can become a disk with concentric rings at higher LOD.
    // V=1+r*n, T=(2*r-1)*n. Counts only shortlist a draw for GPU proof.
    if(glass[11]!=glass[13]+2ull||glass[13]<8||vertices<=glass[11])return false;
    return ring_counts(vertices,triangles);
}
inline bool paired_lod(const Key& glass,const Key& zoom){
    return zoom[8]==4&&zoom[6]&&zoom[7]&&zoom[35]&&zoom[27]&&
        paired_counts(zoom[11],zoom[13],glass)&&same_zoom_domain(glass,zoom);
}
// Keep the last settled legacy view through its transparent sorting changes.
// A narrower native target can authorize a new proof, never a reused mask.
struct ZoomReturn {
    Key glass{};
    unsigned level=0;
    float from=0;
    bool offered=false;
    void clear(){*this=ZoomReturn{};}
    void observe(const Key& key,unsigned currentLevel,float current,float target){
        bool continuous=level==currentLevel;
        for(unsigned i=0;i<key.size();++i)
            if(i!=12&&key[i]!=glass[i])continuous=false;
        if(!continuous)clear();
        glass=key;level=currentLevel;
        if(target==current&&target>0&&target>=from){
            from=target;
            offered=false;
        }
    }
    bool allows(const Key& locked,const Key& incoming,unsigned currentLevel,float current,float target)const{
        return level&&currentLevel==level&&target>0&&target==current&&target<from&&locked==glass&&
            same_zoom_domain(locked,incoming)&&glass_topology(locked,incoming);
    }
};
// Failure backoff only; never a region, current object or FOV permission.
struct Failures {
    struct Entry {Key key{};std::uint64_t frame=0;bool used=false, nextFrame=false;};
    std::array<Entry,32> entries{};unsigned next=0;
    // One draw family may fill the two gaps before its normal retry.
    // Anchor to the first miss so repeated empty frames never postpone frame +3.
    Key entryKey{};
    std::uint64_t entryFrame=0;
    bool entryUsed=false,competing=false;
    void clear(){*this=Failures{};}
    // A single GPU-only retry, directly after an observed empty seed.
    // The first draw, sort changes and all later retries still run a full proof.
    bool provisional(const Key& key,std::uint64_t frame)const{
        return entryUsed&&!competing&&frame>entryFrame&&frame-entryFrame==1&&entryKey==key;
    }
    bool cooling(const Key& key,std::uint64_t frame,unsigned frames=3) const {
        for(const auto& e:entries)if(e.used&&e.key==key&&frame>=e.frame&&frame-e.frame<(e.nextFrame?1u:frames))return true;
        return false;
    }
    void rejected(const Key& key,std::uint64_t frame,bool entryEmpty=false){
        if(entryEmpty&&!entryUsed){entryUsed=true;entryKey=key;entryFrame=frame;}
        // A transparent sort change still requires a full proof. Its empty
        // result must not delay the next opportunity within this same burst.
        const bool quick=entryEmpty&&frame>=entryFrame&&frame-entryFrame<3&&
            (entryKey==key||(!competing&&frame>entryFrame&&bf2oe_ads_lock::only_first_index_differs(entryKey,key)));
        for(auto& e:entries)if(e.used&&e.key==key){e.frame=frame;e.nextFrame=quick;return;}
        entries[next]={key,frame,true,quick};next=(next+1)%entries.size();
    }
    void accepted(const Key& key){for(auto& e:entries)if(e.used&&e.key==key)e.used=false;}
};
}
