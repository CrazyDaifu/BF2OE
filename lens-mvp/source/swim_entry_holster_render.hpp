#pragma once

namespace bf2oe_swim_entry {
// One local first-person borrowed hierarchy. The matrix data remains owned by
// the native bridge and is valid for synchronous copy at the geometry boundary.
struct Draw {
    unsigned size;
    unsigned serial;
    void* item;
    void* mesh;
    const float* worldMatrices;
    unsigned maxParts;
};
static_assert(sizeof(Draw)==24,"x86 swim entry draw ABI");
using Read = int (__cdecl*)(Draw*);
using Enable = void (__cdecl*)(unsigned);
}

extern "C" int __cdecl BF2OESwimEntryGeometryRead(bf2oe_swim_entry::Draw* output);
// Nonzero is the verified live RendDX9 BundledMesh vtable address.
extern "C" void __cdecl BF2OESwimEntryGeometryEnable(unsigned bundledMeshVtable);
