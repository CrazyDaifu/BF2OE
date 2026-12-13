#define NOMINMAX
#include <windows.h>
#include "spatial_algorithm.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>
namespace aispatial {
int64_t now() { LARGE_INTEGER n; QueryPerformanceCounter(&n); return n.QuadPart; }
bool position(float x, float z) {
 return std::isfinite(x) && std::isfinite(z) && std::abs(x) <= 1000000.f && std::abs(z) <= 1000000.f;
}
bool usable(const Entity& e) { return e.id && e.observation_token && e.included == 1 && (e.team == 1 || e.team == 2) && position(e.x, e.z); }
bool usable(const Bot& a) { return a.id && a.observation_token && a.included == 1 && (a.team == 1 || a.team == 2) && position(a.x, a.z); }
Result header(const Snapshot& s) {
 Result r{};
 r.captureStartNs = s.captureStartNs; r.captureEndNs = s.captureEndNs; r.sourceScope = s.sourceScope; r.service_session = s.service_session; r.epoch = s.epoch; r.sequence = s.sequence; r.sceneRevision = s.sceneRevision; r.created = s.created;
 if (s.entities <= EntityCapacity && s.bots <= BotCapacity) { r.valid = 1; r.bots = s.bots; }
 return r;
}
Neighbors neighborHeader(const Bot& a) {
 Neighbors n{}; n.actor = a.id; n.observation_token = a.observation_token; n.team = a.team; n.valid = usable(a) ? 1u : 0u;
 return n;
}
// Independent brute-force oracle: direct all-pairs scan, no grid/cached geometry.
Result brute(const Snapshot& s) {
 Result r = header(s); if (!r.valid) return r;
 for (uint32_t b = 0; b < s.bots; ++b) {
  const Bot& a = s.actors[b]; Neighbors& n = r.neighbors[b]; n = neighborHeader(a); if (!n.valid) continue;
  for (uint32_t i = 0; i < s.entities; ++i) {
   const Entity& e = s.objects[i];
   if (!usable(e) || (e.id == a.id && e.observation_token == a.observation_token)) continue;
   const double dx = double(e.x) - a.x, dz = double(e.z) - a.z, distance = dx * dx + dz * dz;
   if (distance > RadiusSquared) continue;
   Nearest* nearest;
   if (e.team == a.team) { ++n.friendly; if (e.candidate_flag == 1) ++n.candidates; nearest = &n.friendTarget; }
   else { ++n.enemy; nearest = &n.enemyTarget; }
   if (!nearest->id || distance < nearest->distanceSquared ||
       (distance == nearest->distanceSquared && (e.id < nearest->id || (e.id == nearest->id && i < nearest->index)))) {
    *nearest = { e.id, e.observation_token, i, distance };
   }
  }
 }
 return r;
}
int cell(float p) { return static_cast<int>(std::floor(double(p) / Radius)); }
uint32_t bucket(int x, int z) { return (uint32_t(x) * 73856093u ^ uint32_t(z) * 19349663u) & (Buckets - 1); }
struct SpatialCache::Impl {
 bool initialized = false; uint32_t epoch = 0, count = 0;
 float x[EntityCapacity]{}, z[EntityCapacity]{};
 int heads[Buckets]{}, next[EntityCapacity]{}, cx[EntityCapacity]{}, cz[EntityCapacity]{};
 uint32_t bucketSizes[Buckets]{};
 public:
 Result compute(const Snapshot& s, bool adaptive = false) {
  Result r = header(s); if (!r.valid) return r;
  const int64_t compareStart = now();
  bool same = initialized && epoch == s.epoch && count == s.entities;
  if (same) for (uint32_t i = 0; i < s.entities; ++i) {
   if (std::memcmp(&x[i], &s.objects[i].x, sizeof(float)) || std::memcmp(&z[i], &s.objects[i].z, sizeof(float))) { same = false; break; }
  }
  r.compareTicks = now() - compareStart;
  const int64_t buildStart = now();
  if (!same) {
   std::fill(std::begin(heads), std::end(heads), -1);
   std::fill(std::begin(bucketSizes), std::end(bucketSizes), 0u);
   for (uint32_t i = 0; i < s.entities; ++i) {
    const Entity& e = s.objects[i]; x[i] = e.x; z[i] = e.z;
    if (!position(e.x, e.z)) continue;
    cx[i] = cell(e.x); cz[i] = cell(e.z); const uint32_t h = bucket(cx[i], cz[i]);
    next[i] = heads[h]; heads[h] = static_cast<int>(i);
    ++bucketSizes[h];
   }
   initialized = true; epoch = s.epoch; count = s.entities; r.rebuilt = 1;
  }
  r.buildTicks = now() - buildStart;
  const int64_t selectStart = now();
  uint64_t estimate = 0;
  if (adaptive) {
   for (uint32_t b = 0; b < s.bots; ++b) {
    const Bot& a = s.actors[b]; if (!usable(a)) continue;
    const int ax = cell(a.x), az = cell(a.z);
    for (int gx = ax - 1; gx <= ax + 1; ++gx) for (int gz = az - 1; gz <= az + 1; ++gz) estimate += bucketSizes[bucket(gx, gz)];
   }
  }
  r.selectTicks = now() - selectStart;
  if (adaptive && estimate > uint64_t(s.bots) * s.entities / 2) {
   const int64_t scanStart = now(); Result scanned = brute(s);
   scanned.compareTicks = r.compareTicks; scanned.buildTicks = r.buildTicks; scanned.selectTicks = r.selectTicks;
   scanned.rebuilt = r.rebuilt; scanned.usedBrute = 1; scanned.queryTicks = now() - scanStart;
   return scanned;
  }
  const int64_t queryStart = now();
  for (uint32_t b = 0; b < s.bots; ++b) {
   const Bot& a = s.actors[b]; Neighbors& n = r.neighbors[b]; n = neighborHeader(a); if (!n.valid) continue;
   const int ax = cell(a.x), az = cell(a.z);
   for (int gx = ax - 1; gx <= ax + 1; ++gx) for (int gz = az - 1; gz <= az + 1; ++gz) {
    for (int index = heads[bucket(gx, gz)]; index >= 0; index = next[index]) {
     const uint32_t i = static_cast<uint32_t>(index);
     if (cx[i] != gx || cz[i] != gz) continue; // hash collisions do not duplicate a cell
     const Entity& e = s.objects[i];
     if (!usable(e) || (e.id == a.id && e.observation_token == a.observation_token)) continue;
     const double dx = double(e.x) - a.x, dz = double(e.z) - a.z, d2 = dx * dx + dz * dz;
     if (d2 > RadiusSquared) continue;
     Nearest& target = e.team == a.team ? n.friendTarget : n.enemyTarget;
     if (e.team == a.team) { ++n.friendly; if (e.candidate_flag == 1) ++n.candidates; } else ++n.enemy;
     const bool earlier = e.id < target.id || (e.id == target.id && i < target.index);
     if (!target.id || d2 < target.distanceSquared || (d2 == target.distanceSquared && earlier)) target = { e.id, e.observation_token, i, d2 };
    }
   }
  }
  r.queryTicks = now() - queryStart; return r;
 }
};
bool nearestEqual(const Nearest& a, const Nearest& b) { return a.id == b.id && a.observation_token == b.observation_token && a.index == b.index && a.distanceSquared == b.distanceSquared; }
bool equal(const Result& a, const Result& b) {
 if (a.captureStartNs != b.captureStartNs || a.captureEndNs != b.captureEndNs || a.sourceScope != b.sourceScope || a.service_session != b.service_session || a.valid != b.valid || a.epoch != b.epoch || a.sequence != b.sequence || a.sceneRevision != b.sceneRevision || a.bots != b.bots || a.created != b.created) return false;
 for (uint32_t i = 0; i < a.bots; ++i) {
  const Neighbors& x = a.neighbors[i]; const Neighbors& y = b.neighbors[i];
  if (x.actor != y.actor || x.observation_token != y.observation_token || x.team != y.team || x.valid != y.valid || x.friendly != y.friendly || x.enemy != y.enemy || x.candidates != y.candidates || !nearestEqual(x.friendTarget, y.friendTarget) || !nearestEqual(x.enemyTarget, y.enemyTarget)) return false;
 }
 return true;
}

SpatialCache::SpatialCache():impl(new Impl) {}
SpatialCache::~SpatialCache() = default;
Result SpatialCache::compute(const Snapshot& s, bool adaptive) { return impl->compute(s, adaptive); }
}
