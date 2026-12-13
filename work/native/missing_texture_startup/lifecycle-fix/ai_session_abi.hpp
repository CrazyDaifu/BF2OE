#pragma once
#include <stdint.h>
#include <stddef.h>

// AIL2, x86 target addresses, fixed-width wire values. No pointers, bools,
// compiler-sized enums, atomics or C++ containers cross the ABI boundary.
// A snapshot is an observation, NEVER an owning reference or admission token.
namespace bf2oe_ai_session {
typedef uint32_t Word;
struct Id { Word low, high; };
struct ModuleToken { Id incarnation; };
struct SessionToken { ModuleToken module; Id nonce; };
struct LeaseToken { SessionToken session; Id lease; };
struct StopToken { SessionToken session; Id request; };
struct ExecutionToken { LeaseToken owner; Id ticket; Word slot, lane; };

enum : Word {
    AbiMagic = 0x324c4941u, AbiVersion = 2, SessionReferencePolicy = 2,
    LaneCount = 2, BothLanes = 3, ExecutionCapacity = 32
};
enum Phase : Word {
    Unbound = 0, ModuleBound = 1, ModuleInitSucceeded = 2,
    SessionPreparing = 3, MapReady = 4, StopRequested = 5,
    Retired = 6, Released = 7, LoadSucceeded = 8
};
enum Operation : Word { Idle = 0, AcquiringReference = 1, ReleasingReference = 2 };
enum TransitionVerdict : Word { TransitionPending = 0, GrantTransition = 1, TransitionRejected = 2 };
enum Status : Word {
    Ok = 0, InvalidInput = 1, StaleToken = 2, WrongPhase = 3,
    Busy = 4, Stopped = 5, AlreadyOwned = 6, NoLease = 7,
    Capacity = 8, AlreadyCompleted = 9, NotQuiescent = 10,
    NotRetired = 11, PlatformFailure = 12, ModuleMismatch = 13,
    IdExhausted = 14, AlreadyReleased = 15
};

struct Snapshot {
    Word magic, version, bytes, policy;
    Word moduleBase, imageBytes, anchorRva, phase;
    SessionToken session;
    Id lease;
    Word stopRequested, retiredLanes, executions[LaneCount];
    Word ownedModule, operation, lastStatus, platformError;
    Id stopRequest;
};

static_assert(sizeof(Word) == 4 && sizeof(Id) == 8, "AIL2 word layout");
static_assert(sizeof(ModuleToken) == 8 && sizeof(SessionToken) == 16,
              "AIL2 identity layout");
static_assert(sizeof(LeaseToken) == 24 && sizeof(ExecutionToken) == 40,
              "AIL2 token layout");
static_assert(sizeof(StopToken) == 24, "AIL2 stop token layout");
static_assert(sizeof(Snapshot) == 96 && alignof(Snapshot) == 4,
              "AIL2 snapshot layout");
static_assert(offsetof(Snapshot, session) == 32 &&
              offsetof(Snapshot, lease) == 48 &&
              offsetof(Snapshot, ownedModule) == 72 &&
              offsetof(Snapshot, stopRequest) == 88,
              "AIL2 snapshot offsets");

inline bool same(Id a, Id b) noexcept { return a.low == b.low && a.high == b.high; }
inline bool same(ModuleToken a, ModuleToken b) noexcept { return same(a.incarnation, b.incarnation); }
inline bool same(SessionToken a, SessionToken b) noexcept { return same(a.module, b.module) && same(a.nonce, b.nonce); }
inline bool same(LeaseToken a, LeaseToken b) noexcept { return same(a.session, b.session) && same(a.lease, b.lease); }
inline bool same(StopToken a, StopToken b) noexcept { return same(a.session, b.session) && same(a.request, b.request); }
inline bool zero(Id id) noexcept { return !id.low && !id.high; }

// Process-lifetime monotonic counters: fail closed instead of wrapping/reusing.
inline bool next_id(Id current, Id& next) noexcept {
    if (current.low == UINT32_MAX && current.high == UINT32_MAX) return false;
    next = current;
    if (++next.low == 0) ++next.high;
    return true;
}
} // namespace bf2oe_ai_session
