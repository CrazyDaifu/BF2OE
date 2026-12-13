#pragma once
#include "spatial_types.h"
#include <memory>
namespace aispatial {
int64_t now();
Result brute(const Snapshot&);
bool equal(const Result&, const Result&);
class SpatialCache {
 struct Impl; std::unique_ptr<Impl> impl;
 public: SpatialCache(); ~SpatialCache(); Result compute(const Snapshot&, bool adaptive = true);
};
}
