#pragma once
#include "ai_session_lifetime.hpp"

namespace bf2oe_ai_session {
struct RpcResult { Word lifetimeStatus, bodyStatus; };

// Instantiate in the MAIN-image dispatcher of the EXISTING cold RPC. Never
// launch into an AIDLL address before admission: it might already be unloaded.
// Body is synchronous/nonthrowing and returns to main-image code; all DLL reads,
// calls and their callbacks must finish before it returns. This adds no threads.
// bodyStatus is meaningful only if lifetimeStatus is Ok (or end failed after an
// admitted body; an end failure is a hard integration fault, not unload permission).
template<class Platform, class Body>
RpcResult run_borrowed_host_call(Controller<Platform>& host, LeaseToken lease,
                                 Word lane, Body& body) noexcept {
    static_assert(noexcept(body()), "existing cold RPC body must be nonthrowing");
    ExecutionToken execution{};
    const Status admitted = host.begin_execution(lease, lane, execution);
    if (admitted != Ok) return RpcResult{admitted, 0};
    const Word bodyStatus = body();
    const Status ended = host.end_execution(execution);
    return RpcResult{ended, bodyStatus};
}
} // namespace bf2oe_ai_session
