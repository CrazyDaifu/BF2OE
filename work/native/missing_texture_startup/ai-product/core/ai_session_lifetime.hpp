#pragma once
#include "ai_session_abi.hpp"

namespace bf2oe_ai_session {
struct RetainResult { Word acquiredModule, error; bool succeeded; };
struct ReleaseResult { Word error; bool succeeded; };

// Platform contract (all methods non-throwing):
//   lock()/unlock(): the SAME process-local, host-resident exclusive gate.
//   retain_from_address(Word): ordinary incremented module reference; nonzero
//     acquiredModule ALWAYS means one reference was acquired, even on an error.
//   release_module(Word): failure MUST mean the reference was not consumed.
// Loader calls happen outside the gate, with an in-flight reservation inside it.
// A failed/ambiguous ownership operation must not pretend success. Never use a
// timeout or a counter reset as an unload proof. No destructor does cleanup.
//
// Integration is implemented by ai_product_coordinator.hpp + native runtime;
// this low-level Controller itself intentionally does not discover engine state:
// * A process-lifetime controller in the MAIN/host image, not the AI DLL.
// * The native owner keeps the verified image loaded across bind/init/ready and
//   retain completion, including ready-to-stop races. One shared engine gate
//   must exclude native deinit/unload during this span.
// * Actual map readiness, map-request barrier, worker retirement/join and native
//   deinit/FreeLibrary ordering. This class does NOT discover/approve any of them.
// * end_execution is called by host code AFTER returning from the tracked DLL
//   call, not from a DLL epilogue. Retirement receipts are issued by a supervisor
//   after real lane retirement, never self-issued by a still-running worker.
// * Never call loader operations under DllMain/loader lock or a worker callback.
template<class Platform> class Controller {
    Platform& platform_;
    Snapshot state_{};
    Id incarnationCounter_{}, sessionCounter_{}, leaseCounter_{}, ticketCounter_{};
    Id stopCounter_{}, reservedStopRequest_{};
    ExecutionToken executions_[ExecutionCapacity]{};
    struct Guard {
        Platform& p;
        explicit Guard(Platform& p_) noexcept : p(p_) { p.lock(); }
        ~Guard() noexcept { p.unlock(); }
        Guard(const Guard&) = delete;
        Guard& operator=(const Guard&) = delete;
    };
    bool module_matches(ModuleToken t) const noexcept {
        return state_.phase != Unbound && !zero(t.incarnation) && same(t, state_.session.module);
    }
    bool session_matches(SessionToken t) const noexcept {
        return module_matches(t.module) && !zero(t.nonce) && same(t, state_.session);
    }
    LeaseToken lease_token() const noexcept { return LeaseToken{state_.session, state_.lease}; }
    bool lease_matches(LeaseToken t) const noexcept {
        return session_matches(t.session) && !zero(t.lease) && same(t, lease_token());
    }
    bool stop_matches(StopToken t) const noexcept {
        return session_matches(t.session) && !zero(t.request) &&
               same(t.request, state_.stopRequest) && state_.stopRequested;
    }
    Status result(Status status, Word error = 0) noexcept {
        state_.lastStatus = status; state_.platformError = error; return status;
    }
    void maybe_retired() noexcept {
        if (state_.stopRequested && state_.retiredLanes == BothLanes &&
            !state_.executions[0] && !state_.executions[1] && state_.operation == Idle)
            state_.phase = Retired;
    }
    void close_admission() noexcept {
        state_.stopRequested = 1; state_.stopRequest = reservedStopRequest_;
        state_.phase = StopRequested;
        // A native ready candidate may exist with NO controller/service ever
        // acquiring a lease. Closing admission under this gate proves there can
        // be no executions/lanes admitted by us. Grant without fabricating two
        // retirement receipts. An in-flight or previously attempted acquisition
        // is deliberately NOT this path; its outstanding work/debt is retained.
        if (zero(state_.lease) && !state_.ownedModule && state_.operation == Idle &&
            !state_.executions[0] && !state_.executions[1])
            state_.phase = Released;
    }
public:
    explicit Controller(Platform& p) noexcept : platform_(p) {
        state_.magic = AbiMagic; state_.version = AbiVersion;
        state_.bytes = sizeof(Snapshot); state_.policy = SessionReferencePolicy;
    }
    Controller(const Controller&) = delete;
    Controller& operator=(const Controller&) = delete;

    // The identity/path/hash/export join belongs to the existing verified route.
    // anchorRva must identify a byte INSIDE the identity-verified loaded module.
    Status bind_verified_module(Word base, Word bytes, Word anchorRva, ModuleToken& out) noexcept {
        out = ModuleToken{};
        Guard g(platform_);
        if (!base || !bytes || anchorRva >= bytes || bytes > UINT32_MAX - base)
            return result(InvalidInput);
        if (state_.phase != Unbound || state_.ownedModule || state_.operation != Idle)
            return result(WrongPhase);
        Id incarnation{};
        if (!next_id(incarnationCounter_, incarnation)) return result(IdExhausted);
        incarnationCounter_ = incarnation;
        state_.moduleBase = base; state_.imageBytes = bytes; state_.anchorRva = anchorRva;
        state_.session = SessionToken{ModuleToken{incarnation}, Id{}};
        state_.lease = Id{}; state_.stopRequested = 0; state_.retiredLanes = 0;
        state_.stopRequest = Id{};
        state_.phase = ModuleBound;
        out = state_.session.module;
        return result(Ok);
    }
    // Only the actual successful native initDll return may produce this receipt.
    // It is NOT map readiness; neither CRT init nor initDll is called here.
    Status module_init_succeeded(ModuleToken module) noexcept {
        Guard g(platform_);
        if (!module_matches(module)) return result(StaleToken);
        if (state_.phase != ModuleBound) return result(WrongPhase);
        state_.phase = ModuleInitSucceeded;
        return result(Ok);
    }
    Status begin_session(ModuleToken module, SessionToken& out) noexcept {
        out = SessionToken{};
        Guard g(platform_);
        if (!module_matches(module)) return result(StaleToken);
        if (state_.phase != ModuleInitSucceeded) return result(WrongPhase);
        Id nonce{}, stop{};
        if (!next_id(sessionCounter_, nonce) || !next_id(stopCounter_, stop)) return result(IdExhausted);
        sessionCounter_ = nonce; state_.session.nonce = nonce;
        stopCounter_ = stop; reservedStopRequest_ = stop;
        state_.phase = SessionPreparing; out = state_.session;
        return result(Ok);
    }
    // Inner load success (4CEA60 AL=1 && server+100==2) can still be followed by
    // outer 4CABD0/4C7F90 failure and immediate unload. It cannot admit workers.
    Status confirm_load_succeeded(SessionToken session) noexcept {
        Guard g(platform_);
        if (!session_matches(session)) return result(StaleToken);
        if (state_.stopRequested) return result(Stopped);
        if (state_.phase != SessionPreparing) return result(WrongPhase);
        state_.phase = LoadSucceeded;
        return result(Ok);
    }
    // Product supplies this receipt only after the ENTIRE outer menu/load transaction
    // succeeds and returns to a safe main-thread tick, same generation, no newer
    // transition/stop and final native state revalidated. Inner load success or
    // an init success is insufficient; Product.safe_tick supplies this proof.
    Status confirm_map_ready(SessionToken session) noexcept {
        Guard g(platform_);
        if (!session_matches(session)) return result(StaleToken);
        if (state_.stopRequested) return result(Stopped);
        if (state_.phase != LoadSucceeded) return result(WrongPhase);
        state_.phase = MapReady;
        return result(Ok);
    }
    Status acquire_lease(SessionToken session, LeaseToken& out) noexcept {
        out = LeaseToken{};
        Word address = 0;
        {
            Guard g(platform_);
            if (!session_matches(session)) return result(StaleToken);
            if (state_.stopRequested) return result(Stopped);
            if (state_.phase != MapReady) return result(WrongPhase);
            if (state_.operation != Idle) return result(Busy);
            if (state_.ownedModule) return result(AlreadyOwned);
            Id lease{};
            if (!next_id(leaseCounter_, lease)) return result(IdExhausted);
            leaseCounter_ = lease; state_.lease = lease;
            state_.operation = AcquiringReference;
            address = state_.moduleBase + state_.anchorRva;
        }
        const RetainResult retained = platform_.retain_from_address(address);
        Guard g(platform_);
        // No bind/unbind/release can pass while this reservation is outstanding.
        state_.operation = Idle;
        state_.ownedModule = retained.acquiredModule;
        if (!retained.succeeded || !retained.acquiredModule || retained.acquiredModule != state_.moduleBase) {
            // Even a wrong-module/partial result is owned debt, not a discarded
            // handle. Admission closes; only the normal retirement path releases.
            close_admission();
            maybe_retired();
            return result(retained.succeeded && retained.acquiredModule ? ModuleMismatch : PlatformFailure, retained.error);
        }
        if (state_.stopRequested) {
            maybe_retired();
            return result(Stopped); // reference retained, but no usable lease issued
        }
        out = lease_token();
        return result(Ok);
    }
    Status begin_execution(LeaseToken lease, Word lane, ExecutionToken& out) noexcept {
        out = ExecutionToken{};
        Guard g(platform_);
        if (!lease_matches(lease)) return result(StaleToken);
        if (lane >= LaneCount) return result(InvalidInput);
        if (state_.stopRequested) return result(Stopped);
        if (state_.phase != MapReady || state_.operation != Idle || !state_.ownedModule)
            return result(NoLease);
        Word slot = 0;
        while (slot < ExecutionCapacity && !zero(executions_[slot].ticket)) ++slot;
        if (slot == ExecutionCapacity) return result(Capacity);
        Id ticket{};
        if (!next_id(ticketCounter_, ticket)) return result(IdExhausted);
        ticketCounter_ = ticket;
        out = ExecutionToken{lease, ticket, slot, lane};
        executions_[slot] = out; ++state_.executions[lane];
        return result(Ok);
    }
    Status end_execution(ExecutionToken execution) noexcept {
        Guard g(platform_);
        if (!lease_matches(execution.owner)) return result(StaleToken);
        if (execution.slot >= ExecutionCapacity || execution.lane >= LaneCount || zero(execution.ticket))
            return result(InvalidInput);
        const ExecutionToken& live = executions_[execution.slot];
        if (!same(live.ticket, execution.ticket) || !same(live.owner, execution.owner) || live.lane != execution.lane)
            return result(AlreadyCompleted);
        // Exact unique ticket, not just a reusable lane/count token.
        executions_[execution.slot] = ExecutionToken{};
        --state_.executions[execution.lane];
        return result(Ok);
    }
    // Call at the proven map-request barrier BEFORE native map teardown starts.
    // This closes admission atomically with every begin/acquire operation.
    Status request_stop_once(SessionToken session, StopToken& out) noexcept {
        out = StopToken{};
        Guard g(platform_);
        if (!session_matches(session)) return result(StaleToken);
        if (state_.stopRequested) {
            out = StopToken{state_.session, state_.stopRequest};
            return result(Ok);
        }
        if (state_.phase != SessionPreparing && state_.phase != LoadSucceeded && state_.phase != MapReady)
            return result(WrongPhase);
        close_admission();
        out = StopToken{state_.session, state_.stopRequest};
        return result(Ok);
    }
    Status request_stop(SessionToken session) noexcept {
        StopToken ignored{};
        return request_stop_once(session, ignored);
    }
    // Both native barriers cache the SAME full StopToken. A snapshot phase, an
    // old successful release or matching base address is never a permit.
    TransitionVerdict query_transition(StopToken stop) noexcept {
        Guard g(platform_);
        if (!stop_matches(stop)) return TransitionRejected;
        return state_.phase == Released && !state_.ownedModule && state_.operation == Idle &&
               (state_.retiredLanes == BothLanes || zero(state_.lease)) &&
               !state_.executions[0] && !state_.executions[1]
            ? GrantTransition : TransitionPending;
    }
    // For the no-session branch only. The host's shared engine-owner gate must
    // prevent begin_session/autostart between this observation and transition.
    // There is no fabricated retirement receipt and no wait for nonexistent lanes.
    bool has_session_or_debt() noexcept {
        Guard g(platform_);
        return (state_.phase != Unbound && !zero(state_.session.nonce)) ||
               state_.ownedModule || state_.operation != Idle;
    }
    // Supervisor receipt: a successful join/known-never-started lane AND every
    // relevant callback/RPC has actually returned to host code. No auto-retire.
    Status confirm_lane_retired(StopToken stop, Word lane) noexcept {
        Guard g(platform_);
        if (!stop_matches(stop)) return result(StaleToken);
        if (lane >= LaneCount) return result(InvalidInput);
        if (state_.phase == Released) return result(AlreadyReleased);
        if (!state_.stopRequested) return result(WrongPhase);
        if (state_.operation != Idle) return result(Busy);
        if (state_.executions[lane]) return result(NotQuiescent);
        state_.retiredLanes |= Word(1) << lane;
        maybe_retired();
        return result(Ok);
    }
    Status release_retired_reference(StopToken stop) noexcept {
        Word owned = 0;
        {
            Guard g(platform_);
            if (!stop_matches(stop)) return result(StaleToken);
            if (state_.phase == Released) return result(AlreadyReleased);
            if (state_.operation != Idle) return result(Busy);
            if (state_.phase != Retired || state_.retiredLanes != BothLanes ||
                state_.executions[0] || state_.executions[1]) return result(NotRetired);
            owned = state_.ownedModule;
            if (!owned) { state_.phase = Released; return result(Ok); }
            state_.operation = ReleasingReference;
        }
        const ReleaseResult released = platform_.release_module(owned);
        Guard g(platform_);
        state_.operation = Idle;
        if (!released.succeeded) return result(PlatformFailure, released.error);
        // Only a confirmed release consumes the debt. Never clear before call.
        state_.ownedModule = 0; state_.phase = Released;
        return result(Ok);
    }
    // Separate native-owner receipt: its own deinit/FreeLibrary sequence ended
    // and actual unload is established. Our extra-reference release is NOT this
    // proof. Do not manufacture this receipt from a successful FreeLibrary alone.
    Status confirm_native_module_unloaded(ModuleToken module) noexcept {
        Guard g(platform_);
        if (!module_matches(module)) return result(StaleToken);
        if (state_.operation != Idle || state_.ownedModule) return result(Busy);
        if (state_.phase != Released && state_.phase != ModuleBound && state_.phase != ModuleInitSucceeded)
            return result(WrongPhase);
        state_.phase = Unbound; state_.moduleBase = 0; state_.imageBytes = 0; state_.anchorRva = 0;
        return result(Ok);
    }
    // Copy via the same gate (or a host RPC that takes it). Do NOT expose a raw
    // mutable Record and infer safe admission from two ReadProcessMemory reads.
    Snapshot snapshot() noexcept { Guard g(platform_); return state_; }
};
} // namespace bf2oe_ai_session
