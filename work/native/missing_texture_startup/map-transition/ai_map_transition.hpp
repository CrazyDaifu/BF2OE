#pragma once
#include "../lifecycle-fix/ai_session_abi.hpp"

// Host/EXE-resident, engine-owner-thread-only core. No allocation, timers,
// waiting, game imports, native patches or engine-object destruction here.
namespace bf2oe_ai_transition {
using bf2oe_ai_session::Word;
using bf2oe_ai_session::StopToken;

// Exact stock x86 object representation. +4 is opaque/uninitialized padding:
// never interpret it as a typed field or as an owning pointer.
struct Event20 { unsigned char bytes[20]; };
static_assert(sizeof(Event20) == 20, "stock event object size");
inline Word word_at(const Event20& e, unsigned offset) noexcept {
    return Word(e.bytes[offset]) | (Word(e.bytes[offset + 1]) << 8) |
           (Word(e.bytes[offset + 2]) << 16) | (Word(e.bytes[offset + 3]) << 24);
}
inline void set_word(Event20& e, unsigned offset, Word value) noexcept {
    for (unsigned i = 0; i != 4; ++i) e.bytes[offset + i] = static_cast<unsigned char>(value >> (8 * i));
}
inline bool owns_vector(const Event20& e) noexcept {
    return word_at(e, 8) || word_at(e, 12) || word_at(e, 16);
}
inline void clear_vector(Event20& e) noexcept {
    for (unsigned i = 8; i != 20; ++i) e.bytes[i] = 0;
}
inline void move_event(Event20& from, Event20& to) noexcept {
    // Preconditions: distinct objects, to has no vector ownership.
    for (unsigned i = 0; i != 20; ++i) to.bytes[i] = from.bytes[i];
    clear_vector(from);
}
inline bool valid(StopToken t) noexcept {
    return !bf2oe_ai_session::zero(t.session.module.incarnation) &&
           !bf2oe_ai_session::zero(t.session.nonce) && !bf2oe_ai_session::zero(t.request);
}

enum Reason : Word { MenuTransition = 1, ProcessExit = 2, ServerRotation = 3 };
enum Verdict : Word { Waiting = 0, Granted = 1, NoSession = 2, Failure = 3 };
struct Reply { Word verdict; StopToken stop; };
enum PumpResult : Word { NeedOriginalPop = 0, Deliver = 1, ReturnFalse = 2 };
enum CleanupSupport : Word { UnsupportedActiveCleanup = 0, NoSessionCleanup = 1 };

// Both native branches MUST use this SAME host-resident coordinator. A valid
// retirement proof is not an exclusive right to continue. Pending menu events
// take precedence over a not-yet-continued rotation; a committed token may not
// authorize a second native continuation. New identity cannot replace an
// uncommitted old owner. This arbitration is engine-thread single-writer.
template<class Host> class Coordinator {
    Host& host_;
    StopToken active_{};
    Word owner_ = 0; // 1 menu (including exit), 2 rotation
    bool committed_ = false;
    static Word owner(Word reason) noexcept { return reason == ServerRotation ? 2u : 1u; }
public:
    explicit constexpr Coordinator(Host& hostRef) noexcept : host_(hostRef) {}
    Coordinator(const Coordinator&) = delete;
    Coordinator& operator=(const Coordinator&) = delete;
    Reply request_transition(Word reason) noexcept {
        if (valid(active_) && !committed_ && owner_ == 1 && owner(reason) == 2)
            return Reply{Waiting, active_};
        Reply reply = host_.request_transition(reason);
        if (reply.verdict == NoSession) {
            // A pending owner cannot be erased by an unscoped no-session claim.
            if (valid(active_) && !committed_) return Reply{Failure, active_};
            return reply;
        }
        if (!valid(reply.stop)) return Reply{Failure, reply.stop};
        if (!bf2oe_ai_session::same(reply.stop, active_)) {
            if (valid(active_) && !committed_) return Reply{Failure, active_};
            active_ = reply.stop; owner_ = owner(reason); committed_ = false;
        } else {
            if (committed_) return Reply{Waiting, active_};
            if (owner(reason) == 1) owner_ = 1; // menu takes waiting rotation
        }
        if (owner_ != owner(reason)) return Reply{Waiting, active_};
        return reply;
    }
    Reply poll_transition(StopToken stop) noexcept {
        if (!bf2oe_ai_session::same(stop, active_) || committed_ || owner_ != 1)
            return Reply{Failure, stop};
        return host_.poll_transition(stop);
    }
    void note_transition_allowed(StopToken stop, Word reason) noexcept {
        if (!bf2oe_ai_session::same(stop, active_) || committed_ || owner_ != owner(reason)) return;
        committed_ = true;
        host_.note_transition_allowed(stop, reason);
    }
    void mark_load_succeeded(void* server) noexcept { host_.mark_load_succeeded(server); }
};

inline bool lifecycle_event(Word type) noexcept {
    switch (type) {
    case 2: // Full process exit also runs native cleanup: drain before replay.
    case 3: case 4: case 7: case 8: case 12: case 13: case 14: case 17: return true;
    default: return false;
    }
}

// Host contract (every method nonthrowing):
// Use the same Coordinator<Host> for MenuGate and allow_rotation.
// request_transition(reason) closes new-session/start admission in the SAME
// engine-owner gate, then calls AIL2 request_stop_once and returns its complete
// 24-byte StopToken. Repeated client/server requests return the SAME token;
// supervisor STOP is sent once per request ID, never once per poll/frame.
// NoSession is allowed ONLY after atomically proving no live session, retained
// reference, in-flight acquisition, execution or retirement debt AND closing
// automatic-start admission across the impending native continuation.
// poll_transition(stop) can return Granted ONLY for that exact AIL2 stop token
// after both real lane retirements and extra-reference release. Failure retains
// all debts; there is no timeout override or synthetic retirement receipt.
// note_transition_allowed is bookkeeping, NOT a native-unload receipt and NOT
// permission to restart. New start requires a fresh successful map-ready token.
// These operations must be host-resident; never dispatch into an unloading DLL.
template<class Host> class MenuGate {
    Host& host_;
    Event20 pending_{};
    StopToken stop_{};
    const void* queue_ = nullptr;
    Word reason_ = MenuTransition;
    bool pendingOwned_ = false;
public:
    explicit constexpr MenuGate(Host& hostRef) noexcept : host_(hostRef) {}
    MenuGate(const MenuGate&) = delete;
    MenuGate& operator=(const MenuGate&) = delete;
    // Deliberately no destructor freeing the old-MSVC vector. The EXE owns this
    // object for its lifetime; only replay transfers ownership back to 408510.
    bool has_pending() const noexcept { return pendingOwned_; }
    StopToken pending_stop() const noexcept { return stop_; }

    PumpResult before_pop(const void* queue, Event20& out) noexcept {
        if (!pendingOwned_) return NeedOriginalPop;
        // Never pop later events, steal a different queue, or overwrite payload.
        if (queue != queue_ || owns_vector(out) || !valid(stop_)) return ReturnFalse;
        const Reply reply = host_.poll_transition(stop_);
        if (reply.verdict != Granted || !bf2oe_ai_session::same(reply.stop, stop_)) return ReturnFalse;
        move_event(pending_, out);
        pendingOwned_ = false;
        host_.note_transition_allowed(stop_, reason_);
        queue_ = nullptr;
        stop_ = StopToken{};
        return Deliver;
    }
    PumpResult after_pop(const void* queue, Event20& out, bool popped) noexcept {
        // Caller MUST call before_pop first and call original pop only for
        // NeedOriginalPop. This branch catches misuse without losing pending.
        if (pendingOwned_) return ReturnFalse;
        if (!popped) return ReturnFalse;
        const Word type = word_at(out, 0);
        if (!lifecycle_event(type)) return Deliver;
        const Word reason = type == 2 ? ProcessExit : MenuTransition;
        const Reply reply = host_.request_transition(reason);
        if (reply.verdict == NoSession) return Deliver;
        if (reply.verdict == Granted && valid(reply.stop)) {
            host_.note_transition_allowed(reply.stop, reason);
            return Deliver;
        }
        // Even Failure/invalid-token retains the whole event. Invalid tokens
        // fail closed and require explicit host repair; no guessing a token.
        move_event(out, pending_);
        stop_ = reply.stop;
        queue_ = queue;
        reason_ = reason;
        pendingOwned_ = true;
        return ReturnFalse;
    }
};

// Call only at proven 4DC66E AFTER timer<=0 test and BEFORE first write.
// No timer/index writes occur here: pending returns to 4DC6B0; next tick retries.
// Do not invoke for ordinary same-map round restart (limit==-1 or next<limit).
inline bool rotation_will_change_map(Word roundIndex, Word roundLimit) noexcept {
    if (roundLimit == 0xffffffffu) return false;
    const Word next = roundIndex + 1u; // Exact x86 wrap then signed CMP/JL.
    const bool nextNegative = (next & 0x80000000u) != 0;
    const bool limitNegative = (roundLimit & 0x80000000u) != 0;
    const bool signedLess = nextNegative != limitNegative ? nextNegative : next < roundLimit;
    return !signedLess;
}
template<class Host> bool allow_rotation(Host& host, Word roundIndex, Word roundLimit) noexcept {
    if (!rotation_will_change_map(roundIndex, roundLimit)) return true;
    const Reply reply = host.request_transition(ServerRotation);
    if (reply.verdict == NoSession) return true;
    if (reply.verdict != Granted || !valid(reply.stop)) return false;
    host.note_transition_allowed(reply.stop, ServerRotation);
    return true;
}

// A diagnostic/support verdict ONLY. It must never be implemented as skipping
// 403C50/deinit while its caller continues freeing/reconnecting. Unknown active
// cleanup needs its own upstream postponement protocol or explicit host fault.
inline CleanupSupport classify_unknown_cleanup(bool hasLiveSessionOrDebt) noexcept {
    return hasLiveSessionOrDebt ? UnsupportedActiveCleanup : NoSessionCleanup;
}

template<class Host> void after_server_load(Host& host, void* server,
                                          bool nativeSuccess, Word serverState) noexcept {
    // This is only a candidate! The outer 4CABD0 path can still fail and unload
    // synchronously after 4CEA60 returns. Never open worker admission here.
    if (nativeSuccess && serverState == 2) host.mark_load_succeeded(server);
}
} // namespace bf2oe_ai_transition
