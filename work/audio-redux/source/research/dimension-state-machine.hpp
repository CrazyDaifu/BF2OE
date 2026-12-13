// Research-only reducer: no OpenAL, engine calls, hooks, or global singleton.
#pragma once
#include <cstdint>
#include <unordered_map>
#include <stdexcept>

namespace dimension_bridge {
using Handle = std::uintptr_t;
using Serial = std::uint64_t;
enum class Dimension { Unknown, Two, Three };
struct Pending {
    Handle owner{}, frame{};
    std::uint32_t source{};
    Serial publishedAt{};
    Dimension dimension{Dimension::Unknown};
    bool valid{};
};
struct Request {
    float gain{1}, left{-0.5235988f}, right{0.5235988f};
    int spatialize{2}; // AL_AUTO_SOFT
    bool relative{}, directChannels{};
};
struct Plan {
    float gain{}, left{}, right{};
    int spatialize{};
    bool forced{};
};
struct Source {
    Serial generation{}, lease{}, invalidatedAt{};
    Handle owner{};
    Dimension dimension{Dimension::Unknown};
    Request requested{};
    bool stereo{};
};
struct Context {
    Serial generation{}, createdAt{};
    std::unordered_map<std::uint32_t, Source> sources;
};
class State {
    Serial serial_{};
    std::unordered_map<Handle, Context> contexts_;
    Serial next() {
        if(++serial_ == 0) throw std::overflow_error("research serial exhausted");
        return serial_;
    }
public:
    // Caller serializes reducer access. Production publisher needs an atomic
    // lifecycle-clock load, with lifecycle event ordering defined by wrappers.
    Serial clock() const { return serial_; }
    void contextCreated(Handle context) {
        if(!context) return;
        const auto n = next();
        contexts_[context] = Context{n, n, {}};
    }
    void contextRetired(Handle context) { next(); contexts_.erase(context); }
    Source* find(Handle context, std::uint32_t id) {
        const auto c = contexts_.find(context);
        if(c == contexts_.end()) return nullptr;
        const auto s = c->second.sources.find(id);
        return s == c->second.sources.end() ? nullptr : &s->second;
    }
    // Only observed successful generation establishes a live source. This
    // parameter is an event contract, not a suggestion to drain alGetError.
    void generated(Handle context, std::uint32_t id, bool accepted) {
        const auto c = contexts_.find(context);
        if(!accepted || !id || c == contexts_.end()) return;
        const auto n = next();
        Source s; s.generation = s.lease = s.invalidatedAt = n;
        c->second.sources[id] = s;
    }
    void deleted(Handle context, std::uint32_t id) {
        next();
        const auto c = contexts_.find(context);
        if(c != contexts_.end()) c->second.sources.erase(id);
    }
    // A confirmed owner boundary: successful BUFFER=0/pool retirement or
    // another independently established transfer. A nonzero BUFFER rebind
    // alone is NOT an owner boundary; an early replay may precede a predicate.
    void bufferBoundary(Handle context, std::uint32_t id) {
        const auto n = next();
        if(auto* s = find(context,id)) {
            s->lease = s->invalidatedAt = n;
            s->owner = 0; s->dimension = Dimension::Unknown;
        }
    }
    void stereoObserved(Handle context, std::uint32_t id, bool stereo) {
        if(auto* s = find(context,id)) s->stereo = stereo;
    }
    void bufferRebound(Handle context, std::uint32_t id, bool stereo, bool accepted) {
        if(accepted) stereoObserved(context,id,stereo);
    }
    // Queue, unqueue (even becoming empty), stop, rewind, and replay do not
    // change ownership. Stereo occupancy is separately observed on success.
    void playbackOrQueueEvent(Handle, std::uint32_t) {}
    void requested(Handle context, std::uint32_t id, const Request& request) {
        if(auto* s = find(context,id)) s->requested = request;
    }
    void publish(Pending& tls, Handle owner, std::uint32_t id,
                 unsigned char lowAL, Handle updateFrame) const {
        // Replace, never append: a nested update may make the outer update
        // Unknown, but must never give it the nested owner's predicate.
        tls = Pending{owner, updateFrame, id, serial_,
            lowAL ? Dimension::Three : Dimension::Two,
            owner != 0 && id != 0 && updateFrame != 0};
    }
    // Invoke ONLY at matched BF2 update gain returnsite (RVA 0x1385E),
    // before applying gain. Context is the effective context of that actual
    // AL call; publisher never chooses a context. No AL operation occurs here.
    Dimension consumeUpdateGain(Pending& tls, Handle effectiveContext,
                                std::uint32_t id, Handle updateFrame) {
        const Pending pending = tls;
        tls = {};
        auto* s = find(effectiveContext,id);
        if(!s) return Dimension::Unknown;
        // Every matching engine gain requires fresh proof; no prior-frame
        // fallback when a publisher/nesting/context association was lost.
        s->dimension = Dimension::Unknown;
        const auto& context = contexts_.at(effectiveContext);
        if(!pending.valid || pending.source != id || pending.frame != updateFrame
            || context.createdAt > pending.publishedAt
            || s->invalidatedAt > pending.publishedAt)
            return s->dimension;
        // An observed different pointer is a conflict, not proof of a valid
        // ownership transfer. BF2's BUFFER boundary must retire the old lease.
        if(s->owner && s->owner != pending.owner) return s->dimension;
        if(!s->owner) {
            s->lease = next();
            s->owner = pending.owner;
        }
        s->dimension = pending.dimension;
        return s->dimension;
    }
    // Freshly derive backend values from application-requested values, never
    // from our prior output. Unknown baseline policy is supplied explicitly.
    Plan plan(Handle context, std::uint32_t id,
              bool existingHeuristicCandidate = false) {
        const auto* s = find(context,id);
        if(!s) return {};
        const auto& r = s->requested;
        const bool eligible = s->stereo && !r.relative && !r.directChannels
            && r.spatialize != 0;
        const bool force = eligible && (s->dimension == Dimension::Three
            || (s->dimension == Dimension::Unknown && existingHeuristicCandidate));
        return {r.gain * (force ? .5f : 1.f), force ? 0.f : r.left,
                force ? 0.f : r.right, force ? 1 : r.spatialize, force};
    }
};
} // namespace dimension_bridge
