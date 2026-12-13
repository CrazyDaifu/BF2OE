#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <new>
#include <utility>
#include <vector>

// Exact private-RT coverage IDs, not material semantics or cross-frame owners.
// Input A8R8G8B8 integer value: 0xFF000000 | (id << 16), id 1..254.
// BGRA bytes on the x86 caller. Background is 0 or opaque black.
namespace bf2oe_region {

constexpr std::size_t MaxPixels = 4194304;

struct ImageView {
    const std::uint8_t* pixels = nullptr;
    std::size_t bytes = 0;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::size_t pitch = 0;
};

struct AimPoint { std::int32_t x = 0; std::int32_t y = 0; };
struct Bounds { std::uint32_t x0 = 0, y0 = 0, x1 = 0, y1 = 0; };

// Off-axis K1 reproof uses this bounded search only for an exact draw
// previously accepted in the same ADS. Coordinates are native image pixels.
inline Bounds tracking_window(Bounds last,Bounds view) noexcept {
    if(last.x0<view.x0||last.y0<view.y0||last.x1>view.x1||last.y1>view.y1||
       last.x0>=last.x1||last.y0>=last.y1)return {};
    const auto w=last.x1-last.x0,h=last.y1-last.y0;
    const auto reach=(w>h?w:h)/2;
    auto lower=[&](uint32_t edge,uint32_t min){return edge-min<reach?min:edge-reach;};
    auto upper=[&](uint32_t edge,uint32_t max){return max-edge<reach?max:edge+reach;};
    return {lower(last.x0,view.x0),lower(last.y0,view.y0),
            upper(last.x1,view.x1),upper(last.y1,view.y1)};
}

// During an off-axis recovery a sliver may be very narrow, but a tiny
// isolated speck does not establish that the old aperture has returned.
inline bool tracking_extent(Bounds previous,Bounds current) noexcept {
    const auto pw=previous.x1-previous.x0,ph=previous.y1-previous.y0;
    const auto cw=current.x1-current.x0,ch=current.y1-current.y0;
    const uint64_t priorSpan=pw>ph?pw:ph,currentSpan=cw>ch?cw:ch;
    return currentSpan*4>=priorSpan&&currentSpan<=priorSpan*4;
}

enum class RejectReason {
    None,
    NullPixels,
    InvalidDimensions,
    InvalidPitch,
    ArithmeticOverflow,
    InsufficientBytes,
    PixelCapacityExceeded,
    AimOutside,
    SeedEmpty,
    MalformedIdEncoding,
    DegenerateExtent,
    TouchesViewportBoundary,
    BoundarySelfTouch,
    InteriorHole,
    AllocationFailure
};

inline const char* reject_reason_name(RejectReason reason) noexcept {
    switch (reason) {
    case RejectReason::None: return "none";
    case RejectReason::NullPixels: return "null_pixels";
    case RejectReason::InvalidDimensions: return "invalid_dimensions";
    case RejectReason::InvalidPitch: return "invalid_pitch";
    case RejectReason::ArithmeticOverflow: return "arithmetic_overflow";
    case RejectReason::InsufficientBytes: return "insufficient_bytes";
    case RejectReason::PixelCapacityExceeded: return "pixel_capacity_exceeded";
    case RejectReason::AimOutside: return "aim_outside";
    case RejectReason::SeedEmpty: return "seed_empty";
    case RejectReason::MalformedIdEncoding: return "malformed_id_encoding";
    case RejectReason::DegenerateExtent: return "degenerate_extent";
    case RejectReason::TouchesViewportBoundary: return "touches_viewport_boundary";
    case RejectReason::BoundarySelfTouch: return "boundary_self_touch";
    case RejectReason::InteriorHole: return "interior_hole";
    case RejectReason::AllocationFailure: return "allocation_failure";
    }
    return "unknown_reason";
}

struct Result {
    RejectReason reason = RejectReason::InvalidDimensions;
    std::uint8_t id = 0;
    std::uint32_t area = 0;
    Bounds bounds; // x1/y1 exclusive, measured in readback-image pixels.
    double centroid_x = 0.0; // Pixel center coordinates, not optical aim proof.
    double centroid_y = 0.0;
    std::uint32_t boundary_edges = 0;
    // Present only if reason==None: width*height bytes, selected component=1.
    std::vector<std::uint8_t> mask;

