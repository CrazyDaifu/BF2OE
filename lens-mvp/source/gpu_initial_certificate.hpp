#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "region_selection.hpp"
#include "component_extent_policy.hpp"
#include "boundary_policy.hpp"

namespace gpu_initial_proof {
enum class Outcome { Accepted, DefiniteReject, NeedCPU, FatalRestore };
// The live row shader maps output pixel centers back to the certified area.
// For inward scaling the mapping is monotone with stride >= 1. At most
// ceil(span * shrink) + two edge pixels per axis can disappear. Require
// more covered pixels than the union of those omitted rows and columns.
inline bool live_rows_nonempty(const bf2oe_region::Result& r,const bf2oe_region::Bounds& clip,int percent){
    const auto& b=r.bounds;
    if(percent>=0||percent< -50||b.x1<=b.x0||b.y1<=b.y0||
       b.x0<clip.x0||b.x1>clip.x1||b.y0<clip.y0||b.y1>clip.y1)return false;
    const std::uint64_t w=b.x1-b.x0,h=b.y1-b.y0;
    const auto omitted=[&](std::uint64_t span){return (span*unsigned(-percent)+99)/100+2;};
    // A discarded row and column intersect once. Count that pixel only
    // once, even at maximum shrink, and saturate both axes for tiny boxes.
    const auto dx=(std::min)(w,omitted(w)),dy=(std::min)(h,omitted(h));
    return r.area>dx*h+(w-dx)*dy;
}
struct Certificate {
    Outcome outcome=Outcome::NeedCPU;
    bf2oe_region::Result region;
    // Scheduling hint only: isolated seed-empty, with no encoding, topology
    // or impossible-raw flags. This never admits a component or weakens rejection.
    bool seedEmpty=false,transientSeedEmpty=false;
    bool usedReproofFootprint=false;
    const char* stage="initial_certificate_invalid";
};
inline bool supported(std::uint32_t w,std::uint32_t h,std::uint32_t divisor,int percent) {
    return w&&h&&w<=4096&&h<=4096&&std::uint64_t(w)*h<=4194304u&&
        (divisor==1||divisor==2||divisor==4)&&percent>=-50&&percent<=50;
}
// The old footprint is only a spatial hint for a newly certified current
// silhouette. The caller must already have qualified the live draw ownership.
inline bool overlap_for_reproof(const bf2oe_region::Bounds& old,const bf2oe_region::Result& current,
        const bf2oe_region::Bounds& viewport,unsigned percent) noexcept {
    const auto& now=current.bounds;
    if(!bf2oe_component_extent::extent_allows(old,viewport,percent)||
       !bf2oe_component_extent::extent_allows(now,viewport,percent)||
       old.x0<=viewport.x0||old.y0<=viewport.y0||old.x1>=viewport.x1||old.y1>=viewport.y1)return false;
    const uint64_t w=now.x1-now.x0,h=now.y1-now.y0,oldW=old.x1-old.x0,oldH=old.y1-old.y0;
    const auto left=(std::max)(old.x0,now.x0),right=(std::min)(old.x1,now.x1);
    const auto top=(std::max)(old.y0,now.y0),bottom=(std::min)(old.y1,now.y1);
    return w>=4&&h>=4&&uint64_t(current.area)*4>=w*h&&w*2>=oldW&&oldW*2>=w&&h*2>=oldH&&oldH*2>=h&&
        left<right&&top<bottom&&uint64_t(right-left)*4>=(std::min)(w,oldW)&&
        uint64_t(bottom-top)*4>=(std::min)(h,oldH);
}
inline Certificate decode(const float* values,std::uint32_t w,std::uint32_t h,
        const bf2oe_region::Bounds& viewport,bool requireDisplay=true,unsigned percent=bf2oe_component_extent::DefaultPercent,
        bf2oe_region::BoundaryPolicy policy=bf2oe_region::BoundaryPolicy::AutomaticClosedRim,bool currentMovementVertical=false,
        const bf2oe_region::Bounds* reproofFootprint=nullptr) {
    Certificate out;
    if(!bf2oe_region::valid_boundary_policy(policy)||!values||!supported(w,h,1,0)||viewport.x0>=viewport.x1||viewport.y0>=viewport.y1||viewport.x1>w||viewport.y1>h)return out;
    std::uint32_t v[12]{};
    for(unsigned i=0;i<12;++i){
        if(!std::isfinite(values[i])||values[i]<0||values[i]>16777216.f||std::floor(values[i])!=values[i])return out;
        v[i]=static_cast<std::uint32_t>(values[i]);
    }
    const unsigned expectedTag=policy==bf2oe_region::BoundaryPolicy::MarkedVisibleComponent?5702u:5701u;
    if(v[11]!=expectedTag||v[10]>31||(v[10]&16&&!(v[10]&2)))return out;
    if(v[10]&1){out.outcome=Outcome::DefiniteReject;out.stage="initial_malformed_encoding";return out;}
    if(v[10]&8){out.outcome=Outcome::DefiniteReject;out.seedEmpty=true;out.transientSeedEmpty=(v[10]&~4u)==8u;out.stage="initial_seed_empty";return out;}
    if(v[10]&16){out.outcome=Outcome::DefiniteReject;out.stage="initial_raw_coverage_impossible";return out;}
    if(v[10]&2){out.stage="initial_component_need_cpu";return out;}
    if(requireDisplay&&!(v[10]&4)){out.stage="initial_display_empty_need_cpu";return out;}
    if(v[0]>=v[2]||v[1]>=v[3]||v[2]>w||v[3]>h||v[0]<=viewport.x0||v[1]<=viewport.y0||v[2]>=viewport.x1||v[3]>=viewport.y1)return out;
    const std::uint64_t area=v[8],bw=v[2]-v[0],bh=v[3]-v[1];
    if(!area||area>std::uint64_t(w)*h||area>bw*bh||v[4]>=4096||v[6]>=4096||v[5]>4194304||v[7]>4194304||v[9]>4*area)return out;
    const std::uint64_t sx=std::uint64_t(v[5])*4096+v[4],sy=std::uint64_t(v[7])*4096+v[6];
    if(sx<area*v[0]||sx>area*(v[2]-1)||sy<area*v[1]||sy>area*(v[3]-1))return out;
    auto& r=out.region;r.reason=bf2oe_region::RejectReason::None;r.id=1;r.area=v[8];
    r.bounds={v[0],v[1],v[2],v[3]};r.centroid_x=double(sx)/double(area)+.5;r.centroid_y=double(sy)/double(area)+.5;r.boundary_edges=v[9];
    // Share the adjustable per-axis Standard scalar policy with CPU admission.
    // This follows current encoding, connected component, raw/rim, boundary and
    // exact-statistics proof; no scalar class can repair a failed proof above.
    const auto extent=bf2oe_component_extent::classify(r,viewport,percent,currentMovementVertical);
    const bool history=extent==bf2oe_component_extent::Admission::Rejected&&reproofFootprint&&overlap_for_reproof(*reproofFootprint,r,viewport,percent);
    if(extent==bf2oe_component_extent::Admission::Rejected&&!history){
        out.outcome=Outcome::DefiniteReject;out.stage="initial_center_or_extent_rejected";return out;
    }
    out.outcome=Outcome::Accepted;
    out.usedReproofFootprint=history;
    out.stage=history?"initial_current_overlap_certified":"initial_gpu_certified";
    return out;
}
} // namespace gpu_initial_proof
