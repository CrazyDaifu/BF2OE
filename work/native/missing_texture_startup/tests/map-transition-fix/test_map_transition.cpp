#include "ai_map_transition.hpp"
#include "../lifecycle-fix/ai_session_lifetime.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>
using namespace bf2oe_ai_transition;
namespace session = bf2oe_ai_session;

static StopToken ticket(Word low = 3, Word high = 4) {
    return StopToken{{{{1, 2}}, {low, high}}, {5, 6}};
}
static Event20 event(Word type, Word payload) {
    Event20 e{};
    set_word(e, 0, type); set_word(e, 4, 0xdeadbeef); // opaque copy sentinel
    if (payload) {
        set_word(e, 8, payload); set_word(e, 12, payload + 28); set_word(e, 16, payload + 56);
    }
    return e;
}
struct Host {
    Reply request{Waiting, ticket()};
    Reply poll{Waiting, ticket()};
    unsigned requests = 0, polls = 0, allowed = 0, loadCandidates = 0;
    Word lastReason = 0;
    Reply request_transition(Word reason) noexcept { ++requests; lastReason = reason; return request; }
    Reply poll_transition(StopToken) noexcept { ++polls; return poll; }
    void note_transition_allowed(StopToken t, Word reason) noexcept { assert(valid(t)); ++allowed; lastReason = reason; }
    void mark_load_succeeded(void*) noexcept { ++loadCandidates; }
};
struct Queue {
    std::vector<Event20> items;
    unsigned pops = 0;
    bool pop(Event20& out) {
        ++pops;
        if (items.empty()) return false;
        move_event(items.front(), out); items.erase(items.begin()); return true;
    }
};
template<class H> static bool pump(MenuGate<H>& gate, Queue& q, Event20& out) {
    PumpResult result = gate.before_pop(&q, out);
    if (result == NeedOriginalPop) result = gate.after_pop(&q, out, q.pop(out));
    return result == Deliver;
}

