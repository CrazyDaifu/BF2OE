#pragma once
#include "ai_session_lifetime.hpp"

// MAIN-IMAGE exports implemented by the integration, not addresses in AIDLL.
// Version/byte arguments are mandatory. Call through an already-authorized,
// synchronous host RPC wrapper; these are NOT CreateRemoteThread entrypoints.
// Output buffers must be host-local writable storage valid for the whole call.
// The RPC wrapper serializes the completed result; do not concurrently read a
// mutable out buffer using ReadProcessMemory and treat that as an atomic reply.
extern "C" bf2oe_ai_session::Word BF2OEAiSessionBindVerified(
    bf2oe_ai_session::Word abiVersion, bf2oe_ai_session::Word base,
    bf2oe_ai_session::Word imageBytes, bf2oe_ai_session::Word anchorRva,
    bf2oe_ai_session::ModuleToken* out) noexcept;
extern "C" bf2oe_ai_session::Word BF2OEAiSessionSnapshot(
    bf2oe_ai_session::Word abiVersion, bf2oe_ai_session::Word outBytes,
    bf2oe_ai_session::Snapshot* out) noexcept;

// Use these small implementations in the MAIN image's two export definitions.
// Their controller reference must be the one process-lifetime host singleton.
namespace bf2oe_ai_session {
template<class Platform>
Word bind_export(Controller<Platform>& host, Word version, Word base,
                 Word bytes, Word anchorRva, ModuleToken* out) noexcept {
    if (version != AbiVersion || !out) return InvalidInput;
    return host.bind_verified_module(base, bytes, anchorRva, *out);
}
template<class Platform>
Word snapshot_export(Controller<Platform>& host, Word version, Word bytes, Snapshot* out) noexcept {
    if (version != AbiVersion || bytes != sizeof(Snapshot) || !out) return InvalidInput;
    *out = host.snapshot();
    return Ok;
}
} // namespace bf2oe_ai_session
