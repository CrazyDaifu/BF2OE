#pragma once
#include <cstdint>
namespace aispatial {
constexpr uint32_t EntityCapacity = 1024, BotCapacity = 128, Buckets = 2048;
constexpr double Radius = 80.0, RadiusSquared = Radius * Radius;
struct Entity { uint32_t id, observation_token, team, included, candidate_flag; float x, z; };
struct Bot { uint32_t id, observation_token, team, included; float x, z; };
struct Snapshot {
 uint64_t service_session;
 uint64_t captureStartNs, captureEndNs;
 uint32_t sourceScope;
 uint32_t epoch, sequence, sceneRevision, entities, bots;
 int64_t created;
 Entity objects[EntityCapacity]; Bot actors[BotCapacity];
};
struct Nearest { uint32_t id, observation_token, index; double distanceSquared; };
struct Neighbors {
 uint32_t actor, observation_token, team, valid, friendly, enemy, candidates;
 Nearest friendTarget, enemyTarget;
};
struct Result {
 uint64_t service_session;
 uint64_t captureStartNs, captureEndNs;
 uint32_t sourceScope;
 uint32_t epoch, sequence, sceneRevision, bots, valid;
 int64_t created, compareTicks, buildTicks, selectTicks, queryTicks;
 uint32_t rebuilt, usedBrute;
 Neighbors neighbors[BotCapacity];
};
}
