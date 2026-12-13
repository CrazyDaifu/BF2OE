#pragma once

namespace VaultGeometry {
struct Vec { float x, y, z; };
enum TraceResult { Unavailable, Clear, Solid };
enum class Reject { None, Admission, Query, NoObstacle, Face, TooClose, Takeoff, Top, Rise, Cross, Landing };
struct Hit { Vec point, normal; bool moving; };
using Trace = TraceResult (*)(void*, const Vec&, const Vec&, Hit&);

// Feet positions at the corners of the checked route. Traverse these in order.
constexpr float defaultRadius = 0.25f;
struct Plan {
    Vec start, rise, cross, land, forward;
    float radius = defaultRadius;
    float obstacleHeight = 0.0f;
    bool platform = false;
};

struct Limits { float minObstacle, maxObstacle, reach, landingRise, landingDrop; };
constexpr Limits defaultLimits{0.50f, 1.70f, 1.02f, 0.22f, 0.42f};
constexpr float floorSkin = 0.025f;
constexpr float probeInset = 0.005f;
constexpr float heightTolerance = 0.0005f;

inline float absolute(float value) { return value < 0 ? -value : value; }

inline bool valid(const Vec& v) {
    return absolute(v.x) < 100000.0f && absolute(v.y) < 100000.0f && absolute(v.z) < 100000.0f;
}

inline Vec offset(const Vec& p, const Vec& forward, float along, float side, float up) {
    return {p.x + forward.x * along - forward.z * side, p.y + up,
            p.z + forward.z * along + forward.x * side};
}

inline bool horizontalUnit(const Vec& v) {
    return absolute(v.y) <= 0.001f && absolute(v.x * v.x + v.z * v.z - 1.0f) <= 0.005f;
}

inline bool support(const Hit& hit) {
    const Vec& n = hit.normal;
    const float lengthSquared = n.x * n.x + n.y * n.y + n.z * n.z;
    return !hit.moving && valid(hit.point) && lengthSquared > 0.75f && lengthSquared < 1.25f &&
           n.y > 0.0f && n.y * n.y >= 0.64f * lengthSquared;
}

inline bool floorWithin(Trace trace, void* world, const Vec& sample, float low, float high,
                        Hit& hit) {
    const Vec from = {sample.x, high, sample.z};
    const Vec to = {sample.x, low, sample.z};
    return trace(world, from, to, hit) == Solid && support(hit) &&
           hit.point.y >= low && hit.point.y <= high;
}

inline bool landingSupported(Trace trace, void* world, const Plan& route) {
    if (!trace || !valid(route.land) || !horizontalUnit(route.forward)) return false;
    const float ground = route.land.y - floorSkin;
    const float edge = route.radius + floorSkin;
    const float diagonal = edge * 0.70710678f;
    const float samples[][2] = {{0, 0}, {edge, 0}, {-edge, 0}, {0, edge}, {0, -edge},
                               {diagonal, diagonal}, {diagonal, -diagonal},
                               {-diagonal, diagonal}, {-diagonal, -diagonal}};
    const unsigned count = route.platform ? 9u : 5u;
    for (unsigned i = 0; i < count; ++i) {
        const auto& sample = samples[i];
        const Vec at = offset(route.land, route.forward, sample[0], sample[1], 0);
        Hit hit{};
        if (!floorWithin(trace, world, at, ground - 0.10f, ground + 0.08f, hit)) return false;
    }
    return true;
}

template<unsigned Positions, unsigned Levels>
inline bool corridorClear(Trace trace, void* world, const Vec& from, const Vec& to, const Vec& forward,
                          const float (&ring)[Positions][2], const float (&levels)[Levels]) {
    if (!trace || !valid(from) || !valid(to) || !horizontalUnit(forward)) return false;
    const float dx = to.x - from.x, dy = to.y - from.y, dz = to.z - from.z;
    if (dx * dx + dy * dy + dz * dz < 0.0000001f) return true;
    for (float height : levels) {
        for (const auto& p : ring) {
            const Vec a = offset(from, forward, p[0], p[1], height);
            const Vec b = offset(to, forward, p[0], p[1], height);
            Hit hit{};
            if (trace(world, a, b, hit) != Clear) return false;
        }
    }
    return true;
}

// Check the feet, torso and head at the centre and around the body perimeter.
// The engine's collision response must still own displacement between these samples.
inline bool routeClear(Trace trace, void* world, const Vec& from, const Vec& to, const Vec& forward, float radius) {
    // Sample just inside the native collider. A plane tangent to it must not
    // be reported as an intersection by the standing rise probes.
    const float edge = radius - probeInset;
    const float corner = edge * 0.70710678f;
    const float bodyRing[][2] = {{0, 0}, {edge, 0}, {-edge, 0}, {0, edge}, {0, -edge},
                                 {corner, corner}, {corner, -corner}, {-corner, corner}, {-corner, -corner}};
    constexpr float levels[] = {0.08f, 0.44f, 0.82f, 1.21f, 1.76f};
    return corridorClear(trace, world, from, to, forward, bodyRing, levels);
}

// Short-step recheck after full-route admission, for changing occupancy.
inline bool stepClear(Trace trace, void* world, const Vec& from, const Vec& to, const Vec& forward,
                      float radius = defaultRadius) {
    const float edge = radius - probeInset;
    const float ring[][2] = {{0, 0}, {edge, 0}, {-edge, 0}, {0, edge}, {0, -edge}};
    constexpr float levels[] = {0.08f, 0.82f, 1.76f};
    return corridorClear(trace, world, from, to, forward, ring, levels);
}

// A short fence may have an extremely narrow top. Apply the lip and continuous
// support tests only when that surface is to become the landing platform.
inline bool climbLip(Trace trace, void* world, const Vec& feet, const Vec& forward,
                     float faceDistance, float topOffset, float topHeight) {
    if (topOffset > 0.20f) return false;
    const Vec from{feet.x, topHeight - 0.08f, feet.z};
    Hit lip{};
    if (trace(world, from, offset(from, forward, faceDistance + topOffset + 0.04f, 0, 0), lip) != Solid ||
        lip.moving || !valid(lip.point) || !valid(lip.normal)) return false;
    const float along = (lip.point.x - feet.x) * forward.x + (lip.point.z - feet.z) * forward.z;
    const float oppose = -(lip.normal.x * forward.x + lip.normal.z * forward.z);
    return absolute(along - faceDistance) <= 0.15f && oppose >= 0.52f && absolute(lip.normal.y) <= 0.60f;
}

inline bool climbSurface(Trace trace, void* world, const Vec& feet, const Vec& forward,
                         float lip, float target, float lipHeight, float landingHeight,
                         float minTop, float maxTop, float& crest) {
    if (!(target >= lip)) return false;
    constexpr float stride = 0.10f;
    constexpr float seam = 0.105f;
    float previous = lipHeight;
    crest = lipHeight > landingHeight ? lipHeight : landingHeight;
    for (float along = lip + stride; along < target; along += stride) {
        const Vec at = offset(feet, forward, along, 0, 0);
        const float low = previous - seam > minTop ? previous - seam : minTop;
        const float high = previous + seam < maxTop ? previous + seam : maxTop;
        Hit floor{};
        if (!floorWithin(trace, world, at, low, high, floor)) return false;
        previous = floor.point.y;
        if (previous > crest) crest = previous;
    }
    return absolute(landingHeight - previous) <= seam;
}

inline bool plan(Trace trace, void* world, const Vec& feet, const Vec& forward, Plan& result,
                 const Limits& limits = defaultLimits, float radius = defaultRadius, Reject* reason = nullptr,
                 const Vec* takeoff = nullptr) {
    const auto reject = [reason](Reject value) { if (reason) *reason = value; return false; };
    if (!trace || !valid(feet) || (takeoff && !valid(*takeoff)) || !horizontalUnit(forward) ||
        !(radius > probeInset && radius <= .28f))
        return reject(Reject::Admission);
    if (!(limits.minObstacle >= .20f && limits.minObstacle <= .70f &&
          limits.maxObstacle >= .60f && limits.maxObstacle <= 1.85f &&
          limits.minObstacle <= limits.maxObstacle &&
          limits.reach >= .50f && limits.reach <= 1.50f &&
          limits.landingRise >= 0 && limits.landingRise <= .50f &&
          limits.landingDrop >= 0 && limits.landingDrop <= .80f)) return reject(Reject::Admission);
    Hit startFloor{};
    const Vec& launch = takeoff ? *takeoff : feet;
    if (!floorWithin(trace, world, launch, launch.y - 0.18f, launch.y + 0.10f, startFloor))
        return reject(Reject::Takeoff);
    const float groundHeight = startFloor.point.y;
    // Alternatives cover bumper/lid geometry and the part of a low obstacle
    // below the player's feet during a normal jump.
    const float frontHeights[] = {takeoff ? feet.y - 0.03f : feet.y + limits.minObstacle - 0.03f,
        groundHeight + 0.12f, groundHeight + limits.minObstacle - 0.03f, groundHeight + 0.60f};
    float distance = -1.0f;
    Reject badFace = Reject::NoObstacle;
    for (unsigned i = 0; i < sizeof(frontHeights)/sizeof(frontHeights[0]); ++i) {
        if (i && absolute(frontHeights[i] - frontHeights[0]) < 0.005f) continue;
        const Vec from{feet.x, frontHeights[i], feet.z};
        Hit face{};
        const TraceResult front = trace(world, from, offset(from, forward, limits.reach, 0, 0), face);
        if (front == Unavailable) return reject(Reject::Query);
        if (front != Solid) continue;
        if (face.moving || !valid(face.point) || !valid(face.normal)) return reject(Reject::Face);
        const float along = (face.point.x - feet.x) * forward.x + (face.point.z - feet.z) * forward.z;
        const float oppose = -(face.normal.x * forward.x + face.normal.z * forward.z);
        if (!(along <= limits.reach && oppose >= 0.52f && absolute(face.normal.y) <= 0.60f)) {
            badFace = Reject::Face;
            continue;
        }
        if (along < radius - probeInset) return reject(Reject::TooClose);
        distance = along;
        break;
    }
    if (distance < 0) return reject(badFace);

    float peak = 0.0f;
    float topOffset = -1.0f;
    constexpr float topSamples[] = {0.015f, 0.035f, 0.09f, 0.19f, 0.32f, 0.48f, 0.68f};
    for (float afterFace : topSamples) {
        const Vec at = offset(feet, forward, distance + afterFace, 0, 0);
        Hit top{};
        if (floorWithin(trace, world, at, groundHeight + limits.minObstacle - heightTolerance,
                        groundHeight + limits.maxObstacle + 0.04f, top)) {
            if (top.point.y > groundHeight + limits.maxObstacle + heightTolerance) return reject(Reject::Top);
            peak = top.point.y + 0.17f;
            topOffset = afterFace;
            break;
        }
    }
    if (topOffset < 0) return reject(Reject::Top);
    const float topHeight = peak - 0.17f;
    // The native jump can already have taken the soldier above the lip.
    if (peak < feet.y) peak = feet.y;

    Plan candidate{feet, {feet.x, peak, feet.z}, {}, {}, forward, radius, topHeight - groundHeight};
    if (!routeClear(trace, world, feet, candidate.rise, forward, radius)) return reject(Reject::Rise);
    const auto finish = [&]() {
        result = candidate;
        if (reason) *reason = Reject::None;
        return true;
    };
    const auto supportedLanding = [&](const Vec& target, const Hit& floor, float crossHeight) {
        candidate.cross = {target.x, crossHeight, target.z};
        candidate.land = {target.x, floor.point.y + floorSkin, target.z};
        return landingSupported(trace, world, candidate) &&
               routeClear(trace, world, candidate.cross, candidate.land, forward, radius);
    };
    constexpr float afterEdge[] = {0.64f, 0.82f, 1.00f, 1.18f, 1.36f};
    Reject failedLanding = Reject::Landing;
    for (float afterFace : afterEdge) {
        const Vec target = offset(feet, forward, distance + afterFace, 0, 0);
        Hit floor{};
        if (!floorWithin(trace, world, target, startFloor.point.y - limits.landingDrop, peak + 0.04f, floor) ||
            floor.point.y > startFloor.point.y + limits.landingRise) continue;
        if (!supportedLanding(target, floor, peak)) continue;
        // A farther target behind the wall uses the same crossing segment.
        if (routeClear(trace, world, candidate.rise, candidate.cross, forward, radius)) return finish();
        failedLanding = Reject::Cross;
        break;
    }
    // A wide obstacle can itself supply the landing. Its top already passed
    // the obstacle-height limit. The rise/drop settings apply to the ground
    // beyond the obstacle. Require the full standing footprint on this top.
    if (!climbLip(trace, world, feet, forward, distance, topOffset, topHeight)) return reject(failedLanding);
    candidate.platform = true;
    constexpr float platformSamples[] = {0.34f, 0.50f, 0.66f, 0.84f, 1.04f, 1.24f};
    for (float afterFace : platformSamples) {
        const Vec target = offset(feet, forward, distance + afterFace, 0, 0);
        Hit floor{};
        const float low = topHeight - 0.20f > groundHeight + limits.minObstacle - heightTolerance ?
            topHeight - 0.20f : groundHeight + limits.minObstacle - heightTolerance;
        const float maxTop = groundHeight + limits.maxObstacle + heightTolerance;
        if (!floorWithin(trace, world, target, low, maxTop, floor)) continue;
        float crest;
        if (!climbSurface(trace, world, feet, forward, distance + topOffset, distance + afterFace,
                          topHeight, floor.point.y, low, maxTop, crest)) continue;
        const float crossHeight = crest + 0.17f > peak ? crest + 0.17f : peak;
        if (!supportedLanding(target, floor, crossHeight)) continue;
        candidate.rise.y = crossHeight;
        if (crossHeight > peak && !routeClear(trace, world, feet, candidate.rise, forward, radius)) {
            failedLanding = Reject::Rise;
            continue;
        }
        if (routeClear(trace, world, candidate.rise, candidate.cross, forward, radius)) {
            candidate.obstacleHeight = crest - groundHeight;
            return finish();
        }
        failedLanding = Reject::Cross;
    }
    return reject(failedLanding);
}
} // namespace VaultGeometry
