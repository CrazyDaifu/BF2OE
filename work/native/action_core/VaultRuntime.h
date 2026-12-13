#pragma once
#include "VaultMotionPolicy.h"
#include "VaultCollisionNative.h"
#include "VaultMovementHook.h"

extern "C" void __cdecl BF2OEVaultDiagnostic(const char* stage);

namespace VaultRuntime {
using namespace VaultMotion;
using VaultCollisionNative::trace;

struct State {
    ActionBareOwner owner;
    void *actor, *weapon, *component, *context, *physics, *response;
    unsigned actorEpoch, weaponEpoch, thread, since, movementBudget;
    Phase phase;
    float pivotHeight, collisionRadius;
    Plan plan;
    Motion motion;
    Vec previous;
    bool airborne;
};
struct NativeTakeoff {
    void *actor, *physics, *response;
    u32 actorEpoch, ring, thread, since;
    Vec feet;
    float priorTimer;
    bool started;
};
static State state = {};
static NativeTakeoff nativeTakeoff = {};
static JumpEdge jumpEdge = {};
static volatile long foreignCommit = 0;

static void reportAttempt(const char* stage) {
    static unsigned count=0,lastTime=0;
    static const char* lastStage=nullptr;
    if(count>=48)return;
    const unsigned now=clock_ms();
    if(stage==lastStage&&now-lastTime<1000)return;
    lastStage=stage;
    lastTime=now;
    ++count;
    BF2OEVaultDiagnostic(stage);
}

static bool serverSimulation() {
    return VaultPresentation::enabled() && LocalInfantryAccess::hasLocalSimulation();
}

static bool soldier(void* actor) {
    return actor && actor == local_actor() && LocalInfantryAccess::aliveAndControlled(actor) &&
           field<void*>(actor, 0) == engine<void*>(0x8e80f8) &&
           field<void*>(actor, 0x15c) == engine<void*>(0x8e7ea0) &&
           !field<void*>(actor, 0x28) && !(field<u32>(actor, 4) & 0x20u);
}

static bool validBody(void* actor, void* physics, void* response) {
    return physics && response && field<void*>(physics, 0) == engine<void*>(0x917578) &&
           field<void*>(physics, 0x10) == actor &&
           method<void*>(physics, 0x48) == engine<void*>(0x6ea030) &&
           method<void*>(physics, 0x4c) == engine<void*>(0x6ea000) && !field<u8>(physics, 0x100) &&
           method<void*>(physics, 0x16c) == engine<void*>(0x682d50) &&
           field<void*>(response, 0x18) == actor && !PhysicsAccess::swim(actor, response) &&
           field<u32>(actor, 0x230) == 0 && field<u32>(actor, 0x234) == 0 &&
           !field<u8>(actor, 0x2f0);
}

static float pivotHeight() {
    const float* height = *engine<const float**>(0xa086f0);
    return height ? *height : 0.0f;
}

static bool feetPositionAtPivot(void* actor, float pivot, Vec& out) {
    if (method<void*>(actor, 0x68) != engine<void*>(0x71db10)) return false;
    const float* point = static_cast<const float*>(method<PtrMethod>(actor, 0x68)(actor));
    if (!point || !(pivot >= 0.30f && pivot <= 1.40f)) return false;
    out = {point[0], point[1] - pivot, point[2]};
    return VaultGeometry::valid(out);
}

static bool feetPosition(void* actor, Vec& out) {
    return feetPositionAtPivot(actor, state.pivotHeight, out);
}

static bool nativeJumpContact(void* response) {
    // B420 Soldier input reads the current contact at 5AEA5E. The collision
    // reset at 6ECB76 shifts it to +F9 and clears +FA for the next response.
    return response && field<u8>(response, 0xfa);
}

static bool takeoffContact(const Vec& feet) {
    if (nativeJumpContact(state.response)) return true;
    if (!field<u8>(state.response, 0xf9)) return false;
    VaultGeometry::Hit floor{};
    // The integrator can run between collision reset and the next contact.
    // Confirm that history still refers to support near the current feet.
    return VaultGeometry::floorWithin(trace, state.actor, feet, feet.y - 0.075f, feet.y + 0.040f, floor);
}

static void rememberNativeTakeoff(void* actor, u32 now) {
    nativeTakeoff = {};
    Vec feet{};
    if (!feetPositionAtPivot(actor, pivotHeight(), feet)) return;
    nativeTakeoff = {actor, field<void*>(actor, 0x44), field<void*>(actor, 0x48),
                     ActionCoreFrame.facts.actorEpoch, ActionCoreFrame.input.ring,
                     __readfsdword(0x24), now, feet, field<float>(actor, 0x2ac), false};
}

static bool currentTakeoff(void* actor, void* physics, void* response, u32 now) {
    const auto& jump = nativeTakeoff;
    return actor && !ActionCoreFrame.facts.inputBlocked &&
        jump.actor == actor && jump.physics == physics && jump.response == response &&
        jump.actorEpoch == ActionCoreFrame.facts.actorEpoch && jump.ring == ActionCoreFrame.input.ring &&
        jump.thread == __readfsdword(0x24) && now - jump.since <= nativeAscentWindowMs;
}

static void observeNativeTakeoff(void* actor, u32 now) {
    if (!nativeTakeoff.actor || nativeTakeoff.started) return;
    if (!actor || !currentTakeoff(actor, field<void*>(actor, 0x44), field<void*>(actor, 0x48), now)) {
        nativeTakeoff = {};
        return;
    }
    // B420 5AEAAD writes 2.0s on the original jump branch. Retain the
    // observed increase instead of comparing a later, decayed timer against
    // the previous jump's value on a second press.
    const float timer = field<float>(actor, 0x2ac);
    if (timer > nativeTakeoff.priorTimer && timer >= 1.38f && timer <= 2.0f)
        nativeTakeoff.started = true;
}

static void recordNativeJumpPacket(void* packet, void* actor, u32 now) {
    const auto& f = ActionCoreFrame.facts;
    if (state.phase != Idle || !packet || !(field<float>(packet, 9 * 4) > 0.5f) ||
        f.inputBlocked || !ActionCoreFrame.input.ring || f.actor != (u32)actor || !soldier(actor)) return;
    void* physics = field<void*>(actor, 0x44);
    void* response = field<void*>(actor, 0x48);
    if (!physics || !response || field<void*>(physics, 0) != engine<void*>(0x917578) ||
        field<void*>(physics, 0x10) != actor || field<void*>(response, 0x18) != actor ||
        !nativeJumpContact(response) || !serverSimulation()) return;
    // Capture the packet actually returned to stock infantry. Equipment,
    // gestures and vault-only conflicts must not hide a real native jump.
    // A repeat poll during the takeoff tick must not reset the origin.
    if (currentTakeoff(actor, physics, response, now) && nativeTakeoff.started) {
        float x, y, z;
        if (!PhysicsAccess::readVelocity(physics,x,y,z) || y > .20f) return;
    }
    rememberNativeTakeoff(actor, now);
}

static bool airborneStart(void* actor, void* physics, void* response, u32 now, const Vec& feet) {
    if (!currentTakeoff(actor, physics, response, now) || nativeJumpContact(response)) return false;
    float x, y, z;
    const float timer = field<float>(actor, 0x2ac);
    const auto& jump = nativeTakeoff;
    if (!jump.started && !(timer > jump.priorTimer)) return false;
    return PhysicsAccess::readVelocity(physics, x, y, z) &&
           nativeAscent(now - jump.since, timer, y, jump.feet, feet);
}

static bool direction(void* actor, Vec& out) {
    void* root = field<void*>(actor, 0x1d0);
    void* holder = root ? field<void*>(root, 0) : 0;
    void* object = holder ? field<void*>(holder, 0x10) : 0;
    if (!object || !field<void*>(object, 0) || !method<void*>(object, 0x0c)) return false;
    typedef void* (__thiscall* Query)(void*, u32);
    void* component = method<Query>(object, 0x0c)(object, *engine<u32*>(0x91c16c));
    if (!component || !field<void*>(component, 0) || !method<void*>(component, 0x80)) return false;
    const float* matrix = static_cast<const float*>(method<PtrMethod>(component, 0x80)(component));
    if (!matrix) return false;
    // Soldier::update applies the forward input to the third camera basis row.
    const float x = matrix[8], z = matrix[10];
    const float length = MovementMath::hspeed(x, z);
    if (!(length >= 0.25f && length <= 2.0f)) return false;
    out = {x / length, 0.0f, z / length};
    return true;
}

static bool hasApproachIntent(const Plan& plan, const ActionCore::InputSnapshot& input) {
    if (plan.obstacleHeight < 1.20f) return true;
    const float forward = ActionCore::valid(input, 3) ? ActionCore::value(input, 3) : 0.0f;
    const float side = ActionCore::valid(input, 0) ? ActionCore::value(input, 0) : 0.0f;
    return forward >= 0.20f && forward <= 1.0f && VaultGeometry::absolute(side) <= forward;
}

static bool makePlan(Plan& plan) {
    Vec at{}, ahead{};
    const VaultGeometry::Limits limits{
        static_cast<float>(static_cast<int>(RuntimeConfig.vaultMinHeightMm))/1000.f,
        static_cast<float>(static_cast<int>(RuntimeConfig.vaultMaxHeightMm))/1000.f,
        static_cast<float>(static_cast<int>(RuntimeConfig.vaultReachMm))/1000.f,
        static_cast<float>(static_cast<int>(RuntimeConfig.vaultLandingRiseMm))/1000.f,
        static_cast<float>(static_cast<int>(RuntimeConfig.vaultLandingDropMm))/1000.f
    };
    if (!feetPosition(state.actor, at) || !direction(state.actor, ahead)) {
        reportAttempt("vault: feet position or forward direction unavailable");
        return false;
    }
    VaultGeometry::Reject reason=VaultGeometry::Reject::None;
    const Vec* launch = state.airborne ? &nativeTakeoff.feet : nullptr;
    if (VaultGeometry::plan(trace, state.actor, at, ahead, plan, limits, state.collisionRadius, &reason, launch)) {
        if (hasApproachIntent(plan, ActionCoreFrame.input)) return true;
        reportAttempt("vault: high obstacle needs forward input");
        return false;
    }
    using VaultGeometry::Reject;
    switch (reason) {
        case Reject::Query: reportAttempt("vault: collision query unavailable"); break;
        case Reject::NoObstacle: reportAttempt("vault: no forward obstacle within reach"); break;
        case Reject::Face: reportAttempt("vault: obstacle face is angled away or moving"); break;
        case Reject::TooClose: reportAttempt("vault: collider starts inside obstacle"); break;
        case Reject::Takeoff: reportAttempt("vault: takeoff support unavailable"); break;
        case Reject::Top: reportAttempt("vault: no reachable top within allowed height"); break;
        case Reject::Rise: reportAttempt("vault: standing rise is obstructed"); break;
        case Reject::Cross: reportAttempt("vault: path over obstacle is obstructed"); break;
        case Reject::Landing: reportAttempt("vault: no supported clear landing"); break;
        default: reportAttempt("vault: geometry input or limits unavailable"); break;
    }
    return false;
}

static bool renewPlan() {
    Plan next{};
    if (!makePlan(next)) return false;
    const float alignment = next.forward.x * state.plan.forward.x + next.forward.z * state.plan.forward.z;
    const float dx = next.start.x - state.plan.start.x, dz = next.start.z - state.plan.start.z;
    if (alignment < 0.85f || dx * dx + dz * dz > 0.45f * 0.45f) return false;
    state.plan = next;
    return true;
}

static void clear(bool keepRecovery = false) {
    VaultMovementSetOwner(0, 0);
    if (!keepRecovery && (state.phase == Moving || state.phase == Landing)) VaultPresentation::cancel();
    ActionBareClear(state.owner);
    state.actor = state.weapon = state.component = state.context = state.physics = state.response = 0;
    state.airborne = false;
    state.phase = Idle;
}

static bool equipmentOwnerLive(void* actor, void* weapon) {
    return state.context && ActionBareLive(state.owner, actor, weapon) &&
           field<void*>(weapon, 0x1a4) == state.component &&
           SlideP1::animationContextFromComponent(state.component) == state.context;
}

static bool sameOwner(void* actor) {
    const auto& f = ActionCoreFrame.facts;
    return state.phase != Idle && state.thread == __readfsdword(0x24) &&
           actor && actor == state.actor && f.actor == (u32)actor && f.weapon == (u32)state.weapon &&
           !f.inputBlocked && f.weaponActive && f.actorEpoch == state.actorEpoch && f.weaponEpoch == state.weaponEpoch &&
           serverSimulation() && soldier(actor) && inspect_weapon(actor) == state.weapon &&
           state.physics == field<void*>(actor, 0x44) && state.response == field<void*>(actor, 0x48) &&
           state.pivotHeight == pivotHeight() && equipmentOwnerLive(actor, state.weapon) &&
           field<u8>(state.weapon, 0x1cc);
}

static int hip() {
    void* weapon = state.weapon;
    if (!field<void*>(weapon, 0x18c)) return VaultPresentation::hip(state.actor, weapon) ? 1 : 0;
    void *zoom, *player, *view;
    float target;
    if (!EquipmentAdsBinding(state.actor, weapon, state.context, zoom, player, view, target)) return -1;
    if (field<u32>(zoom, 0xc)) return -1;
    if (!EquipmentAdsNear(field<float>(player, 0xc0), target)) return -1;
    const int playback = EquipmentAdsFinitePlayback(state.context);
    if (playback < 0) return -1;
    return !playback && EquipmentAdsNear(field<float>(player, 0xc4), target) &&
           VaultPresentation::hip(state.actor, weapon) ? 1 : 0;
}

static void ready(u32 now) {
    state.phase = Ready;
    state.since = now;
    state.movementBudget = movementBudgetMs(state.plan);
    state.motion = {};
    state.previous = state.plan.start;
    _InterlockedExchange(&foreignCommit, 0);
    VaultMovementSetOwner(state.actor, state.physics);
}

static void consume(void* packet, bool jump) {
    ((float*)packet)[9] = 0.0f;
    if (jump) ((float*)packet)[22] = 0.0f; // the stock Space binding also selects slot 9
    if (field<void*>(state.weapon, 0x18c)) {
        ((float*)packet)[31] = 0.0f;
        EquipmentAdsSilence();
    }
}

static void replayJump(void* packet) {
    if (!state.airborne && nativeJumpContact(state.response)) {
        ((float*)packet)[9] = 1.0f;
        ((u32*)packet)[64] |= 1u << 9;
    }
}

static bool conflictingInput(const ActionCore::InputSnapshot& input, bool jump, void* weapon) {
    if (ActionCore::down(input, 8) || ActionCore::down(input, 12) ||
        (ActionCore::down(input, 31) && VaultPresentation::usesThrowEquipment(weapon)) ||
        ActionCore::down(input, 37) || ActionCore::down(input, 38) ||
        !(ActionCore::value(input, 3) >= -0.1f)) return true;
    for (u32 slot = 14; slot <= 22; ++slot) {
        if (jump && slot == 22) continue;
        if (ActionCore::down(input, slot)) return true;
    }
    return ActionCore::down(input, 45) || ActionCore::down(input, 60) || ActionCore::down(input, 61);
}

static bool busy(void* actor, void* weapon, void* context) {
    const auto& f = ActionCoreFrame.facts;
    return !context || f.deploying || f.reloadPlaying || f.inspectTracked ||
           ((f.known & ActionCore::AmmoKnown) && f.ammoState >= 2) ||
           (VaultPresentation::usesThrowEquipment(weapon) && !VaultPresentation::throwEquipmentIdle(weapon, context)) ||
           quick_movement_active(actor) || GenericHolsterDisplayOwns(actor, weapon) ||
           DefaultSideHipConsumers(actor) || SlideP1::state.mode != SlideP1::Idle ||
           DiveP0::state.active || JetP1::airborneControlActive(actor,f.actorEpoch);
}

static bool canStart(void* actor, void* weapon, bool physicalJump, u32 now, float& radius, bool& airborne) {
    const auto& f = ActionCoreFrame.facts;
    if (!serverSimulation()) { reportAttempt("vault: local simulation unavailable"); return false; }
    if (!soldier(actor) || !weapon || f.actor != (u32)actor || f.weapon != (u32)weapon ||
        f.inputBlocked || !f.weaponActive || inspect_weapon(actor) != weapon) {
        reportAttempt("vault: local infantry or equipment unavailable"); return false;
    }
    if (busy(actor, weapon, GenericHolsterEquipmentContext(weapon)) ||
        conflictingInput(ActionCoreFrame.input, physicalJump, weapon) ||
        GestureOwnsPresentation()) { reportAttempt("vault: another input or action owns movement"); return false; }
    if (!VaultPresentation::available(actor, weapon)) {
        reportAttempt("vault: first-person equipment pose unavailable"); return false;
    }
    void* physics = field<void*>(actor, 0x44);
    void* response = field<void*>(actor, 0x48);
    if (!validBody(actor, physics, response)) {
        reportAttempt("vault: standing collision body unavailable"); return false;
    }
    airborne = !nativeJumpContact(response);
    Vec feet{};
    if (airborne) {
        if (!currentTakeoff(actor, physics, response, now)) {
            reportAttempt("vault: no current native takeoff receipt"); return false;
        }
        if (!feetPositionAtPivot(actor, pivotHeight(), feet) || !airborneStart(actor, physics, response, now, feet)) {
            reportAttempt("vault: native takeoff is outside the confirmed ascent window"); return false;
        }
    } else if (!(field<float>(actor, 0x3dc) <= 0.0f)) {
        reportAttempt("vault: native jump temporarily blocked"); return false;
    }
    void* soldierInterface = (u8*)actor + 0x15c;
    typedef float (__thiscall* Dimension)(void*);
    if (method<void*>(soldierInterface, 0x68) != engine<void*>(0x5a6160) ||
        method<void*>(soldierInterface, 0x6c) != engine<void*>(0x5a6170)) {
        reportAttempt("vault: soldier dimensions unavailable"); return false;
    }
    radius = method<Dimension>(soldierInterface, 0x68)(soldierInterface);
    const float height = method<Dimension>(soldierInterface, 0x6c)(soldierInterface);
    const bool fits=radius > VaultGeometry::probeInset && radius <= 0.28f && height > 0.0f && height <= 1.76f;
    if(!fits)reportAttempt("vault: soldier dimensions outside collision envelope");
    return fits;
}

static bool begin(void* actor, void* weapon, u32 now, float radius, bool airborne) {
    state.actor = actor;
    state.weapon = weapon;
    state.physics = field<void*>(actor, 0x44);
    state.response = field<void*>(actor, 0x48);
    state.actorEpoch = ActionCoreFrame.facts.actorEpoch;
    state.weaponEpoch = ActionCoreFrame.facts.weaponEpoch;
    state.thread = __readfsdword(0x24);
    state.pivotHeight = pivotHeight();
    state.collisionRadius = radius;
    state.airborne = airborne;
    if (!(state.pivotHeight >= 0.30f && state.pivotHeight <= 1.40f)) {
        reportAttempt("vault: soldier pivot height unavailable"); clear(); return false;
    }
    if (!makePlan(state.plan)) { clear(); return false; }
    state.component = field<void*>(weapon, 0x1a4);
    state.context = GenericHolsterEquipmentContext(weapon);
    if (!state.context || !ActionBareCapture(state.owner, actor, weapon) || !equipmentOwnerLive(actor, weapon)) {
        reportAttempt("vault: action owner unavailable"); clear(); return false;
    }
    const int needsExit = EquipmentAdsNeedsExit(actor, weapon, state.context);
    if (needsExit < 0) { reportAttempt("vault: equipment ADS binding unavailable"); clear(); return false; }
    if (!needsExit) {
        if (hip() != 1) { reportAttempt("vault: held pose unavailable"); clear(); return false; }
        ready(now);
        return true;
    }

    void *zoom, *player, *view;
    float target;
    if (!EquipmentAdsBinding(actor, weapon, state.context, zoom, player, view, target)) {
        reportAttempt("vault: equipment ADS binding unavailable"); clear(); return false;
    }
    state.phase = ExitingAds;
    state.since = now;
    const u32 savedRaw = raw_aim, savedHeld = aim_held;
    void* savedCycle = aim_cycle_zoom;
    const auto savedAim = aim_state;
    EquipmentAdsSilence();
    if (field<u32>(zoom, 0xc)) reconcile(zoom, true);
    else ReloadZoomUserExit(zoom);
    if (sameOwner(actor) && hip() >= 0) return true;
    raw_aim = savedRaw;
    aim_held = savedHeld;
    aim_cycle_zoom = savedCycle;
    aim_state = savedAim;
    reportAttempt("vault: could not establish ADS exit");
    clear();
    return false;
}

static void input(void* packet, void* actor, bool movementConflict, u32& reasons) {
    const auto& f = ActionCoreFrame;
    const bool pressed = ActionCore::down(f.input, 9);
    const bool edge = jumpEdge.sample(f.facts.actorEpoch, f.input.ring, pressed, !packet || f.facts.inputBlocked);
    const u32 now = f.input.now;
    if (state.phase == Idle) observeNativeTakeoff(actor, now);
    if (state.phase != Idle) {
        if (foreignCommit && _InterlockedExchange(&foreignCommit, 0))
            reportAttempt("vault: movement commit ran on another thread");
        if (movementConflict || !sameOwner(actor) || !validBody(actor, state.physics, state.response)) {
            reportAttempt("vault: active route lost its infantry or input ownership");
            clear();
            return;
        }
        if (conflictingInput(f.input, pressed, state.weapon) || busy(actor, state.weapon, state.context)) {
            reportAttempt("vault: active route yielded to another action");
            if (ownsUnplayedJump(state.phase)) replayJump(packet);
            clear();
            return;
        }
        if (state.phase == ExitingAds) {
            Vec feet{};
            const bool eligible = state.airborne ?
                feetPosition(actor, feet) && airborneStart(actor, state.physics, state.response, now, feet) :
                nativeJumpContact(state.response);
            const AdsResult result = afterAds(true, eligible, hip(), now - state.since);
            if (result == Discard) {
                reportAttempt("vault: takeoff is no longer valid while leaving ADS");
                clear();
                return;
            }
            if (result == UseNativeJump) state.phase = ReplayJump;
            if (result == UsePlan) {
                if (renewPlan() && VaultPresentation::available(actor, state.weapon)) ready(now);
                else state.phase = ReplayJump;
            }
        }
        if (state.phase == Ready && now - state.since >= startTimeoutMs) {
            reportAttempt("vault: ready route expired before movement commit");
            state.phase = ReplayJump;
        }
        if (state.phase == ReplayJump) {
            replayJump(packet);
            clear();
            return;
        }
        if (state.phase == Moving || state.phase == Landing) {
            if (now - state.since >= state.movementBudget) {
                reportAttempt("vault: active movement timed out");
                clear();
                return;
            }
        }
    } else if (edge) {
        if (movementConflict || !(field<float>(packet, 9 * 4) > 0.5f)) {
            reportAttempt("vault: native jump was consumed before admission");
        } else {
            void* weapon = actor ? inspect_weapon(actor) : 0;
            float radius = 0;
            bool airborne = false;
            if (canStart(actor, weapon, pressed, now, radius, airborne)) {
                if (begin(actor, weapon, now, radius, airborne)) {
                    if (!airborne) nativeTakeoff = {};
                    reportAttempt(state.phase == ExitingAds ? "vault: waiting for ADS exit" : "vault: waiting for movement");
                }
            }
        }
    }
    if (state.phase != Idle) {
        if (pressed) reasons |= InputFocusDiag::JumpSuppressed;
        consume(packet, pressed);
    }
}

static bool blocksAim(void* zoom) {
    if (!zoom || state.phase == Idle || state.phase == ReplayJump ||
        state.thread != __readfsdword(0x24)) return false;
    return sameOwner(local_actor()) && field<void*>(state.weapon, 0x18c) == zoom;
}

static void failedMove(bool starting, const char* stage) {
    reportAttempt(stage);
    if (starting) {
        VaultMovementSetOwner(0, 0);
        state.phase = ReplayJump;
    } else clear();
}
} // namespace VaultRuntime

