#include "ai_session_lifetime.hpp"
#include <atomic>
#include <condition_variable>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <mutex>
#include <thread>
#include <vector>

using namespace bf2oe_ai_session;
#define CHECK(x) do { if (!(x)) { std::cerr << __FILE__ << ':' << __LINE__ << " CHECK " #x " failed\n"; std::abort(); } } while (0)

struct Rendezvous {
    std::mutex mutex;
    std::condition_variable changed;
    bool arrived = false, proceed = false;
    void enter() { std::unique_lock<std::mutex> l(mutex); arrived = true; changed.notify_all(); changed.wait(l, [&]{ return proceed; }); }
    void wait() { std::unique_lock<std::mutex> l(mutex); changed.wait(l, [&]{ return arrived; }); }
    void resume() { std::lock_guard<std::mutex> l(mutex); proceed = true; changed.notify_all(); }
};
struct FakePlatform {
    std::mutex gate;
    std::atomic<unsigned> retains{0}, releases{0}, refs{0};
    Word returnedModule = 0x10000000, retainError = 0, releaseError = 0;
    bool retainSuccess = true, releaseSuccess = true;
    std::function<void()> onRetain, onRelease;
    void lock() noexcept { gate.lock(); }
    void unlock() noexcept { gate.unlock(); }
    RetainResult retain_from_address(Word address) noexcept {
        CHECK(address == 0x10000100); ++retains;
        if (onRetain) onRetain();
        if (returnedModule) ++refs;
        return RetainResult{returnedModule, retainError, retainSuccess};
    }
    ReleaseResult release_module(Word module) noexcept {
        CHECK(module == returnedModule); ++releases;
        if (onRelease) onRelease();
        if (releaseSuccess) { CHECK(refs != 0); --refs; }
        return ReleaseResult{releaseError, releaseSuccess};
    }
};
typedef Controller<FakePlatform> Core;
struct Fixture {
    FakePlatform platform;
    Core core{platform};
    ModuleToken module{};
    SessionToken session{};
    LeaseToken lease{};
    StopToken stop{};
    void bind() { CHECK(core.bind_verified_module(0x10000000, 0x10000, 0x100, module) == Ok); }
    void prepare() { bind(); CHECK(core.module_init_succeeded(module) == Ok); CHECK(core.begin_session(module, session) == Ok); }
    void ready() { prepare(); CHECK(core.confirm_load_succeeded(session) == Ok); CHECK(core.confirm_map_ready(session) == Ok); }
    void own() { ready(); CHECK(core.acquire_lease(session, lease) == Ok); }
    void stop_now() { CHECK(core.request_stop_once(session, stop) == Ok); }
    void retire() { CHECK(core.confirm_lane_retired(stop, 0) == Ok); CHECK(core.confirm_lane_retired(stop, 1) == Ok); }
    void finish() { stop_now(); retire(); CHECK(core.release_retired_reference(stop) == Ok); }
};

