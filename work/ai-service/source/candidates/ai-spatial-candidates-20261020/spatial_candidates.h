#pragma once
#include "../ai-spatial-service-20261020/spatial_types.h"
namespace aicandidates {
using aispatial::Snapshot; using aispatial::Result;
constexpr uint32_t Words=(aispatial::EntityCapacity+63)/64;
struct Identity { uint32_t id, observation_token; };
struct CandidateSet {
 uint64_t service_session, captureStartNs, captureEndNs;
 uint32_t sourceScope, epoch, sequence, sceneRevision, entities, queries, valid;
 int64_t created;
 double margin;
 Identity entitiesIdentity[aispatial::EntityCapacity];
 Identity queriesIdentity[aispatial::BotCapacity];
 uint64_t bits[aispatial::BotCapacity][Words];
};
struct Stats {
 uint64_t worker_distance_tested=0, identity_probes=0, displacement_tested=0;
 uint64_t bounds_checked=0, candidate=0, distance_tested=0, skipped=0;
 uint64_t repair=0, new_token=0, fallback_queries=0;
 uint64_t fast_bound_queries=0, direct_candidate_visits=0;
 uint64_t validation_ns=0, mapping_ns=0, displacement_ns=0, query_ns=0, worker_ns=0;
};
enum class Outcome { Refined, BruteFallback, InvalidCurrent };
struct Refined { Result output{}; Stats stats{}; Outcome outcome=Outcome::InvalidCurrent; };
// Product margin in world units; no native perception, eligibility, or lifetime claim.
CandidateSet build(const Snapshot&,double margin,Stats* workerStats=nullptr);
// Retained submitted must be exactly the batch used to build the bitset.
// Computes current-observation geometry, never applies engine state.
Refined refine(const Snapshot& submitted,const CandidateSet&,const Snapshot& current);
Result brute(const Snapshot& current);
bool equal(const Result&,const Result&);
int run_tests();
}