static const float* VaultPositionCommit(void* actor, const float* nativeTarget, float* replacement, float dt) {
    using namespace VaultRuntime;
    if (state.thread != __readfsdword(0x24)) {
        _InterlockedExchange(&foreignCommit, 1);
        return nativeTarget;
    }
    if (!sameOwner(actor) || !validBody(actor, state.physics, state.response)) {
        reportAttempt("vault: movement commit lost its infantry or body ownership");
        clear();
        return nativeTarget;
    }
    const u32 now = clock_ms();
    const bool starting = state.phase == Ready;
    if ((!starting && state.phase != Moving && state.phase != Landing) ||
        now - ActionCoreFrame.input.now >= 180 ||
        now - state.since >= (starting ? startTimeoutMs : state.movementBudget)) {
        failedMove(starting, "vault: movement commit arrived outside its input window");
        return nativeTarget;
    }
    Vec from{}, to{};
    if (!feetPosition(actor, from) || !near(from, state.previous)) {
        failedMove(starting, "vault: current feet differ from the checked route");
        return nativeTarget;
    }
    if (state.phase == Landing) {
        clear(VaultPresentation::landed(now));
        return nativeTarget;
    }
    if (starting && !hasApproachIntent(state.plan, ActionCoreFrame.input)) {
        failedMove(true, "vault: forward input released before climbing");
        return nativeTarget;
    }
    const bool crossing = state.motion.segment == 1 && state.motion.elapsed == 0.0f;
    if (!state.motion.next(state.plan, dt, to)) {
        failedMove(starting, "vault: movement step is outside the supported timestep");
        return nativeTarget;
    }
    if (!VaultGeometry::stepClear(trace, actor, from, to, state.plan.forward, state.plan.radius)) {
        failedMove(starting, "vault: movement step is obstructed or its collision query failed");
        return nativeTarget;
    }
    if ((starting || crossing || state.motion.segment >= 2) &&
        !VaultGeometry::landingSupported(trace, actor, state.plan)) {
        failedMove(starting, "vault: landing support changed during movement");
        return nativeTarget;
    }
    if (starting && !(state.airborne ? airborneStart(actor, state.physics, state.response, now, from) :
        field<float>(actor, 0x3dc) <= 0.0f && takeoffContact(from))) {
        failedMove(true, "vault: takeoff support lost before movement");
        return nativeTarget;
    }
    if (starting && (hip() != 1 || !VaultPresentation::start(actor, state.weapon, now, state.movementBudget))) {
        failedMove(true, "vault: first-person pose not ready at movement commit");
        return nativeTarget;
    }
    if (starting) {
        state.since = now;
        nativeTakeoff = {};
        reportAttempt(state.airborne ? "vault: movement accepted during native jump" : "vault: movement accepted");
    }
    state.phase = state.motion.segment == 3 ? Landing : Moving;
    state.previous = to;
    typedef void (__thiscall* Velocity)(void*, const float*);
    const float step[3] = {(to.x - from.x) / dt, (to.y - from.y) / dt, (to.z - from.z) / dt};
    method<Velocity>(state.physics, 0x16c)(state.physics, step);
    // The point integrator has already advanced the velocity accumulator. Keep
    // gravity from stockpiling a fall while these checked position steps run.
    float horizontal[3];
    if (PhysicsAccess::readVelocity(state.physics, horizontal[0], horizontal[1], horizontal[2]) &&
        VaultGeometry::valid({horizontal[0], horizontal[1], horizontal[2]}) &&
        method<void*>(state.physics, 0x64) == engine<void*>(0x6f38b0)) {
        horizontal[1] = 0.0f;
        method<Velocity>(state.physics, 0x64)(state.physics, horizontal);
    }
    replacement[0] = to.x;
    replacement[1] = to.y + state.pivotHeight;
    replacement[2] = to.z;
    // Motion::next has bounded dt to 1–100 ms. Convert through int so the
    // x86 payload does not require an unsigned float-to-integer CRT helper.
    const int stepMs = static_cast<int>(dt * 1000.0f + 0.5f);
    VaultPresentation::advance(state.motion.visualProgress(), now, static_cast<u32>(stepMs));
    return replacement;
}

static void VaultInput(void* packet, void* actor, bool movementConflict, u32& reasons) {
    if (!VaultPresentation::enabled()) {
        if (VaultRuntime::state.phase != VaultMotion::Idle) VaultRuntime::clear();
        VaultRuntime::nativeTakeoff = {};
        return;
    }
    VaultRuntime::input(packet, actor, movementConflict, reasons);
    VaultRuntime::recordNativeJumpPacket(packet, actor, ActionCoreFrame.input.now);
}

static void VaultSuspendForSwim() {
    const auto& f = ActionCoreFrame;
    if (VaultRuntime::state.phase != VaultMotion::Idle) VaultRuntime::clear();
    VaultRuntime::nativeTakeoff = {};
    VaultRuntime::jumpEdge.sample(f.facts.actorEpoch, f.input.ring,
        ActionCore::down(f.input, 9), f.facts.inputBlocked);
}

static bool VaultBlocksAim(void* zoom) { return VaultRuntime::blocksAim(zoom); }

static bool VaultOwnsJump(void* actor) {
    using namespace VaultRuntime;
    return state.phase!=ReplayJump&&sameOwner(actor);
}
