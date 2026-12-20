#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace bf2oe_sight {
using Byte = unsigned char;
using U = uint32_t;
constexpr U MaxParts = 16, MaxLods = 8, MaxSegments = 128;
constexpr U MaxSegmentItems = 8192, CaptureBudget = 12288;
constexpr int Unknown = -1, Normal = 0, Overlay = 3;

// The loader owns these input pointers until Offer returns. They never enter
// the queue or cross a thread boundary.
struct Segment { U first, index, n, faces, alpha; };
struct Lod { U n; Segment segments[MaxSegments]; };
struct Borrowed {
    const Byte* vb;
    const Byte* ib;
    U stride, vcount, icount, count;
    Lod lod[MaxLods];
};

struct Matrix { float a[4][3]; };
struct Sight {
    uintptr_t mesh, owner;
    U lod, branch, level, projection;
    float slopeX, slopeY, nearZ;

    bool valid() const noexcept {
        return mesh && owner && lod < MaxLods && level && projection &&
            slopeX > 0 && slopeX < 10 && slopeY > 0 && slopeY < 10 && nearZ > 0 && nearZ < 1;
    }
    bool operator==(const Sight& other) const noexcept {
        return mesh == other.mesh && owner == other.owner && lod == other.lod &&
            branch == other.branch && level == other.level && projection == other.projection &&
            slopeX == other.slopeX && slopeY == other.slopeY && nearZ == other.nearZ;
    }
};