static void test_ownership_and_order() {
    Host host; MenuGate<Host> gate(host); Queue q;
    const Event20 first = event(4, 0x1000), second = event(9, 0x2000);
    q.items = {first, second}; Event20 out{};
    assert(!pump(gate, q, out)); assert(q.pops == 1 && gate.has_pending());
    assert(!owns_vector(out)); assert(word_at(out, 4) == 0xdeadbeef);
    // Original stack destructor now sees three null pointers; fake free count 0.
    unsigned frees = owns_vector(out) ? 1 : 0;
    for (unsigned i = 0; i < 100; ++i) assert(!pump(gate, q, out));
    assert(q.pops == 1 && host.requests == 1 && frees == 0);
    host.poll = {Granted, ticket()};
    assert(pump(gate, q, out)); assert(q.pops == 1 && !gate.has_pending());
    assert(std::memcmp(out.bytes, first.bytes, 20) == 0);
    frees += owns_vector(out) ? 1 : 0; clear_vector(out);
    assert(pump(gate, q, out)); assert(std::memcmp(out.bytes, second.bytes, 20) == 0);
    frees += owns_vector(out) ? 1 : 0; clear_vector(out);
    assert(frees == 2 && q.pops == 2 && host.allowed == 1);
}
static void test_wrong_receipts_and_failure_debt() {
    Host host; MenuGate<Host> gate(host); Queue q; q.items = {event(8, 0x3000)}; Event20 out{};
    assert(!pump(gate, q, out));
    host.poll = {Granted, ticket(3, 999)}; // same low bits, wrong generation high bits
    assert(!pump(gate, q, out));
    host.poll = {Granted, ticket()}; ++host.poll.stop.request.high;
    assert(!pump(gate, q, out));
    host.poll = {NoSession, {}}; assert(!pump(gate, q, out));
    host.poll = {Failure, ticket()};
    for (unsigned i = 0; i < 100; ++i) assert(!pump(gate, q, out));
    assert(gate.has_pending() && q.pops == 1 && host.allowed == 0);
    host.poll = {Granted, ticket()}; assert(pump(gate, q, out));
    assert(word_at(out, 8) == 0x3000); clear_vector(out);
}
static void test_queue_identity_and_destination_debt() {
    Host host; MenuGate<Host> gate(host); Queue q, other; q.items = {event(12, 0x4000)}; Event20 out{};
    assert(!pump(gate, q, out)); host.poll = {Granted, ticket()};
    assert(!pump(gate, other, out) && other.pops == 0);
    Event20 occupied = event(9, 0x5000);
    assert(!pump(gate, q, occupied)); assert(word_at(occupied, 8) == 0x5000);
    assert(gate.has_pending()); clear_vector(occupied);
    assert(pump(gate, q, out)); assert(word_at(out, 8) == 0x4000); clear_vector(out);
}
static void test_supported_types_exit_and_no_session() {
    const Word types[] = {2, 3, 4, 7, 8, 12, 13, 14, 17};
    for (Word type : types) {
        Host host; MenuGate<Host> gate(host); Queue q; q.items = {event(type, 0x6000)}; Event20 out{};
        assert(!pump(gate, q, out)); assert(gate.has_pending());
        assert(host.lastReason == (type == 2 ? ProcessExit : MenuTransition));
        host.poll = {Granted, ticket()}; assert(pump(gate, q, out)); clear_vector(out);
    }
    Host host; host.request = {NoSession, {}}; MenuGate<Host> gate(host); Queue q;
    q.items = {event(4, 0x7000), event(9, 0x8000)}; Event20 out{};
    assert(pump(gate, q, out)); assert(!gate.has_pending()); clear_vector(out);
    assert(pump(gate, q, out)); assert(host.requests == 1); clear_vector(out);
    assert(!pump(gate, q, out));
    Host invalid; invalid.request = {Failure, {}}; MenuGate<Host> stuck(invalid); Queue broken;
    broken.items = {event(4, 0x9000)}; assert(!pump(stuck, broken, out));
    invalid.poll = {Granted, ticket()}; assert(!pump(stuck, broken, out));
    assert(stuck.has_pending() && broken.pops == 1); // no guessed replacement ID
}
static void test_rotation_and_candidate_only() {
    Host host;
    assert(allow_rotation(host, 8, 0xffffffffu)); assert(host.requests == 0);
    assert(allow_rotation(host, 0, 2)); assert(host.requests == 0);
    assert(!allow_rotation(host, 1, 2)); assert(host.lastReason == ServerRotation);
    // Models unchanged native timer/index while deferred. Core has no setters.
    const float timer = -0.1f; const Word index = 1;
    for (int i = 0; i < 100; ++i) assert(!allow_rotation(host, index, 2));
    assert(timer == -0.1f && index == 1);
    host.request = {Granted, ticket()}; assert(allow_rotation(host, index, 2));
    host.request = {NoSession, {}}; assert(allow_rotation(host, index, 2));
    // Reproduce stock signed comparison after wrapping INC, not C++ signed UB.
    assert(!rotation_will_change_map(0x7fffffffu, 2));
    assert(rotation_will_change_map(0xffffffffu, 0));
    assert(!rotation_will_change_map(0x80000000u, 0xfffffffeu));
    after_server_load(host, nullptr, false, 2); after_server_load(host, nullptr, true, 1);
    assert(host.loadCandidates == 0);
    after_server_load(host, nullptr, true, 2); assert(host.loadCandidates == 1);
    assert(classify_unknown_cleanup(true) == UnsupportedActiveCleanup);
    assert(classify_unknown_cleanup(false) == NoSessionCleanup);
}
static void test_shared_continuation_arbiter() {
    for (bool rotationFirst : {false, true}) {
        Host host; Coordinator<Host> coordinator(host); MenuGate<Coordinator<Host>> gate(coordinator);
        Queue q; q.items = {event(4, 0xb000)}; Event20 out{};
        if (rotationFirst) assert(!allow_rotation(coordinator, 0, 1));
        assert(!pump(gate, q, out));
        host.request = host.poll = Reply{Granted, ticket()};
        // Retirement completed between menu poll and server tick: no overtaking.
        assert(!allow_rotation(coordinator, 0, 1));
        assert(pump(gate, q, out)); clear_vector(out);
        assert(host.allowed == 1);
        assert(!allow_rotation(coordinator, 0, 1)); // same proof cannot continue twice
        host.request = {Waiting, ticket(11, 12)}; // new native generation
        assert(!allow_rotation(coordinator, 0, 1));
        host.request = {Granted, ticket(11, 12)};
        assert(allow_rotation(coordinator, 0, 1)); assert(host.allowed == 2);
    }
    Host host; Coordinator<Host> coordinator(host); MenuGate<Coordinator<Host>> gate(coordinator);
    Queue q; q.items = {event(4, 0xc000)}; Event20 out{};
    assert(!pump(gate, q, out));
    host.request = {Granted, ticket(22, 23)};
    assert(!allow_rotation(coordinator, 0, 1)); // new generation cannot erase pending owner
    host.poll = {Granted, ticket(22, 23)}; assert(!pump(gate, q, out));
    host.poll = {Granted, ticket()}; assert(pump(gate, q, out)); clear_vector(out);
}
struct NoSessionHost {
    bool startAdmission = true, nativeBoundaryReserved = false;
    unsigned stopSends = 0;
    Reply request_transition(Word) noexcept {
        // Models the required shared owner-gate reservation, not a snapshot.
        startAdmission = false; nativeBoundaryReserved = true;
        return Reply{NoSession, {}};
    }
    Reply poll_transition(StopToken stop) noexcept { return Reply{Failure, stop}; }
    void note_transition_allowed(StopToken, Word) noexcept { assert(false); }
    bool try_automatic_start() const noexcept { return startAdmission && !nativeBoundaryReserved; }
};
static void test_no_session_admission_reservation() {
    NoSessionHost host; Coordinator<NoSessionHost> coordinator(host);
    MenuGate<Coordinator<NoSessionHost>> gate(coordinator);
    Queue q; q.items = {event(4, 0xd000)}; Event20 out{};
    assert(pump(gate, q, out)); assert(!gate.has_pending());
    assert(host.nativeBoundaryReserved && !host.try_automatic_start() && host.stopSends == 0);
    clear_vector(out);
    // Completion of native cleanup alone does not mean new map ready.
    host.nativeBoundaryReserved = false; assert(!host.try_automatic_start());
    // Only the separate, same-generation safe-ready receipt opens admission.
    host.startAdmission = true; assert(host.try_automatic_start());
}

