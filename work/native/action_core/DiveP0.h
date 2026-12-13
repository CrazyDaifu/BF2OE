#pragma once
#include "DiveP0Policy.h"

namespace DiveP0 {
struct State {
    u32 active, lastCapture, lastRawProne, pendingDiveEdge, launchPending;
    u32 lastBoundPrimary, lastBoundSecondary, pendingBindingEdge;
    u32 started, actorEpoch, pendingDiveAt;
    void* actor;
    void* physics;
    void* response;
    float dirX, dirZ, entrySpeed;
};
static State state = {};
typedef GroundActionFov::State FovState;
static FovState fov = {};

static bool enabled() { return RuntimeConfig.diveEnabled != 0; }
static u32 durationMs(){u32 v=RuntimeConfig.diveDurationMs;return (v>=300&&v<=2000)?v:DiveP0Policy::DurationMs;}
static bool ownsMovement(void* actor){
    return state.active && enabled() && actor==state.actor &&
        state.actorEpoch==ActionCoreFrame.facts.actorEpoch &&
        field<void*>(actor,0x44)==state.physics && field<void*>(actor,0x48)==state.response &&
        clock_ms()-state.started<durationMs();
}
static float verticalSpeed(){u32 v=RuntimeConfig.diveVerticalSpeedMilliMps;return (v>=1000&&v<=10000)?(float)v/1000.0f:DiveP0Policy::LaunchVerticalMps;}
static float boostMultiplier(){u32 v=RuntimeConfig.diveSpeedPercent;return (v>=100&&v<=600)?(float)v/100.0f:2.8f;}
static float maxHorizontalSpeed(){u32 v=RuntimeConfig.diveMaxHorizontalSpeedMilliMps;return (v>=10000&&v<=60000)?(float)v/1000.0f:DiveP0Policy::MaxTargetSpeed;}
static float boostedFov(float base){
    return DiveP0Policy::boostedFov(base,RuntimeConfig.diveFovPercent);
}
static void beginFov(){GroundActionFov::begin(fov,state.actor,boostedFov);}
static void restoreFov(){GroundActionFov::restore(fov);}
static void playerSetFov(void* player,float target,float duration){GroundActionFov::output(fov,state.active&&enabled(),player,target,duration,boostedFov);}
static void binding(bool actionDown, bool secondary) {
    u32 down = actionDown ? 1u : 0u;
    u32 wasPrimary = state.lastBoundPrimary;
    u32 wasSecondary = state.lastBoundSecondary;
    if (secondary) state.lastBoundSecondary = down;
    else state.lastBoundPrimary = down;
    if (enabled() && DiveP0Policy::bindingEdge(state.lastBoundPrimary,
                                               state.lastBoundSecondary,
                                               wasPrimary, wasSecondary))
        state.pendingBindingEdge = 1;
}
static bool pendingBindingEdge() { return state.pendingBindingEdge != 0; }
static void clearActive() {
    if(state.active)restoreFov();
    state.active = state.launchPending = 0;
    state.started = state.actorEpoch = 0;
    state.actor = state.physics = state.response = 0;
    state.dirX = state.dirZ = state.entrySpeed = 0.0f;
}

static bool request(bool proneEdge) {
    using namespace ActionCore;
    Frame& f = ActionCoreFrame;
    const InputSnapshot& s = f.input;
    if (!proneEdge || !enabled() || f.facts.inputBlocked || !f.facts.actor || !f.facts.localInfantry)
        return false;
    void* actor = (void*)f.facts.actor;
    if (local_actor() != actor || !LocalInfantryAccess::aliveAndControlled(actor)) return false;
    if (SlideP1::state.mode != SlideP1::Idle) return false;
    u32 currentStance = field<u32>(actor, 0x230);
    u32 requestedStance = field<u32>(actor, 0x234);
    // The native c_PILie path may advance currentStance before this input hook runs.
    bool proneTransition = DiveP0Policy::acceptsProneRequest(currentStance, requestedStance);
    void* physics = field<void*>(actor, 0x44);
    void* response = field<void*>(actor, 0x48);
    if (!physics || !response) return false;
    bool swimming = PhysicsAccess::swim(actor, response);
    bool grounded = PhysicsAccess::stableContact(response);
    bool jumping = down(s, 9);
    if (down(s, 38)) return false;
    float x, y, z;
    if (!PhysicsAccess::readVelocity(physics, x, y, z)) return false;
    float speed = MovementMath::hspeed(x, z);
    if (!DiveP0Policy::eligible(enabled(), proneEdge ? 1u : 0u, f.facts.localInfantry,
                                LocalInfantryAccess::aliveAndControlled(actor) ? 1u : 0u,
                                proneTransition ? 1u : 0u, grounded ? 1u : 0u,
                                f.facts.inputBlocked, swimming ? 1u : 0u,
                                jumping ? 1u : 0u, speed, MovementParameters::triggerSpeed())) return false;
    state.active = 1;
    state.launchPending = 1;
    state.started = clock_ms();
    state.actorEpoch = f.facts.actorEpoch;
    state.actor = actor;
    state.physics = physics;
    state.response = response;
    state.entrySpeed = speed;
    state.dirX = x / speed;
    state.dirZ = z / speed;
    return true;
}

static void input() {
    using namespace ActionCore;
    Frame& f = ActionCoreFrame;
    if (!f.captures) return;
    bool newCapture = f.captures != state.lastCapture;
    if (newCapture) {
        state.lastCapture = f.captures;
        // Keep native Action 37 intact and let BF2 resolve the active 3P specialMoves
        // entry or its ordinary-prone fallback. A direct Play() here could overlap
        // the animation already dispatched by the native input path.
        bool prone = ActionCore::value(f.input, 37) > 0.5f;
        bool edge = DiveP0Policy::actionEdge(prone ? 1u : 0u,
                                             state.lastRawProne,
                                             state.pendingBindingEdge);
        state.pendingBindingEdge = 0;
        state.lastRawProne = prone ? 1u : 0u;
        if (edge && enabled()) {
            state.pendingDiveEdge = 1;
            state.pendingDiveAt = clock_ms();
        }
    }
    if (state.active &&
        (!enabled() || f.facts.inputBlocked || f.facts.actor != (u32)state.actor ||
         f.facts.actorEpoch != state.actorEpoch ||
         field<void*>(state.actor, 0x48) != state.response || down(f.input, 9) ||
         clock_ms() - state.started >= durationMs())) clearActive();
    if(state.active&&!state.launchPending&&!fov.engaged)beginFov();
    if (!state.active && state.pendingDiveEdge) {
        u32 now = clock_ms();
        if (!DiveP0Policy::edgePending(1, now - state.pendingDiveAt)) {
            state.pendingDiveEdge = 0;
        } else if (request(true)) {
            state.pendingDiveEdge = 0;
        }
    }
}

static void submit(void* response, float* v) {
    if (!state.active || !v) return;
    // The movement hook is global: other soldiers submit here every frame.
    // Their response must not cancel the local player's active dive.
    if (response != state.response) return;
    using namespace ActionCore;
    Frame& f = ActionCoreFrame;
    u32 elapsed = clock_ms() - state.started;
    if (!enabled() || f.facts.inputBlocked || elapsed >= durationMs() ||
        f.facts.actor != (u32)state.actor || f.facts.actorEpoch != state.actorEpoch ||
        field<void*>(state.actor, 0x44) != state.physics ||
        field<void*>(state.actor, 0x48) != state.response ||
        !LocalInfantryAccess::aliveAndControlled(state.actor) || PhysicsAccess::swim(state.actor, state.response)) {
        clearActive();
        return;
    }
    u32 current = field<u32>(state.actor, 0x230);
    u32 requested = field<u32>(state.actor, 0x234);
    if (current > 2 || requested > 2) { clearActive(); return; }
    float nativeSpeed = MovementMath::hspeed(v[0], v[2]);
    float target = DiveP0Policy::targetSpeed(state.entrySpeed, nativeSpeed, elapsed, MovementParameters::triggerSpeed(),durationMs(),boostMultiplier(),maxHorizontalSpeed());
    if (target > nativeSpeed) {
        v[0] = state.dirX * target;
        v[2] = state.dirZ * target;
    }
}

static void submitPost(void* response) {
    if (!state.active || !state.launchPending || response != state.response) return;
    state.launchPending = 0; // consume before calling into the engine
    using namespace ActionCore;
    Frame& f = ActionCoreFrame;
    void* actor = state.actor;
    if (!enabled() || !actor ||
        f.facts.actor != (u32)actor || f.facts.actorEpoch != state.actorEpoch ||
        field<void*>(actor, 0x44) != state.physics ||
        field<void*>(actor, 0x48) != state.response ||
        !LocalInfantryAccess::aliveAndControlled(actor) || PhysicsAccess::swim(actor, response)) {
        clearActive();
        return;
    }
    void* vtable = field<void*>(state.physics, 0);
    if (!vtable || field<void*>(vtable, 0x6c) != engine<void*>(0x6f37d0)) return;
    typedef void (__thiscall* AddVelocity)(void*, const float*);
    // Horizontal speed was already submitted as a configurable multiplier of
    // entry speed. The post-submit impulse only supplies the upward launch.
    float delta[3] = {0.0f,verticalSpeed(),0.0f};
    method<AddVelocity>(state.physics, 0x6c)(state.physics, delta);
    // BF2's native prone transition can reset an FOV set on the input edge.
    // Start the visual effect after the movement submit has been accepted.
    if(!fov.engaged)beginFov();
}
}

static void DiveP0Input() { DiveP0::input(); }
