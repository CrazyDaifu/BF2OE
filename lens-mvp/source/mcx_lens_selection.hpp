#pragma once
#include "mcx_optic_protocol.hpp"
#include "texture_lens_marker.hpp"
#include <array>
#include <cmath>

namespace bf2oe_mcx_lens {
enum Role : unsigned {Unrecognized=0,Holographic=1,Magnifier=2};
// The shipped MCX has two glass materials sharing the same texture name.
// This layout supplies the legacy fallback and the old two-pane index fan.
inline Role shape(unsigned primitiveType,unsigned vertices,unsigned primitives){
    if(primitiveType!=4u)return Unrecognized; // D3DPT_TRIANGLELIST
    if(vertices==56u&&primitives==52u)return Holographic;
    if(vertices==63u&&primitives==76u)return Magnifier;
    return Unrecognized;
}
inline bool glass_name(const bf2oe_texture_marker::Result& marker){
    static const char stem[]="objects/weapons/handheld/rif_mcx_multi/textures/eotech_glass_c";
    static const char suffix[]="_bf2oelens";
    const auto n=bf2oe_texture_marker::canonical_length(marker);
    const unsigned len=sizeof(stem)-1;
    if(n!=len&&n!=len+sizeof(suffix)-1)return false;
    for(unsigned i=0;i<n;++i){
        const auto c=bf2oe_texture_marker::lower(static_cast<unsigned char>(marker.name[i]));
        if((c=='\\'?'/':c)!=(i<len?stem[i]:suffix[i-len]))return false;
    }
    return true;
}
inline bool asset(const bf2oe_texture_marker::Result& marker){
    return glass_name(marker)&&bf2oe_texture_marker::current_binding(marker);
}
inline Role role(unsigned primitiveType,unsigned vertices,unsigned primitives,
        const bf2oe_texture_marker::Result& marker,bf2oe_texture_marker::OpticRole authored){
    if(authored==bf2oe_texture_marker::OpticRole::Main)return Holographic;
    if(authored==bf2oe_texture_marker::OpticRole::Near)return Magnifier;
    return asset(marker)?shape(primitiveType,vertices,primitives):Unrecognized;
}
inline bool defer(bf2oe_mcx_optic::State state,Role role){
    if(state==bf2oe_mcx_optic::Unknown)return false;
    return state==bf2oe_mcx_optic::Transition||
        (state==bf2oe_mcx_optic::Base&&role!=Holographic)||
        (state==bf2oe_mcx_optic::Combined&&role!=Magnifier);
}
// Only reports retirement. Caller clears all draw/mask/proof state; this owns
// no pointers or pixels. Losing qualification retires the old scoped selection.
struct Selection {
    std::array<uint32_t,4> owner{};
    bf2oe_mcx_optic::State state=bf2oe_mcx_optic::Unknown;
    void clear(){owner={};state=bf2oe_mcx_optic::Unknown;}
    bool observe(const std::array<uint32_t,4>& current,bf2oe_mcx_optic::State next){
        if(!current[0]||!current[1]||!current[2]||!current[3])next=bf2oe_mcx_optic::Unknown;
        const bool changed=(state!=bf2oe_mcx_optic::Unknown||next!=bf2oe_mcx_optic::Unknown)&&
            (owner!=current||state!=next);
        owner=current;state=next;return changed;
    }
};
// Bound empty-coverage lock lifetime by the user's existing refresh setting.
// Initial/full current proof is a checkpoint; no new unconditional per-frame
// GPU synchronization is added to stable follow (unless interval=1 was chosen).
struct CoverageCadence {
    uint64_t frame=0;bool verified=false;
    void clear(){frame=0;verified=false;}
    void mark(uint64_t current){frame=current;verified=true;}
    bool due(uint64_t current,unsigned refresh)const{
        const unsigned interval=refresh>=1&&refresh<=30?refresh:2;
        return !verified||current<frame||current-frame>=interval;
    }
};
enum class Coverage {Invalid,Empty,Nonempty};
// Exact output contract of seed_runs_bounds/live_bounds reductions. This is
// liveness only, never a replacement for initial component/rim certification.
inline Coverage coverage(const float* box,uint32_t width,uint32_t height){
    if(!box||!width||!height||uint64_t(width)*height>4194304u)return Coverage::Invalid;
    for(unsigned i=0;i<4;++i)
        if(!std::isfinite(box[i])||box[i]<0||std::floor(box[i])!=box[i])return Coverage::Invalid;
    if(box[0]==0&&box[1]==0&&box[2]==0&&box[3]==0)return Coverage::Empty;
    if(box[0]==float(width)&&box[1]==float(height)&&box[2]==0&&box[3]==0)return Coverage::Empty;
    if(box[0]>=box[2]||box[1]>=box[3]||box[2]>width||box[3]>height)return Coverage::Invalid;
    return Coverage::Nonempty;
}
}
