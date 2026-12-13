#pragma once
#include "region_selection.hpp"
#include "boundary_policy.hpp"

namespace bf2oe_region {
// MSAA resolves contain fractional coverage, not another material ID. New-route
// observation keeps fully covered pixels only; the legacy decoder is unchanged.
inline bool normalize_observation(std::vector<std::uint32_t>& pixels) noexcept {
    for(auto& value:pixels){
        if(value==0xff010000u)continue;
        if((value&0x0000ffffu)||(value&0x00ff0000u)>0x00010000u)return false;
        value=0;
    }
    return true;
}

// A transparent quad alone is insufficient. The chosen visible opening must
// have a complete four-neighbour rim which belongs to the same raw geometry
// but fails the current native depth/stencil tests. No old image is retained.
// Automatic mode establishes current occlusion, not universal lens identity.
// A current verified marker may waive raw coverage of exterior visible-OFF
// neighbours only. Selected pixels still require both current raw and visible;
// an adjacent visible-ON pixel outside selection always invalidates the proof.
inline bool boundary_proof(const std::vector<std::uint32_t>& raw,
        const std::vector<std::uint32_t>& visible,const Result& region,
        std::uint32_t width,std::uint32_t height,
        BoundaryPolicy policy=BoundaryPolicy::AutomaticClosedRim) noexcept {
    if(!valid_boundary_policy(policy))return false;
    const auto count=std::uint64_t(width)*height;
    if(!width||!height||count>MaxPixels||raw.size()!=count||visible.size()!=count||
       region.mask.size()!=count||!region.eligible_region()||!region.area||region.id!=1||
       region.bounds.x0>=region.bounds.x1||region.bounds.y0>=region.bounds.y1||
       region.bounds.x1>width||region.bounds.y1>height)return false;
    bool boundary=false;
    for(std::uint32_t y=region.bounds.y0;y<region.bounds.y1;++y)
        for(std::uint32_t x=region.bounds.x0;x<region.bounds.x1;++x){
            if(x>=width||y>=height)return false;
            const auto at=std::size_t(y)*width+x;if(!region.mask[at])continue;
            if(raw[at]!=0xff010000u||visible[at]!=0xff010000u||
               !x||!y||x+1>=width||y+1>=height)return false;
            const std::size_t neighbours[]{at-1,at+1,at-width,at+width};
            for(const auto neighbour:neighbours)if(!region.mask[neighbour]){
                boundary=true;
                if(visible[neighbour]!=0||
                   (policy==BoundaryPolicy::AutomaticClosedRim&&raw[neighbour]!=0xff010000u))return false;
            }
        }
    return boundary;
}
// Historical automatic call sites preserve the original closed-rim contract.
inline bool enclosed_by_current_occlusion(const std::vector<std::uint32_t>& raw,
        const std::vector<std::uint32_t>& visible,const Result& region,
        std::uint32_t width,std::uint32_t height) noexcept {
    return boundary_proof(raw,visible,region,width,height,BoundaryPolicy::AutomaticClosedRim);
}
}
