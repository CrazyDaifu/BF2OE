#pragma once
namespace bf2oe_region {
// Marker policy may be selected only from a verified CURRENT texture binding.
// It relaxes exterior raw coverage, never visible-component membership/interior.
enum class BoundaryPolicy { AutomaticClosedRim, MarkedVisibleComponent };
inline bool valid_boundary_policy(BoundaryPolicy policy) noexcept {
    return policy==BoundaryPolicy::AutomaticClosedRim||policy==BoundaryPolicy::MarkedVisibleComponent;
}
}
