#pragma once
#include "spatial_types.h"
namespace aispatial {
enum class Remember { Recorded, Busy, Invalid, ReusedBatch };
enum class Decision {
 DiagnosticAccepted, NoPending, AlreadyConsumed, Session, Epoch, Sequence,
 InvalidSnapshot, InvalidResult, Metadata, Future, Expired, Membership,
 Team, Position, Attributes, SceneRevision, QueryIdentity, TargetIdentity, Counts
};
const char* decision_name(Decision);
// Single host owner. No waits, heap allocation, native calls, or engine adoption.
class ShadowConsumer {
 Snapshot pending{};
 bool occupied = false, hasConsumed = false;
 uint64_t consumedSession = 0;
 uint32_t consumedEpoch = 0, consumedSequence = 0;
 public:
 Remember remember_submitted(const Snapshot&, uint64_t serviceSession);
 Decision inspect(const Result&, const Snapshot& current, uint64_t currentServiceSession,
                  int64_t nowQpc, int64_t maxAgeQpc);
 // Explicitly abandon pending work on lifecycle changes; duplicate history remains.
 void cancel_pending() { occupied = false; }
 bool has_pending() const { return occupied; }
};
int run_consumer_tests();
}
