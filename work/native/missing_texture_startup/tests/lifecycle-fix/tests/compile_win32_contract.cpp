#include "ai_session_win32.hpp"
#include "ai_session_host_exports.hpp"
#include "ai_session_rpc_guard.hpp"

// Compile-only instantiation, never linked or executed. APIs and singleton are
// explicitly injected; no static controller constructor creates loader work.
using namespace bf2oe_ai_session;
extern Controller<Win32Platform>& integration_owned_host();
extern "C" Word BF2OEAiSessionBindVerified(Word version, Word base, Word bytes,
                                         Word anchor, ModuleToken* out) noexcept {
    return bind_export(integration_owned_host(), version, base, bytes, anchor, out);
}
extern "C" Word BF2OEAiSessionSnapshot(Word version, Word bytes, Snapshot* out) noexcept {
    return snapshot_export(integration_owned_host(), version, bytes, out);
}
void instantiate_all(Win32Operations ops, ModuleToken module, SessionToken session,
                     LeaseToken lease, StopToken stop, ExecutionToken execution) {
    if (!ops.complete()) return;
    Win32Platform platform(ops);
    Controller<Win32Platform> host(platform);
    host.bind_verified_module(0x10000000, 0x10000, 0x100, module);
    host.module_init_succeeded(module);
    host.begin_session(module, session);
    host.confirm_load_succeeded(session);
    host.confirm_map_ready(session);
    host.acquire_lease(session, lease);
    struct ExistingRpcBody { Word operator()() noexcept { return 0; } } body;
    run_borrowed_host_call(host, lease, 0, body);
    host.begin_execution(lease, 0, execution);
    host.end_execution(execution);
    host.request_stop_once(session, stop);
    host.confirm_lane_retired(stop, 0);
    host.confirm_lane_retired(stop, 1);
    host.release_retired_reference(stop);
    host.query_transition(stop);
    host.has_session_or_debt();
    host.confirm_native_module_unloaded(module);
}
