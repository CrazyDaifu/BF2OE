#pragma once
#include <cmath>
#include <cstdint>
#include "region_selection.hpp"

namespace bf2oe_component_extent {
constexpr unsigned DefaultPercent=80,MaximumPercent=85;
inline unsigned sanitize(unsigned value) noexcept {return value>=1&&value<=MaximumPercent?value:DefaultPercent;}
enum class Admission { Rejected, Standard };
inline const char* name(Admission value) noexcept {return value==Admission::Standard?"standard":"rejected";}
// Compare both original pixel-edge bbox dimensions to the native viewport short side, before region scale.
// Integer dimensions are <=uint32; multiplying by100 is safe in uint64.
inline bool extent_allows(const bf2oe_region::Bounds& box,const bf2oe_region::Bounds& viewport,unsigned percent=DefaultPercent) noexcept {
    if(box.x0>=box.x1||box.y0>=box.y1||viewport.x0>=viewport.x1||viewport.y0>=viewport.y1)return false;
    const auto w=std::uint64_t(box.x1)-box.x0,h=std::uint64_t(box.y1)-box.y0;
    const auto vw=std::uint64_t(viewport.x1)-viewport.x0,vh=std::uint64_t(viewport.y1)-viewport.y0;
    const unsigned limit=sanitize(percent);
    const auto shortSide=vw<vh?vw:vh;
    return w*100<=shortSide*limit&&h*100<=shortSide*limit;
}
inline Admission classify_bounds(const bf2oe_region::Bounds& box,const bf2oe_region::Bounds& viewport,unsigned percent=DefaultPercent) noexcept {
    return extent_allows(box,viewport,percent)?Admission::Standard:Admission::Rejected;
}
inline Admission classify(const bf2oe_region::Result& region,const bf2oe_region::Bounds& viewport,unsigned percent=DefaultPercent,bool currentMovementVertical=false) noexcept {
    if(!region.eligible_region()||!region.area||!std::isfinite(region.centroid_x)||!std::isfinite(region.centroid_y)||!extent_allows(region.bounds,viewport,percent))return Admission::Rejected;
    const double w=double(std::uint64_t(region.bounds.x1)-region.bounds.x0),h=double(std::uint64_t(region.bounds.y1)-region.bounds.y0);
    if(w<4||h<4)return Admission::Rejected;
    const double cx=viewport.x0+double(std::uint64_t(viewport.x1)-viewport.x0)*.5,cy=viewport.y0+double(std::uint64_t(viewport.y1)-viewport.y0)*.5;
    // Only a currently verified movement source plus exact current draw history
    // may use this bounded vertical allowance. Horizontal, density, size and
    // extent limits remain unchanged; the current center seed must be inside.
    if(currentMovementVertical&&!(cx>=region.bounds.x0&&cx<region.bounds.x1&&cy>=region.bounds.y0&&cy<region.bounds.y1))return Admission::Rejected;
    return std::abs(region.centroid_x-cx)<=w*.25&&std::abs(region.centroid_y-cy)<=h*(currentMovementVertical?.5:.25)&&double(region.area)>=w*h*.25?Admission::Standard:Admission::Rejected;
}
inline bool allows(const bf2oe_region::Result& region,const bf2oe_region::Bounds& viewport,unsigned percent=DefaultPercent) noexcept {return classify(region,viewport,percent)!=Admission::Rejected;}
}