    bool eligible_region() const noexcept { return reason == RejectReason::None; }
};

namespace detail {

// Returns 0 for background, 1..254 for exact IDs, 255 for malformed/reserved.
inline std::uint8_t pixel_id(const ImageView& image, std::uint32_t x,
                             std::uint32_t y) noexcept {
    const auto* p = image.pixels + static_cast<std::size_t>(y) * image.pitch
                  + static_cast<std::size_t>(x) * 4;
    if (p[0] == 0 && p[1] == 0 && p[2] == 0 && (p[3] == 0 || p[3] == 255)) return 0;
    if (p[0] != 0 || p[1] != 0 || p[3] != 255 || p[2] == 0 || p[2] == 255) return 255;
    return p[2];
}

inline Result select(const ImageView& image, AimPoint aim) {
    Result result;
    if (!image.pixels) { result.reason = RejectReason::NullPixels; return result; }
    if (!image.width || !image.height) return result;
    constexpr std::size_t SizeMax = (std::numeric_limits<std::size_t>::max)();
    if (image.width > SizeMax / 4) { result.reason = RejectReason::ArithmeticOverflow; return result; }
    const auto row_bytes = static_cast<std::size_t>(image.width) * 4;
    if (image.pitch < row_bytes) { result.reason = RejectReason::InvalidPitch; return result; }
    if (image.height > 1 && image.pitch > (SizeMax - row_bytes) / (image.height - 1)) {
        result.reason = RejectReason::ArithmeticOverflow; return result;
    }
    const auto required = static_cast<std::size_t>(image.height - 1) * image.pitch + row_bytes;
    if (image.bytes < required) { result.reason = RejectReason::InsufficientBytes; return result; }
    if (image.width > SizeMax / image.height) { result.reason = RejectReason::ArithmeticOverflow; return result; }
    const auto total = static_cast<std::size_t>(image.width) * image.height;
    if (total > MaxPixels) { result.reason = RejectReason::PixelCapacityExceeded; return result; }
    if (aim.x < 0 || aim.y < 0 || static_cast<std::uint32_t>(aim.x) >= image.width
        || static_cast<std::uint32_t>(aim.y) >= image.height) {
        result.reason = RejectReason::AimOutside; return result;
    }
    result.id = pixel_id(image, static_cast<std::uint32_t>(aim.x), static_cast<std::uint32_t>(aim.y));
    if (!result.id) { result.reason = RejectReason::SeedEmpty; return result; }
    if (result.id == 255) { result.reason = RejectReason::MalformedIdEncoding; return result; }

    std::vector<std::uint8_t> mask(total, 0);
    std::vector<std::uint32_t> queue;
    queue.reserve(total < 4096 ? total : 4096);
    auto index = [&](std::uint32_t x, std::uint32_t y) {
        return static_cast<std::uint32_t>(static_cast<std::size_t>(y) * image.width + x);
    };
    const auto seed_x = static_cast<std::uint32_t>(aim.x);
    const auto seed_y = static_cast<std::uint32_t>(aim.y);
    result.bounds = {seed_x, seed_y, seed_x + 1, seed_y + 1};
    bool malformed_neighbor = false, touches_border = false;
    std::uint64_t sum_x = 0, sum_y = 0;
    auto add = [&](std::uint32_t x, std::uint32_t y) {
        const auto at = index(x, y);
        if (mask[at]) return;
        const auto id = pixel_id(image, x, y);
        if (id == 255) { malformed_neighbor = true; return; }
        if (id != result.id) return;
        mask[at] = 1; queue.push_back(at); ++result.area;
        sum_x += x; sum_y += y;
        if (x < result.bounds.x0) result.bounds.x0 = x;
        if (y < result.bounds.y0) result.bounds.y0 = y;
        if (x + 1 > result.bounds.x1) result.bounds.x1 = x + 1;
        if (y + 1 > result.bounds.y1) result.bounds.y1 = y + 1;
        touches_border |= x == 0 || y == 0 || x + 1 == image.width || y + 1 == image.height;
    };
    add(seed_x, seed_y);
    for (std::size_t head = 0; head < queue.size(); ++head) {
        const auto at = queue[head], x = at % image.width, y = at / image.width;
        if (x) add(x - 1, y);
        if (x + 1 < image.width) add(x + 1, y);
        if (y) add(x, y - 1);
        if (y + 1 < image.height) add(x, y + 1);
    }
    result.centroid_x = static_cast<double>(sum_x) / result.area + 0.5;
    result.centroid_y = static_cast<double>(sum_y) / result.area + 0.5;
    if (malformed_neighbor) { result.reason = RejectReason::MalformedIdEncoding; return result; }
    if (touches_border) { result.reason = RejectReason::TouchesViewportBoundary; return result; }
    if (result.area < 4 || result.bounds.x1 - result.bounds.x0 < 2 || result.bounds.y1 - result.bounds.y0 < 2) {
        result.reason = RejectReason::DegenerateExtent; return result;
    }
    auto selected = [&](std::uint32_t x, std::uint32_t y) { return mask[index(x, y)] == 1; };
    // No selected border pixel exists now. Each bounding corner can therefore
    // examine its surrounding 2x2 cells without outside-image access.
    for (auto y = result.bounds.y0; y <= result.bounds.y1; ++y) {
        for (auto x = result.bounds.x0; x <= result.bounds.x1; ++x) {
            const bool nw = selected(x - 1, y - 1), ne = selected(x, y - 1);
            const bool sw = selected(x - 1, y), se = selected(x, y);
            if (nw == se && ne == sw && nw != ne) {
                result.reason = RejectReason::BoundarySelfTouch; return result;
            }
        }
    }
    // The actual pixel-union perimeter: no convexification/ellipse/gap repair.
    for (const auto at : queue) {
        const auto x = at % image.width, y = at / image.width;
        result.boundary_edges += !selected(x - 1, y);
        result.boundary_edges += !selected(x + 1, y);
        result.boundary_edges += !selected(x, y - 1);
        result.boundary_edges += !selected(x, y + 1);
    }

    // Flood the complement only inside the selected bounds plus one-pixel
    // margin. mask=2 is temporary exterior workspace, cleared before return.
    queue.clear();
    const auto left = result.bounds.x0 - 1, top = result.bounds.y0 - 1;
    const auto right = result.bounds.x1, bottom = result.bounds.y1;
    auto exterior = [&](std::uint32_t x, std::uint32_t y) {
        const auto at = index(x, y);
        if (mask[at] != 0) return;
        mask[at] = 2; queue.push_back(at);
    };
    for (auto x = left; x <= right; ++x) { exterior(x, top); exterior(x, bottom); }
    for (auto y = top; y <= bottom; ++y) { exterior(left, y); exterior(right, y); }
    for (std::size_t head = 0; head < queue.size(); ++head) {
        const auto at = queue[head], x = at % image.width, y = at / image.width;
        if (x > left) exterior(x - 1, y);
        if (x < right) exterior(x + 1, y);
        if (y > top) exterior(x, y - 1);
        if (y < bottom) exterior(x, y + 1);
    }
    for (auto y = result.bounds.y0; y < result.bounds.y1; ++y) {
        for (auto x = result.bounds.x0; x < result.bounds.x1; ++x) {
            if (mask[index(x, y)] == 0) { result.reason = RejectReason::InteriorHole; return result; }
        }
    }
    for (const auto at : queue) mask[at] = 0;
    result.mask = std::move(mask);
    result.reason = RejectReason::None;
    return result;
}
} // namespace detail

inline Result select_region(const ImageView& image, AimPoint aim) noexcept {
    try { return detail::select(image, aim); }
    catch (const std::bad_alloc&) {
        Result result; result.reason = RejectReason::AllocationFailure; return result;
    }
}

} // namespace bf2oe_region
