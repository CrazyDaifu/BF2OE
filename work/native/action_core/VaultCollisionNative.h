#pragma once

#include "VaultGeometry.h"

namespace VaultCollisionNative {
using namespace VaultGeometry;

// B420 ObjectManager::intersectLine calls these slots with the x86 thiscall ABI.
// The ignored root covers the infantry and its attached objects.
struct Filter;
struct FilterTable {
    bool (__fastcall* acceptsObject)(Filter*, void*, void*);
    u32 (__fastcall* requiredFlags)(Filter*, void*);
    bool (__fastcall* acceptsCull)(Filter*, void*, void*);
    bool (__fastcall* acceptsSurface)(Filter*, void*, int);
};
struct Filter { const FilterTable* table; void* ignoredRoot; };

static_assert(sizeof(FilterTable) == 16 && sizeof(Vec) == 12, "B420 line query ABI");

constexpr u32 collisionFlag = 0x100u;
constexpr u32 disabledFlag = 0x1u;

static void* rootObject(void* object) {
    return engine<PtrMethod>(0x71ae20)(object);
}

static bool fixedCollider(void* object) {
    // Late-added scene props can use the dynamic query tree, even when
    // their native node has no motion update. Admit only that exact node.
    if (field<void*>(object, 0x28) || rootObject(object) != object) return false;
    void* node = field<void*>(object, 0x44);
    return node && field<void*>(node, 0) == engine<void*>(0x917df8) &&
           field<void*>(node, 0x10) == object && field<u8>(node, 0x0c) != 0 &&
           method<void*>(node, 0x130) == engine<void*>(0x5ab2b0);
}

static bool __fastcall acceptsObject(Filter* filter, void*, void* object) {
    return object && (field<u32>(object, 4) & (collisionFlag | disabledFlag)) == collisionFlag &&
           rootObject(object) != filter->ignoredRoot;
}

static u32 __fastcall requiredFlags(Filter*, void*) { return collisionFlag; }
static bool __fastcall acceptsCull(Filter*, void*, void*) { return true; }
static bool __fastcall acceptsSurface(Filter*, void*, int) { return true; }

static const FilterTable filterTable = {acceptsObject, requiredFlags, acceptsCull, acceptsSurface};

using Line = bool (__thiscall*)(void*, void*&, Vec&, Vec&, int&, const Vec&, const Vec&,
                                Filter*, bool, bool, bool, bool, u32);
using GetLod = int (__thiscall*)(void*);
using SetLod = void (__thiscall*)(void*, int);

static bool casting;

struct CastScope {
    void* manager;
    int originalLod;
    CastScope(void* owner, int lod) : manager(owner), originalLod(lod) {
        casting = true;
        if (originalLod != 2) engine<SetLod>(0x729160)(manager, 2);
    }
    ~CastScope() {
        if (originalLod != 2) engine<SetLod>(0x729160)(manager, originalLod);
        casting = false;
    }
};

static bool intersect(void* manager, Filter& filter, const Vec& from, const Vec& delta,
                      bool includeDynamic, void*& object, Hit& hit) {
    int part = 0;
    return engine<Line>(0x726f40)(manager, object, hit.point, hit.normal, part, from, delta,
                                 &filter, includeDynamic, false, true, true, 0u);
}

static bool pointOnSegment(const Vec& from, const Vec& delta, float lengthSquared, const Vec& p) {
    if (!valid(p)) return false;
    const Vec relative = {p.x - from.x, p.y - from.y, p.z - from.z};
    const float t = (relative.x * delta.x + relative.y * delta.y + relative.z * delta.z) / lengthSquared;
    if (!(t >= -0.005f && t <= 1.005f)) return false;
    const float x = relative.x - t * delta.x, y = relative.y - t * delta.y, z = relative.z - t * delta.z;
    return x * x + y * y + z * z <= 0.0004f;
}

// Call synchronously on the local infantry update thread. The native manager
// reuses candidate vectors, so the filter and the second query cannot reenter it.
static TraceResult trace(void* actor, const Vec& from, const Vec& to, Hit& hit) {
    if (casting || !actor || !valid(from) || !valid(to)) return Unavailable;
    const Vec delta{to.x - from.x, to.y - from.y, to.z - from.z};
    const float lengthSquared = delta.x * delta.x + delta.y * delta.y + delta.z * delta.z;
    if (lengthSquared < 0.0000001f || lengthSquared > 16.0f) return Unavailable;

    void* manager = *engine<void**>(0xa08f58);
    void* terrain = *engine<void**>(0xa07e28);
    if (!manager || !terrain || field<void*>(manager, 0) != engine<void*>(0x9202e0) ||
        field<void*>(terrain, 0) != engine<void*>(0x917060) ||
        !field<void*>(manager, 0x8) || !field<void*>(manager, 0x10)) return Unavailable;
    void* ignoredRoot = rootObject(actor);
    if (!ignoredRoot) return Unavailable;
    const int lod = engine<GetLod>(0x63c880)(manager);
    if (lod != -1 && lod != 2) return Unavailable;

    // Ladder and zipline probes use the same native override for soldier collision.
    CastScope positionLod(manager, lod);
    Filter filter{&filterTable, ignoredRoot};
    void* object = nullptr;
    if (!intersect(manager, filter, from, delta, true, object, hit)) return Clear;
    if (!pointOnSegment(from, delta, lengthSquared, hit.point) || !valid(hit.normal)) return Unavailable;
    hit.moving = false;
    if (object) {
        // Other objects returned only by the dynamic culler still block
        // the corridor, but cannot supply takeoff or landing support.
        void* staticObject = nullptr;
        Hit staticHit{};
        hit.moving = !intersect(manager, filter, from, delta, false, staticObject, staticHit) ||
                     staticObject != object || !pointOnSegment(from, delta, lengthSquared, staticHit.point) ||
                     absolute(staticHit.point.x - hit.point.x) > 0.02f ||
                     absolute(staticHit.point.y - hit.point.y) > 0.02f ||
                     absolute(staticHit.point.z - hit.point.z) > 0.02f;
        if (hit.moving && fixedCollider(object)) hit.moving = false;
    }
    return Solid;
}
} // namespace VaultCollisionNative