void phase_receipts_are_distinct() {
    Fixture f; CHECK(!f.core.has_session_or_debt()); f.bind();
    CHECK(!f.core.has_session_or_debt());
    SessionToken none{}; LeaseToken lease{};
    CHECK(f.core.acquire_lease(none, lease) == StaleToken);
    CHECK(f.core.begin_session(f.module, f.session) == WrongPhase);
    CHECK(f.core.module_init_succeeded(f.module) == Ok);
    CHECK(!f.core.has_session_or_debt());
    CHECK(f.core.snapshot().phase == ModuleInitSucceeded);
    CHECK(f.core.begin_session(f.module, f.session) == Ok);
    CHECK(f.core.has_session_or_debt());
    CHECK(f.core.confirm_map_ready(f.session) == WrongPhase);
    CHECK(f.core.acquire_lease(f.session, lease) == WrongPhase);
    CHECK(f.core.confirm_load_succeeded(f.session) == Ok);
    CHECK(f.core.snapshot().phase == LoadSucceeded);
    CHECK(f.core.acquire_lease(f.session, lease) == WrongPhase);
    CHECK(f.platform.retains == 0);
    // Inner success followed by outer failure cannot be revived into ready.
    f.stop_now(); CHECK(f.core.confirm_map_ready(f.session) == Stopped);
    CHECK(f.core.acquire_lease(f.session, lease) == Stopped);
    CHECK(f.core.query_transition(f.stop) == GrantTransition);
    CHECK(f.core.snapshot().retiredLanes == 0); // never-started candidate, not fake DONE
    CHECK(f.core.release_retired_reference(f.stop) == AlreadyReleased);
    CHECK(f.platform.retains == 0 && f.platform.releases == 0);
}
void real_execution_and_retirement() {
    Fixture f; f.own(); ExecutionToken a{}, b{};
    CHECK(f.core.begin_execution(f.lease, 0, a) == Ok);
    CHECK(f.core.begin_execution(f.lease, 1, b) == Ok);
    f.stop_now();
    ExecutionToken blocked{};
    CHECK(f.core.begin_execution(f.lease, 0, blocked) == Stopped);
    CHECK(f.core.confirm_lane_retired(f.stop, 0) == NotQuiescent);
    CHECK(f.core.release_retired_reference(f.stop) == NotRetired);
    CHECK(f.core.query_transition(f.stop) == TransitionPending);
    CHECK(f.core.end_execution(a) == Ok);
    CHECK(f.core.end_execution(a) == AlreadyCompleted);
    CHECK(f.core.confirm_lane_retired(f.stop, 0) == Ok);
    CHECK(f.core.release_retired_reference(f.stop) == NotRetired);
    CHECK(f.core.end_execution(b) == Ok);
    // Counts zero do NOT auto-retire the second lane.
    CHECK(f.core.snapshot().phase == StopRequested);
    CHECK(f.core.release_retired_reference(f.stop) == NotRetired);
    CHECK(f.core.confirm_lane_retired(f.stop, 1) == Ok);
    CHECK(f.core.snapshot().phase == Retired);
    CHECK(f.core.release_retired_reference(f.stop) == Ok);
    CHECK(f.core.query_transition(f.stop) == GrantTransition);
    CHECK(f.platform.refs == 0 && f.platform.releases == 1);
}
void execution_ticket_cannot_be_reused() {
    Fixture f; f.own(); ExecutionToken old{}, current{};
    CHECK(f.core.begin_execution(f.lease, 0, old) == Ok);
    CHECK(f.core.end_execution(old) == Ok);
    CHECK(f.core.begin_execution(f.lease, 0, current) == Ok);
    CHECK(old.slot == current.slot && !same(old.ticket, current.ticket));
    CHECK(f.core.end_execution(old) == AlreadyCompleted);
    CHECK(f.core.snapshot().executions[0] == 1);
    CHECK(f.core.end_execution(current) == Ok);
    f.finish();
}
void shared_stop_and_duplicate_release() {
    Fixture f; f.own(); f.stop_now(); StopToken other{};
    CHECK(f.core.request_stop_once(f.session, other) == Ok && same(other, f.stop));
    f.retire(); CHECK(f.core.release_retired_reference(f.stop) == Ok);
    CHECK(f.core.request_stop_once(f.session, other) == Ok && same(other, f.stop));
    CHECK(f.core.release_retired_reference(other) == AlreadyReleased);
    CHECK(f.core.query_transition(other) == GrantTransition);
    StopToken wrong = other; ++wrong.request.low;
    CHECK(f.core.query_transition(wrong) == TransitionRejected);
    CHECK(f.core.release_retired_reference(wrong) == StaleToken);
    CHECK(f.platform.releases == 1);
}
void failed_release_preserves_debt() {
    Fixture f; f.own(); f.stop_now(); f.retire();
    f.platform.releaseSuccess = false; f.platform.releaseError = 123;
    CHECK(f.core.release_retired_reference(f.stop) == PlatformFailure);
    Snapshot s = f.core.snapshot();
    CHECK(s.ownedModule == 0x10000000 && s.phase == Retired && s.platformError == 123);
    CHECK(f.core.query_transition(f.stop) == TransitionPending && f.platform.refs == 1);
    CHECK(f.core.confirm_native_module_unloaded(f.module) == Busy);
    ModuleToken duplicate{}; CHECK(f.core.bind_verified_module(0x10000000, 0x10000, 0x100, duplicate) == WrongPhase);
    f.platform.releaseSuccess = true;
    CHECK(f.core.release_retired_reference(f.stop) == Ok);
    CHECK(f.platform.refs == 0 && f.platform.releases == 2);
}
void stop_races_retain() {
    Fixture f; f.ready(); Rendezvous block;
    f.platform.onRetain = [&]{ block.enter(); };
    Status acquired = Ok; LeaseToken out{};
    std::thread worker([&]{ acquired = f.core.acquire_lease(f.session, out); });
    block.wait();
    CHECK(f.core.snapshot().operation == AcquiringReference);
    LeaseToken duplicate{}; CHECK(f.core.acquire_lease(f.session, duplicate) == Busy);
    f.stop_now();
    CHECK(f.core.confirm_lane_retired(f.stop, 0) == Busy);
    CHECK(f.core.release_retired_reference(f.stop) == Busy);
    CHECK(f.core.confirm_native_module_unloaded(f.module) == Busy);
    block.resume(); worker.join();
    CHECK(acquired == Stopped && zero(out.lease));
    CHECK(f.platform.refs == 1 && f.platform.retains == 1);
    CHECK(f.core.query_transition(f.stop) == TransitionPending);
    f.retire(); CHECK(f.core.release_retired_reference(f.stop) == Ok);
    CHECK(f.platform.refs == 0);
}
void release_reservation_prevents_double_free() {
    Fixture f; f.own(); f.stop_now(); f.retire(); Rendezvous block;
    f.platform.onRelease = [&]{ block.enter(); };
    Status released = InvalidInput;
    std::thread worker([&]{ released = f.core.release_retired_reference(f.stop); });
    block.wait();
    CHECK(f.core.snapshot().operation == ReleasingReference);
    CHECK(f.core.query_transition(f.stop) == TransitionPending);
    CHECK(f.core.release_retired_reference(f.stop) == Busy);
    CHECK(f.core.confirm_native_module_unloaded(f.module) == Busy);
    block.resume(); worker.join();
    CHECK(released == Ok && f.platform.releases == 1 && f.platform.refs == 0);
}
void mismatched_retained_module_keeps_debt() {
    Fixture f; f.ready(); f.platform.returnedModule = 0x20000000;
    CHECK(f.core.acquire_lease(f.session, f.lease) == ModuleMismatch);
    CHECK(zero(f.lease.lease));
    CHECK(f.core.snapshot().ownedModule == 0x20000000 && f.platform.refs == 1);
    f.stop_now(); f.retire(); CHECK(f.core.release_retired_reference(f.stop) == Ok);
    CHECK(f.platform.refs == 0 && f.platform.releases == 1);
}
void retain_failure_variants() {
    for (bool partial : {false, true}) {
        Fixture f; f.ready(); f.platform.retainSuccess = false; f.platform.retainError = 77;
        if (!partial) f.platform.returnedModule = 0;
        CHECK(f.core.acquire_lease(f.session, f.lease) == PlatformFailure);
        CHECK(f.core.snapshot().platformError == 77 && zero(f.lease.lease));
        f.stop_now(); f.retire(); CHECK(f.core.release_retired_reference(f.stop) == Ok);
        CHECK(f.platform.refs == 0 && f.platform.releases == (partial ? 1u : 0u));
    }
}
void same_address_new_incarnation_rejects_old_tokens() {
    Fixture f; f.own(); ExecutionToken execution{};
    CHECK(f.core.begin_execution(f.lease, 0, execution) == Ok);
    CHECK(f.core.end_execution(execution) == Ok);
    f.finish();
    ModuleToken oldModule = f.module; SessionToken oldSession = f.session;
    LeaseToken oldLease = f.lease; StopToken oldStop = f.stop;
    CHECK(f.core.confirm_native_module_unloaded(oldModule) == Ok);
    CHECK(!f.core.has_session_or_debt()); f.own();
    CHECK(!same(oldModule, f.module) && !same(oldSession.nonce, f.session.nonce));
    CHECK(f.core.confirm_map_ready(oldSession) == StaleToken);
    CHECK(f.core.begin_execution(oldLease, 0, execution) == StaleToken);
    CHECK(f.core.confirm_lane_retired(oldStop, 0) == StaleToken);
    CHECK(f.core.release_retired_reference(oldStop) == StaleToken);
    CHECK(f.core.confirm_native_module_unloaded(oldModule) == StaleToken);
    CHECK(f.core.query_transition(oldStop) == TransitionRejected);
    CHECK(f.platform.refs == 1); f.finish(); CHECK(f.platform.refs == 0);
}
void no_session_never_waits_for_fake_lanes() {
    Fixture f; f.bind(); CHECK(!f.core.has_session_or_debt());
    CHECK(f.core.confirm_native_module_unloaded(f.module) == Ok);
    f.bind(); CHECK(f.core.module_init_succeeded(f.module) == Ok);
    CHECK(!f.core.has_session_or_debt());
    CHECK(f.core.confirm_native_module_unloaded(f.module) == Ok);
    CHECK(f.platform.retains == 0 && f.platform.releases == 0);
}
void ready_without_controller_grants_after_atomic_close() {
    Fixture f; f.ready();
    CHECK(f.platform.retains == 0 && f.core.snapshot().phase == MapReady);
    f.stop_now();
    CHECK(f.core.query_transition(f.stop) == GrantTransition);
    Snapshot s = f.core.snapshot();
    CHECK(s.phase == Released && s.retiredLanes == 0 && s.ownedModule == 0 && zero(s.lease));
    LeaseToken late{};
    CHECK(f.core.acquire_lease(f.session, late) == Stopped);
    CHECK(f.core.confirm_map_ready(f.session) == Stopped);
    CHECK(f.core.confirm_lane_retired(f.stop, 0) == AlreadyReleased);
    CHECK(f.platform.retains == 0 && f.platform.releases == 0);
    CHECK(f.core.confirm_native_module_unloaded(f.module) == Ok);
}
void execution_capacity_is_fail_closed() {
    Fixture f; f.own(); std::vector<ExecutionToken> tokens(ExecutionCapacity);
    for (Word i = 0; i < ExecutionCapacity; ++i) CHECK(f.core.begin_execution(f.lease, i % LaneCount, tokens[i]) == Ok);
    ExecutionToken extra{}; CHECK(f.core.begin_execution(f.lease, 0, extra) == Capacity);
    f.stop_now(); CHECK(f.core.confirm_lane_retired(f.stop, 1) == NotQuiescent);
    for (const auto& token : tokens) CHECK(f.core.end_execution(token) == Ok);
    f.retire(); CHECK(f.core.release_retired_reference(f.stop) == Ok);
}
void token_overflow_and_abi() {
    Id result{}; CHECK(next_id(Id{UINT32_MAX, 4}, result)); CHECK(result.low == 0 && result.high == 5);
    CHECK(!next_id(Id{UINT32_MAX, UINT32_MAX}, result));
    CHECK(!next_id(Id{UINT32_MAX, UINT32_MAX}, result));
    Fixture f; Snapshot s = f.core.snapshot();
    CHECK(s.magic == AbiMagic && s.version == 2 && s.bytes == 96 && s.policy == 2);
    ModuleToken out{};
    CHECK(f.core.bind_verified_module(0, 1, 0, out) == InvalidInput);
    CHECK(f.core.bind_verified_module(0xffff0000, 0x10000, 0x100, out) == InvalidInput);
    CHECK(f.core.bind_verified_module(0x10000000, 0x100, 0x100, out) == InvalidInput);
}
void concurrent_admission_and_stop() {
    for (unsigned iteration = 0; iteration < 100; ++iteration) {
        Fixture f; f.own(); std::atomic<unsigned> entered{0};
        std::vector<std::thread> threads;
        for (Word lane = 0; lane < LaneCount; ++lane) threads.emplace_back([&, lane]{
            for (unsigned n = 0; n < 100; ++n) {
                ExecutionToken token{}; Status status = f.core.begin_execution(f.lease, lane, token);
                if (status == Stopped) break;
                CHECK(status == Ok); ++entered; CHECK(f.core.end_execution(token) == Ok);
            }
        });
        f.stop_now();
        for (auto& thread : threads) thread.join();
        CHECK(f.core.snapshot().executions[0] == 0 && f.core.snapshot().executions[1] == 0);
        f.retire(); CHECK(f.core.release_retired_reference(f.stop) == Ok);
        CHECK(f.platform.retains == 1 && f.platform.releases == 1 && f.platform.refs == 0);
    }
}