namespace detail {
struct Vertex { float x, y, z; U part; };
struct Point { float x, y, z; };
struct Packet {
    Vertex vertices[CaptureBudget];
    uint16_t indices[3 * CaptureBudget];
    Segment segments[MaxSegments];
    U vertexCount, faceCount, segmentCount, maxPart;
};

inline void insertSegment(U* order, U& count, const Segment* segments, U index) noexcept {
    const auto& next = segments[index];
    U at = count++;
    while (at) {
        const auto& previous = segments[order[at - 1]];
        if (!!previous.alpha > !!next.alpha ||
            (!!previous.alpha == !!next.alpha && previous.faces <= next.faces)) break;
        order[at] = order[at - 1];
        --at;
    }
    order[at] = index;
}

// A compact alternate LOD can contain a ring and a reticle in one alpha draw.
// Do not admit generic flat overlays, large meshes, or a partial multi-draw LOD.
inline bool singleCandidate(const Lod& mesh, U lod) noexcept {
    if (!lod || mesh.n != 1) return false;
    const auto& s = mesh.segments[0];
    return s.alpha && s.faces > 2 && s.n <= CaptureBudget / 4 && s.faces <= CaptureBudget / 4 - s.n;
}

inline bool Capture(const Borrowed& source, U lod, Packet& out) noexcept {
    out.vertexCount = out.faceCount = out.segmentCount = out.maxPart = 0;
    if (!source.vb || !source.ib || source.stride != 48 ||
        source.vcount > 2000000 || source.icount > 10000000 ||
        source.count > MaxLods || lod >= source.count ||
        reinterpret_cast<uintptr_t>(source.vb) > UINTPTR_MAX - size_t(source.vcount) * 48 ||
        reinterpret_cast<uintptr_t>(source.ib) > UINTPTR_MAX - size_t(source.icount) * 2) return false;

    const auto& mesh = source.lod[lod];
    if (!mesh.n || mesh.n > MaxSegments || (mesh.n == 1 && !singleCandidate(mesh, lod))) return false;
    U order[MaxSegments], count = 0, budget = CaptureBudget;
    for (U i = 0; i < mesh.n; ++i) {
        const auto& segment = mesh.segments[i];
        if (!segment.faces) continue;
        if (!segment.n || segment.alpha > 2 || segment.first > source.vcount || segment.n > source.vcount - segment.first ||
            segment.index > source.icount || segment.faces > (source.icount - segment.index) / 3) return false;
        // An incomplete LOD cannot attest which materials cover the view.
        if (segment.n > MaxSegmentItems || segment.faces > MaxSegmentItems || segment.n + segment.faces > budget) return false;
        budget -= segment.n + segment.faces;
        insertSegment(order, count, mesh.segments, i);
    }
    if (!count || (count == 1 && mesh.n != 1) || !mesh.segments[order[0]].alpha) return false;

    for (U i = 0; i < count; ++i) {
        const auto& segment = mesh.segments[order[i]];
        const Byte* sourceVertex = source.vb + size_t(segment.first) * 48;
        for (U j = 0; j < segment.n; ++j, sourceVertex += 48) {
            auto& vertex = out.vertices[out.vertexCount + j];
            std::memcpy(&vertex, sourceVertex, 3 * sizeof(float));
            vertex.part = sourceVertex[24];
            if (vertex.part >= MaxParts || !(std::fabs(vertex.x) < 10000 &&
                std::fabs(vertex.y) < 10000 && std::fabs(vertex.z) < 10000)) return false;
            if (vertex.part > out.maxPart) out.maxPart = vertex.part;
        }
        uint16_t* indices = out.indices + 3 * out.faceCount;
        std::memcpy(indices, source.ib + size_t(segment.index) * 2, segment.faces * 3 * sizeof(*indices));
        for (U j = 0; j < segment.faces * 3; ++j) if (indices[j] >= segment.n) return false;
        out.segments[out.segmentCount++] = {out.vertexCount, 3 * out.faceCount, segment.n, segment.faces, segment.alpha};
        out.vertexCount += segment.n;
        out.faceCount += segment.faces;
    }
    return out.segmentCount == count && (count > 1 || out.maxPart == 0);
}

inline Point project(const Vertex& point, const Matrix& matrix) noexcept {
    const auto& m = matrix.a;
    return {point.x * m[0][0] + point.y * m[1][0] + point.z * m[2][0] + m[3][0],
            point.x * m[0][1] + point.y * m[1][1] + point.z * m[2][1] + m[3][1],
            point.x * m[0][2] + point.y * m[1][2] + point.z * m[2][2] + m[3][2]};
}

inline bool ray(Point a, Point b, Point c, float x, float y, float nearZ) noexcept {
    a.x -= x * a.z; a.y -= y * a.z;
    b.x -= x * b.z; b.y -= y * b.z;
    c.x -= x * c.z; c.y -= y * c.z;
    const float u = b.x * c.y - b.y * c.x;
    const float v = c.x * a.y - c.y * a.x;
    const float w = a.x * b.y - a.y * b.x;
    if (!((u >= 0 && v >= 0 && w >= 0) || (u <= 0 && v <= 0 && w <= 0))) return false;
    const float sum = u + v + w;
    return std::fabs(sum) > 1e-13f && (a.z * u + b.z * v + c.z * w) / sum > nearZ;
}

inline bool bounds(const Point* points, U count, float x, float y) noexcept {
    U bits = 0;
    for (U i = 0; i < count && bits != 15; ++i) {
        const auto& p = points[i];
        bits |= (p.x >= p.z * x) | ((p.x <= -p.z * x) << 1) |
            ((p.y >= p.z * y) << 2) | ((p.y <= -p.z * y) << 3);
    }
    return bits == 15;
}

// A compact scope may split its recessed reticle and opaque rim into two draws.
// This path is intentionally limited to one rigid part in front of the camera.
inline bool recessed(const Packet& packet, const Sight& sight, const Matrix& m, Point* p) noexcept {
    if (packet.vertexCount > MaxSegmentItems) return false;
    const float inner = sight.slopeY * .2f;
    // A fine reticle can leave a small clear gap at the optical axis.
    const bool split = packet.segmentCount == 2;
    const float gap = sight.slopeY * .005f;
    float nearby = 0;
    float inverseDepth[5] = {};
    const float sx = sight.slopeX, sy = sight.slopeY;
    const float xs[] = {-sx, sx, -sx, sx, -inner, inner, -inner, inner, 0};
    const float ys[] = {-sy, -sy, sy, sy, -inner, -inner, inner, inner, 0};
    for (U j=0; j<packet.vertexCount; ++j) {
        const Point v = project(packet.vertices[j],m);
        if (!(v.z > sight.nearZ && v.z < 100000 && std::fabs(v.x)<100000 && std::fabs(v.y)<100000)) return false;
        const float q = 1.f/v.z;
        p[j] = {v.x*q,v.y*q,q};
    }
    for (U i=0; i<packet.faceCount; ++i) {
        const bool rim=split && i>=packet.segments[0].faces;
        const Point* points=p+(rim?packet.segments[1].first:0);
        const uint16_t* ids = packet.indices + 3*i;
        const Point a=points[ids[0]], b=points[ids[1]], c=points[ids[2]];
        const float dx=b.x-a.x, dy=b.y-a.y, ex=c.x-a.x, ey=c.y-a.y;
        const float area=dx*ey-dy*ex;
        if (std::fabs(area)<1e-12f) continue;
        // Projected barycentric weights interpolate inverse depth.
        for (U k=0; k<9; ++k) {
            const float x = xs[k], y = ys[k];
            const float u=(x-a.x)*ey-(y-a.y)*ex, v=dx*(y-a.y)-dy*(x-a.x), w=area-u-v;
            if (!((u>=0 && v>=0 && w>=0)||(u<=0 && v<=0 && w<=0))) continue;
            if (k>=4 && k<8) return false;
            if(rim && k==8)return false;
            if(split && !rim && k<4)return false;
            const float q=(w*a.z+u*b.z+v*c.z)/area;
            float& nearest=inverseDepth[k==8?4:k];
            if (q>nearest) nearest=q;
        }
        if (!split || rim || inverseDepth[4] ||
            (a.x>gap && b.x>gap && c.x>gap) || (a.x<-gap && b.x<-gap && c.x<-gap) ||
            (a.y>gap && b.y>gap && c.y>gap) || (a.y<-gap && b.y<-gap && c.y<-gap)) continue;
        // The center may fall between fine reticle strokes. Measure the
        // closest point on actual projected edges, not the triangle bounds.
        const Point edges[]={a,b,c,a};
        for (U j=0;j<3;++j) {
            const Point& u=edges[j]; const Point& v=edges[j+1];
            const float x=v.x-u.x,y=v.y-u.y,len=x*x+y*y;
            if (!(len>0)) continue;
            const float t=-(u.x*x+u.y*y)/len;
            const float f=t<0?0:(t>1?1:t);
            const float px=u.x+f*x,py=u.y+f*y,q=u.z+f*(v.z-u.z);
            if (px*px+py*py<=gap*gap && q>nearby) nearby=q;
        }
    }
    // All four nearest corner surfaces must be at least 25% closer than the center.
    if (!inverseDepth[4]) inverseDepth[4]=nearby;
    if (!inverseDepth[4]) return false;
    for (U k=0; k<4; ++k) if (!(inverseDepth[k] * .75f > inverseDepth[4])) return false;
    return true;
}

// Multi-material receipts require different draw segments for the corner ring
// and for the alpha center. The loader's order prioritizes small alpha draws.
inline int Decide(const Packet& packet, const Sight& sight, const Matrix* parts, U partCount, Point* scratch) noexcept {
    if (partCount > MaxParts || packet.maxPart >= partCount) return Unknown;
    if (packet.segmentCount == 1)
        return sight.lod && partCount == 1 && packet.segments[0].alpha && recessed(packet,sight,parts[0],scratch) ? Overlay : Normal;
    bool ring = false, center = false;
    for (U i = 0; i < packet.segmentCount; ++i) {
        const auto& segment = packet.segments[i];
        if (!segment.alpha && !center) break;
        for (U j = 0; j < segment.n; ++j) {
            const auto& vertex = packet.vertices[segment.first + j];
            const Point p = project(vertex, parts[vertex.part]);
            if (!(std::fabs(p.x) < 100000 && std::fabs(p.y) < 100000 && std::fabs(p.z) < 100000)) return Unknown;
            scratch[j] = p;
        }
        const bool outer = !ring && bounds(scratch, segment.n, sight.slopeX, sight.slopeY);
        if (!outer && (!segment.alpha || center || !bounds(scratch, segment.n, 0, 0))) continue;

        U corners = 0;
        bool middle = false;
        for (U face = 0; face < segment.faces; ++face) {
            const uint16_t* ids = packet.indices + segment.index + 3 * face;
            const Point a = scratch[ids[0]], b = scratch[ids[1]], c = scratch[ids[2]];
            if (a.z <= sight.nearZ && b.z <= sight.nearZ && c.z <= sight.nearZ) continue;
            if (ray(a, b, c, 0, 0, sight.nearZ)) {
                middle = true;
                break;
            }
            if (!outer) continue;
            for (U corner = 0; corner < 4; ++corner) {
                const U bit = 1u << corner;
                if (!(corners & bit) && ray(a, b, c, corner & 1 ? sight.slopeX : -sight.slopeX,
                    corner & 2 ? sight.slopeY : -sight.slopeY, sight.nearZ)) corners |= bit;
            }
        }
        if (middle && segment.alpha) center = true;
        if (!middle && corners == 15) ring = true;
        if (ring && center) return Overlay;
    }
    // Only complete one-part alternate LODs with a separate opaque rim
    // may use the depth and open-aperture test after a center-ray miss.
    if (!center && sight.lod && partCount==1 && packet.segmentCount==2 &&
        packet.segments[0].alpha && !packet.segments[1].alpha &&
        recessed(packet,sight,parts[0],scratch))return Overlay;
    return Normal;
}
}
}
