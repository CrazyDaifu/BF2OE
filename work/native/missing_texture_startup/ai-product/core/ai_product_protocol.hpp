#pragma once
#include "ai_session_abi.hpp"
namespace bf2oe_ai_product {
using namespace bf2oe_ai_session;
enum : Word { CommandMagic=0x32504341u, CommandVersion=2, CommandBytes=128,
    SnapshotOp=1, ClaimLaneOp=2, RetireLaneOp=3, ReleaseOp=4, StopOp=5, AcquireLeaseOp=6, CancelUnstartedOp=7, BeginPreflightOp=8, EndPreflightOp=9,
    DoneProof=1, CaptureRestoredProof=2, CaptureFreedProof=4, WorkersExitedProof=8,
    ByeMatchedProof=16, PendingEmptyProof=32, DispatchInactiveProof=64, AllProof=127, NeverTargetProof=128, WorkersNeverStartedProof=256, PreparedWithoutWorkersProof=359,
    OwnerMismatch=0x100, OwnerStillRunning=0x101, ProofIncomplete=0x102,
    AdmissionClosed=0x103, EventQueueFull=0x104, NativeIdentityMismatch=0x105,
    EventReady=1, EventStop=2, EventReleased=3 };
struct Command { Word w[32]; };
struct Response { Word w[32]; };
static_assert(sizeof(Command)==128 && sizeof(Response)==128,"ACP2 fixed framing");
struct Event { Word type; Snapshot snapshot; };
inline SessionToken command_session(const Command& c) noexcept {
    return SessionToken{ModuleToken{Id{c.w[5],c.w[6]}},Id{c.w[7],c.w[8]}};
}
inline LeaseToken command_lease(const Command& c) noexcept {
    return LeaseToken{command_session(c),Id{c.w[9],c.w[10]}};
}
inline StopToken command_stop(const Command& c) noexcept {
    return StopToken{command_session(c),Id{c.w[11],c.w[12]}};
}
} // namespace bf2oe_ai_product