int main() {
    const std::pair<const char*, void(*)()> tests[] = {
        {"phase_receipts_are_distinct", phase_receipts_are_distinct},
        {"real_execution_and_retirement", real_execution_and_retirement},
        {"execution_ticket_cannot_be_reused", execution_ticket_cannot_be_reused},
        {"shared_stop_and_duplicate_release", shared_stop_and_duplicate_release},
        {"failed_release_preserves_debt", failed_release_preserves_debt},
        {"stop_races_retain", stop_races_retain},
        {"release_reservation_prevents_double_free", release_reservation_prevents_double_free},
        {"mismatched_retained_module_keeps_debt", mismatched_retained_module_keeps_debt},
        {"retain_failure_variants", retain_failure_variants},
        {"same_address_new_incarnation_rejects_old_tokens", same_address_new_incarnation_rejects_old_tokens},
        {"no_session_never_waits_for_fake_lanes", no_session_never_waits_for_fake_lanes},
        {"ready_without_controller_grants_after_atomic_close", ready_without_controller_grants_after_atomic_close},
        {"execution_capacity_is_fail_closed", execution_capacity_is_fail_closed},
        {"token_overflow_and_abi", token_overflow_and_abi},
        {"concurrent_admission_and_stop", concurrent_admission_and_stop}
    };
    for (const auto& test : tests) { test.second(); std::cout << "PASS " << test.first << '\n'; }
    std::cout << "PASS 15 tests; injected platforms only; no real DLL/process/game operations\n";
}