struct Platform {
    unsigned locks = 0, releaseCalls = 0; bool releaseWorks = false;
    void lock() noexcept { assert(!locks); ++locks; }
    void unlock() noexcept { assert(locks == 1); --locks; }
    session::RetainResult retain_from_address(Word) noexcept { assert(!locks); return {0x10000000, 0, true}; }
    session::ReleaseResult release_module(Word m) noexcept {
        assert(!locks && m == 0x10000000); ++releaseCalls; return {releaseWorks ? 0u : 5u, releaseWorks};
    }
};
struct ActualLifecycleHost {
    session::Controller<Platform>& controller;
    session::SessionToken sessionToken;
    StopToken lastSent{};
    unsigned stopSends = 0, allowed = 0;
    Reply poll_transition(StopToken stop) noexcept {
        const auto verdict = controller.query_transition(stop);
        return {verdict == session::GrantTransition ? Granted : verdict == session::TransitionPending ? Waiting : Failure, stop};
    }
    Reply request_transition(Word) noexcept {
        StopToken stop{};
        if (controller.request_stop_once(sessionToken, stop) != session::Ok) return {Failure, stop};
        const Reply result = poll_transition(stop);
        if (result.verdict == Waiting && !session::same(stop, lastSent)) { ++stopSends; lastSent = stop; }
        return result;
    }
    void note_transition_allowed(StopToken, Word) noexcept { ++allowed; }
};
static void test_real_lifecycle_shared_stop_and_release_retry() {
    Platform platform; session::Controller<Platform> controller(platform);
    session::ModuleToken module{}; session::SessionToken active{}; session::LeaseToken lease{};
    assert(controller.bind_verified_module(0x10000000, 0x20000, 0x1000, module) == session::Ok);
    assert(controller.module_init_succeeded(module) == session::Ok);
    assert(controller.begin_session(module, active) == session::Ok);
    assert(controller.confirm_load_succeeded(active) == session::Ok);
    assert(controller.confirm_map_ready(active) == session::Ok);
    assert(controller.acquire_lease(active, lease) == session::Ok);
    session::ExecutionToken inFlight{};
    assert(controller.begin_execution(lease, 1, inFlight) == session::Ok);
    ActualLifecycleHost host{controller, active}; Coordinator<ActualLifecycleHost> coordinator(host);
    MenuGate<Coordinator<ActualLifecycleHost>> gate(coordinator);
    Queue q; q.items = {event(4, 0xa000)}; Event20 out{};
    assert(!pump(gate, q, out)); const StopToken stop = gate.pending_stop();
    for (int i = 0; i < 100; ++i) { assert(!allow_rotation(coordinator, 0, 1)); assert(!pump(gate, q, out)); }
    assert(host.stopSends == 1 && session::same(host.lastSent, stop));
    assert(controller.confirm_lane_retired(stop, 0) == session::Ok);
    assert(controller.confirm_lane_retired(stop, 1) == session::NotQuiescent);
    assert(controller.release_retired_reference(stop) == session::NotRetired);
    assert(!pump(gate, q, out));
    assert(controller.end_execution(inFlight) == session::Ok);
    assert(controller.confirm_lane_retired(stop, 1) == session::Ok);
    assert(controller.release_retired_reference(stop) == session::PlatformFailure);
    assert(!pump(gate, q, out) && !allow_rotation(coordinator, 0, 1));
    assert(controller.snapshot().ownedModule == 0x10000000);
    platform.releaseWorks = true;
    assert(controller.release_retired_reference(stop) == session::Ok);
    assert(!allow_rotation(coordinator, 0, 1)); assert(pump(gate, q, out)); clear_vector(out);
    assert(!allow_rotation(coordinator, 0, 1));
    assert(host.stopSends == 1 && platform.releaseCalls == 2);
}
static void test_real_lifecycle_never_acquired_bypass() {
    Platform platform; session::Controller<Platform> controller(platform);
    session::ModuleToken module{}; session::SessionToken active{};
    assert(controller.bind_verified_module(0x10000000, 0x20000, 0x1000, module) == session::Ok);
    assert(controller.module_init_succeeded(module) == session::Ok);
    assert(controller.begin_session(module, active) == session::Ok);
    assert(controller.confirm_load_succeeded(active) == session::Ok);
    assert(controller.confirm_map_ready(active) == session::Ok);
    ActualLifecycleHost host{controller, active}; Coordinator<ActualLifecycleHost> coordinator(host);
    MenuGate<Coordinator<ActualLifecycleHost>> gate(coordinator);
    Queue q; q.items = {event(4, 0xe000)}; Event20 out{};
    assert(pump(gate, q, out)); assert(!gate.has_pending()); clear_vector(out);
    const session::Snapshot state = controller.snapshot();
    assert(state.phase == session::Released && state.retiredLanes == 0 && state.ownedModule == 0);
    assert(host.stopSends == 0 && platform.releaseCalls == 0 && host.allowed == 1);
}
int main() {
    test_ownership_and_order(); test_wrong_receipts_and_failure_debt();
    test_queue_identity_and_destination_debt(); test_supported_types_exit_and_no_session();
    test_rotation_and_candidate_only(); test_shared_continuation_arbiter();
    test_no_session_admission_reservation(); test_real_lifecycle_shared_stop_and_release_retry();
    test_real_lifecycle_never_acquired_bypass();
    std::puts("map-transition: 9 portable test groups passed, including actual AIL2 controller integration; no game/DLL execution");
}
