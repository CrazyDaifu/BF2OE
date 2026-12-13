#pragma once
#include "R6DrawScope.h"
#include "component_extent_policy.hpp"

namespace bf2oe_material {
inline bool eligible(const r6bridge::MaterialSnapshot& material) {
    return material.classification==r6bridge::MaterialClass::Eligible;
}
inline bool rejects(const r6bridge::MaterialSnapshot& material) {
    return material.classification==r6bridge::MaterialClass::KnownReject;
}
inline bool probe_unknown_technique(const r6bridge::MaterialSnapshot& material) {
    // A candidate for the same geometry/depth/rim tests, never lens permission.
    return material.classification==r6bridge::MaterialClass::KnownReject&&
        material.reason==r6bridge::MaterialReason::TechniqueMismatch&&
        material.format>=5&&material.alpha==1;
}
// Screen component, not whole-material coplanarity. Multiple depth panes may
// project onto one central closed component; the existing selector still picks
// exactly that current component. This does not assert a view-space normal.
inline bool centered_component(const bf2oe_region::Result& region,const D3DVIEWPORT9& viewport,unsigned percent=bf2oe_component_extent::DefaultPercent) {
    return bf2oe_component_extent::allows(region,{viewport.X,viewport.Y,
        viewport.X+viewport.Width,viewport.Y+viewport.Height},percent);
}
}
