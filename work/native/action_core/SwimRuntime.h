#pragma once

#include "SwimPresentationState.h"
#include "SwimVerticalPolicy.h"
#include "../../../lens-mvp/source/swim_scene_sample.hpp"
#include "SwimBreathPolicy.h"
#include "SprintStaminaPolicy.h"

// Fast rejection at the native hooks. The matching native object is validated
// again before use. No game-owned pointer is retained beyond this input owner.
static void* volatile swimObservedPhysics;
static void* volatile swimObservedResponse;
static void* volatile swimObservedEye;
static void* volatile swimObservedSoldier;
static void* volatile swimBreathSoldier;
static volatile bool swimWatchBindings;

namespace SwimRuntime {
using namespace SwimVerticalPolicy;
static constexpr u32 SampleLifetimeMs = 150;
static constexpr u32 SceneDryTailMs = 3200;

struct Owner {
    void *actor, *physics, *response, *inside, *ring;
    u32 id, epoch, thread;
};
struct Binding {
    u32 device, button, scanCode;
    bool seen, held;
};
struct Bindings {
    Binding source[2][2][4]; // infantry/default, primary/secondary, actions 9/38/37/22
    Owner owner;
    u32 since;
};
struct Packet {
    void* buffer;
    u32 serial, since, suppress;
    int intent;
    bool hasDirections;
};
struct Water {
    void* terrain;
    float x, y, z, height, depth, lowest;
    u32 since, epoch;
    bool pending;
};
struct Eye {
    void* terrain;
    float x, y, z, height, actorY;
    u32 since, epoch;
    bool valid;
};

// The camera can outlive the input owner for the brief, proven dry tail.
struct Scene {
    Owner viewOwner;
    void* terrain;
    u32 session, drySince;
    bool dry;
};

enum VerticalBoundary { NoBoundary, StartDive, FindSurface };
struct VerticalTransition {
    VerticalBoundary boundary;
    void* terrain;
    float height, bodyLimit;
    u32 at;
};

static Owner owner{};
static Bindings bindings{};
static Packet packet{};
static Water water{};
static Eye eye{};
static Scene scene{};
static u32 sceneSequence;
static SwimBreathPolicy::State breath{};
static Owner breathOwner{};
static void* breathTerrain;
struct DrowningReceipt { void* actor; u32 id, epoch, at; };
static DrowningReceipt lastDrowning{};
static u32 heldUntilRelease, diveEdge;
static bool diveButtonLatched;
static bool diveActive;
static VerticalTransition verticalTransition{};
static volatile long stateLock;

struct Lock {
    const bool held = _InterlockedCompareExchange(&stateLock, 1, 0) == 0;
    ~Lock(){if(held)_InterlockedExchange(&stateLock, 0);}
};

static bool enabled() {
    return RuntimeConfig.magic == 0x32434642u && RuntimeConfig.version == RuntimeConfigVersion &&
           RuntimeConfig.swimEnabled == 1;
}
static bool fresh(u32 now, u32 since) { return now - since <= SampleLifetimeMs; }
static bool coordinate(float v) { return v >= -50000.f && v <= 50000.f; }
static bool heightValue(float v) { return v > -10000.f && v < 10000.f; }
static bool sameOwner(const Owner& a, const Owner& b) {
    return a.actor == b.actor && a.id == b.id && a.epoch == b.epoch &&
           a.physics == b.physics && a.response == b.response && a.inside == b.inside &&
           a.ring == b.ring && a.thread == b.thread;
}

static void clearDive() {
    diveActive = false;
    verticalTransition = {};
}

static void clearBreath() {
    breath = {};
    breathOwner = {};
    breathTerrain = nullptr;
    swimBreathSoldier = nullptr;
}

static void* terrain();

static void noteSceneEye(void* world, u32 now) {
    if (!scene.session || !sameOwner(scene.viewOwner, owner) || scene.terrain != world ||
        (scene.dry && now - scene.drySince > SceneDryTailMs)) {
        clearBreath();
        if (++sceneSequence == 0) ++sceneSequence;
        scene = {owner, world, sceneSequence, 0, false};
    } else scene.dry = false;
}

static void noteSceneDry(u32 now) {
    if (!scene.session || scene.dry || !sameOwner(scene.viewOwner, owner)) return;
    if (!eye.valid || eye.terrain != scene.terrain || eye.epoch != owner.epoch ||
        !fresh(now, eye.since) || terrain() != scene.terrain) return;
    scene.dry = true;
    scene.drySince = now;
}

static void bindOwner(const Owner& next) {
    if (next.actor && !sameOwner(scene.viewOwner, next)) scene = {};
    if (next.actor && breathOwner.actor && !sameOwner(breathOwner, next)) clearBreath();
    swimObservedPhysics = 0;
    swimObservedResponse = 0;
    swimObservedEye = 0;
    swimObservedSoldier = 0;
    swimWatchBindings = false;
    owner = next;
    bindings = {};
    water = {};
    eye = {};
    packet = {};
    heldUntilRelease = 0;
    diveButtonLatched = false;
    clearDive();
    swimObservedPhysics = next.physics;
    swimObservedResponse = next.response;
    swimObservedEye = next.inside;
    swimObservedSoldier = next.actor;
}

static bool inspectOwner(void* ring, void* buffer, Owner& out) {
    const auto& frame = ActionCoreFrame;
    if (!enabled() || !ring || !buffer || frame.facts.inputBlocked || !frame.facts.localInfantry ||
        frame.input.ring != (u32)ring || frame.input.packet != (u32)buffer) return false;
    auto* actor = (void*)frame.facts.actor;
    if (!actor || field<void*>(actor, 0) != engine<void*>(0x8e80f8) ||
        field<void*>(actor, 0x28) || (field<u32>(actor, 4) & 0x20u)) return false;
    auto* physics = field<void*>(actor, 0x44);
    auto* response = field<void*>(actor, 0x48);
    if (!physics || !response ||
        field<void*>(physics, 0) != engine<void*>(0x917578) ||
        field<void*>(response, 0) != engine<void*>(0x9179f8) ||
        field<void*>(physics, 0x10) != actor || field<void*>(response, 0x18) != actor ||
        !LocalInfantryAccess::aliveAndControlled(actor) || !LocalInfantryAccess::hasLocalSimulation()) return false;
    auto* view = VaultPresentation::firstPersonView(LocalInfantryAccess::currentLocalPlayer(), actor);
    if (!view) return false;
    out = {actor, physics, response, (u8*)view - 0x1c8, ring,
           field<u32>(actor, 0x10), frame.facts.actorEpoch, __readfsdword(0x24)};
    return true;
}

static bool stillOwned(const Owner& bound) {
    const auto& frame = ActionCoreFrame;
    void* actor = bound.actor;
    return enabled() && actor && frame.facts.actor == (u32)actor &&
           !frame.facts.inputBlocked && frame.facts.actorEpoch == bound.epoch &&
           frame.input.ring == (u32)bound.ring && !field<u32>(bound.ring, 0x38) &&
           field<u32>(actor, 0x10) == bound.id && !field<void*>(actor, 0x28) &&
           !(field<u32>(actor, 4) & 0x20u) && field<void*>(actor, 0x44) == bound.physics &&
           field<void*>(actor, 0x48) == bound.response && field<void*>(bound.physics, 0x10) == actor &&
           field<void*>(bound.response, 0x18) == actor;
}

static bool stillOwned(void* actor) {
    return actor == owner.actor && stillOwned(owner);
}

static bool insideStillCurrent(const Owner& bound) {
    if (!LocalInfantryAccess::aliveAndControlled(bound.actor)) return false;
    auto* view = VaultPresentation::firstPersonView(LocalInfantryAccess::currentLocalPlayer(), bound.actor);
    return view && (u8*)view - 0x1c8 == bound.inside;
}
static int actionIndex(u32 action) {
    switch(action) {
    case 9: return 0;
    case 38: return 1;
    case 37: return 2;
    case 22: return 3;
    default: return -1;
    }
}

static bool watchBinding(u32 action) {
    return swimWatchBindings && enabled() && actionIndex(action) >= 0;
}

static void recordBinding(int mapKind, bool secondary, u32 action, const void* descriptor, bool held) {
    const int index = actionIndex(action);
    if (index < 0 || mapKind < 0 || !descriptor) return;
    const u32 now = clock_ms();
    Lock lock;
    if (!lock.held || !swimWatchBindings || owner.thread != __readfsdword(0x24)) return;
    if (!sameOwner(bindings.owner, owner) || !fresh(now, bindings.since)) {
        bindings = {};
        bindings.owner = owner;
        bindings.since = now;
    }
    const auto* data = (const u32*)descriptor;
    bindings.source[mapKind][secondary][index] = {
        data[0], data[2], ((const u8*)descriptor)[0x0c], true, held
    };
}

static bool sameButton(const Binding& a, const Binding& b) {
    return a.seen && b.seen && a.device && a.device == b.device &&
           a.button == b.button && a.scanCode == b.scanCode;
}

static bool pairedSlot(unsigned masked) {
    bool any = false;
    for (const auto& map : bindings.source) for(const auto& side : map) {
        const Binding& slot = side[3];
        if (!slot.seen || !slot.held) continue;
        bool matched = false;
        for (const auto& family : bindings.source) for (const auto& alternative : family)
            for (unsigned i = 0; i < 3; ++i)
                if ((masked & (1u << i)) && alternative[i].held && sameButton(slot, alternative[i]))
                    matched = true;
        if (!matched) return false; // Independently held slot command is native.
        any = true;
    }
    return any;
}

static unsigned readInput(void* ring, void* buffer) {
    Owner local{};
    const bool current = inspectOwner(ring, buffer, local);
    Lock lock;
    if (!lock.held) return 0;
    const bool valid = current && (swimWatchBindings || PhysicsAccess::swim(local.actor, local.response));
    const Owner next = valid ? local : Owner{};
    if (!sameOwner(owner, next)) bindOwner(next);
    if (!valid) return 0;
    const u32 now = ActionCoreFrame.input.now;
    const u32 serial = ActionCoreFrame.input.serial;
    if (packet.buffer == buffer && packet.serial == serial) return packet.suppress;
    const bool swimming = PhysicsAccess::swim(owner.actor, owner.response);
    unsigned seen = 0, held = 0;
    const bool observed = sameOwner(owner, bindings.owner) && fresh(now, bindings.since);
    if (observed) for (const auto& map : bindings.source) for (const auto& side : map)
        for (unsigned i = 0; i < 3; ++i) {
            if (side[i].seen) seen |= 1u << i;
            if (side[i].held) held |= 1u << i;
        }
    unsigned masked = suppress(heldUntilRelease, seen, held, swimming);
    if (observed && masked && pairedSlot(masked)) masked |= PairedSlot;
    packet = {buffer, serial, now, masked, intent(held), seen != 0};
    if (packet.intent < 0 && verticalTransition.boundary == FindSurface) verticalTransition = {};
    bindings = {};
    swimWatchBindings = swimming || heldUntilRelease;
    if ((seen & (Crouch | Prone)) && !(held & (Crouch | Prone))) diveButtonLatched = false;
    if (swimming && packet.hasDirections && packet.intent < 0 && !diveButtonLatched) {
        ++diveEdge;
        diveButtonLatched = true;
    }
    if (!swimming) {
        noteSceneDry(now);
        water = {};
        eye = {};
        clearDive();
    }
    return masked;
}

static void* terrain() {
    void* object = *engine<void**>(0xa07e28);
    return object && field<void*>(object, 0) == engine<void*>(0x917060) ? object : nullptr;
}

static void* waterTile(void* world, float x, float z) {
    if (!world || !coordinate(x) || !coordinate(z)) return nullptr;
    typedef bool (__thiscall* InBounds)(void*, float, float);
    typedef void* (__thiscall* Tile)(void*, float, float);
    if (!method<InBounds>(world, 0x9c)(world, x, z)) return nullptr;
    void* tile = method<Tile>(world, 0x4c)(world, x, z);
    return tile && field<void*>(tile, 0) == engine<void*>(0x9186b0) ? tile : nullptr;
}

static bool observedHeight(void* world, float x, float z, float height) {
    // The proven native query returns zero on failure. Legitimate height zero
    // is admitted only when the same coordinates resolve to a real tile.
    return world && coordinate(x) && coordinate(z) && heightValue(height) &&
           (height != 0 || waterTile(world, x, z));
}

static bool heightMatches(void* world, float x, float z, float observed) {
    void* tile = waterTile(world, x, z);
    if (!tile) return false;
    typedef float (__thiscall* Height)(void*, float, float);
    const float actual = method<Height>(tile, 0xe0)(tile, x, z);
    return heightValue(actual) && abs(actual - observed) <= .01f;
}

static float stopDepth() {
    auto* limit = *engine<const float**>(0xa086f4);
    return limit ? *limit : 0.f;
}

static const float* bodyPosition(void* actor) {
    return method<void*>(actor, 0x68) == engine<void*>(0x71db10) ?
        static_cast<const float*>(method<PtrMethod>(actor, 0x68)(actor)) : nullptr;
}

static bool eyeKnown(u32 now, void* world) {
    return eye.valid && eye.epoch == owner.epoch && eye.terrain == world && fresh(now, eye.since);
}

static void* breathLivingArmor(void* actor) {
    void* armor = field<void*>(actor, 0x3c);
    return armor && field<void*>(armor, 0) == engine<void*>(0x90b570) &&
        field<void*>(armor, 0xc) == actor && field<float>(armor, 0x10) > 0.f ? armor : nullptr;
}

static bool currentBreathEye(u32 now, void* world) {
    return world && world == scene.terrain && scene.session && !scene.dry &&
        sameOwner(owner, scene.viewOwner) && eyeKnown(now, world);
}

static bool submergedForBreath(u32 now, void* world) {
    if (!diveActive || !currentBreathEye(now, world)) return false;
    const float depth = eye.height - eye.y;
    const bool started = breath.phase == SwimBreathPolicy::Diving && breath.session == scene.session;
    return started ? depth > 0.f : depth >= SwimBreathPolicy::EntryDepthMetres;
}

static bool sameWater(const VerticalTransition& move, void* world, float height, u32 now) {
    return world == move.terrain && abs(height - move.height) <= .01f && fresh(now, move.at);
}
} // namespace SwimRuntime

static bool SwimPresentationInput(void* actor, SwimPresentationState& state) {
    using namespace SwimRuntime;
    state = {};
    Lock lock;
    if (!lock.held || !stillOwned(actor) || !field<u8>(owner.response, 0xfb)) return false;
    const u32 now = clock_ms();
    if (!packet.buffer || !fresh(now, packet.since)) return false;
    auto* world = terrain();
    const bool submerged = eyeKnown(now, world) && eye.y < eye.height;
    const bool nearShore = world && water.terrain == world && water.epoch == owner.epoch &&
        fresh(now, water.since) && water.depth < stopDepth() + .1f &&
        PhysicsAccess::stableContact(owner.response);
    const int visualIntent = packet.intent > 0 && !diveActive ? 0 : packet.intent;
    state = {owner.epoch, diveEdge, visualIntent, submerged, nearShore};
    return true;
}

extern "C" void __cdecl SwimObserveWater(void* response, void* physics, const float* pivot, float height, float lowest) {
    using namespace SwimRuntime;
    Lock lock;
    if (!lock.held) return;
    const u32 thread = __readfsdword(0x24);
    if (owner.response != response || owner.physics != physics || owner.thread != thread) return;
    water = {};
    if (!stillOwned(owner.actor) || !pivot) {
        clearBreath();
        clearDive();
        return;
    }
    if (!field<u8>(response, 0xfb)) {
        noteSceneDry(clock_ms());
        clearDive();
        return;
    }
    auto* world = terrain();
    const float depth = field<float>(physics, 0x5c);
    if (!(depth > 0 && depth <= 1000.f && coordinate(pivot[1]) &&
          abs(height - lowest - depth) <= .03f) ||
        !observedHeight(world, pivot[0], pivot[2], height)) {
        clearBreath();
        clearDive();
        return;
    }
    const u32 now = clock_ms();
    water = {world, pivot[0], pivot[1], pivot[2], height, depth, lowest, now, owner.epoch, true};
    if (verticalTransition.boundary == StartDive) {
        // Native position/collision owns the last word. A rejected initial
        // down step must never turn a subsequent unheld packet into sinking.
        diveActive = sameWater(verticalTransition, world, height, now) &&
                     pivot[1] <= verticalTransition.bodyLimit;
        verticalTransition = {};
    } else if (verticalTransition.boundary == FindSurface &&
               !sameWater(verticalTransition, world, height, now)) {
        verticalTransition = {};
    }
}

extern "C" void __cdecl SwimObserveEye(void* inside, float height) {
    using namespace SwimRuntime;
    Lock lock;
    if (!lock.held || owner.inside != inside) return;
    if (!stillOwned(owner.actor)) {
        clearBreath();
        return;
    }
    if (!field<u8>(owner.response, 0xfb)) {
        noteSceneDry(clock_ms());
        eye = {};
        clearDive();
        return;
    }
    const float* body = bodyPosition(owner.actor);
    const float x = field<float>(inside, 0x2b0), y = field<float>(inside, 0x2b4), z = field<float>(inside, 0x2b8);
    auto* world = terrain();
    if (!body || !coordinate(body[1]) || !coordinate(y) || !observedHeight(world, x, z, height)) {
        eye = {};
        clearBreath();
        return;
    }
    const u32 now = clock_ms();
    if (breath.phase == SwimBreathPolicy::Diving && !eyeKnown(now, world)) clearBreath();
    eye = {world, x, y, z, height, body[1], now, owner.epoch, true};
    noteSceneEye(world, now);
    // Observe the current Inside eye before the native camera lift. Use the
    // matching body tile too: the view may look across a local water boundary.
    if (verticalTransition.boundary == FindSurface && y >= height + EyeMargin &&
        body[1] >= verticalTransition.bodyLimit &&
        sameWater(verticalTransition, world, water.height, now) &&
        water.terrain == world && water.epoch == owner.epoch && fresh(now, water.since) &&
        ((body[0] == water.x && body[2] == water.z) ||
          heightMatches(world, body[0], body[2], water.height))) clearDive();
}

extern "C" int __cdecl BF2OESwimSceneRead(bf2oe_swim_scene::Sample* output) {
    using namespace SwimRuntime;
    if (!output) return 0;
    const bool hasBreath = output->size == sizeof(*output);
    if (!hasBreath && output->size != bf2oe_swim_scene::BaseSampleSize) return 0;
    const u32 revision = ActionCoreFrame.revision;
    if (revision & 1u) return 0;

    Scene observed{};
    bf2oe_swim_scene::Sample sample{sizeof(sample), 0, 0, 0.f};
    {
        Lock lock;
        if (!lock.held || !enabled() || !scene.session) return 0;
        const u32 now = clock_ms();
        observed = scene;
        sample.session = scene.session;
        if (scene.dry) {
            if (now - scene.drySince > SceneDryTailMs) return 0;
            sample.eyeDepthMetres = -.02f;
        } else {
            if (!sameOwner(owner, scene.viewOwner) || !eyeKnown(now, scene.terrain)) return 0;
            sample.eyeDepthMetres = eye.height - eye.y;
            sample.diveActive = diveActive ? 1u : 0u;
            if (hasBreath && submergedForBreath(now, scene.terrain))
                sample.submergedMs = SwimBreathPolicy::depletionMs(field<float>(owner.actor, 0x344));
        }
    }
    // Recheck the live camera outside the motion lock. The renderer consumes
    // a copy and does not advance the physics or the native water queries.
    const auto& bound = observed.viewOwner;
    if (!insideStillCurrent(bound) || !stillOwned(bound) || field<void*>(bound.actor, 0x1f4) ||
        terrain() != observed.terrain) return 0;
    const bool nativeWet = field<u8>(bound.response, 0xfb) != 0;
    if (nativeWet == observed.dry || ActionCoreFrame.revision != revision) return 0;
    output->session = sample.session;
    output->diveActive = sample.diveActive;
    output->eyeDepthMetres = sample.eyeDepthMetres;
    output->inWater = nativeWet ? 1u : 0u;
    if (hasBreath)
        output->submergedMs = sample.submergedMs && breathLivingArmor(bound.actor) ? sample.submergedMs : 0;
    return 1;
}

// The stock Soldier environment-damage call uses two by-value vectors and no
// attributed source. Keep the submission on the authoritative Soldier tick.
struct SwimDrowningVector { float x, y, z; };
using SwimGiveDamage = bool (__thiscall*)(void*, void*, float, void*, void*, void*, int,
    void*, void*, SwimDrowningVector, SwimDrowningVector, int, bool, bool, bool);
extern "C" void __cdecl BF2OESwimDrowningVoice(void* actor, float beforeHp, float afterHp);

using SwimSprintUpdate = int (__thiscall*)(void*, bool, float, float);

static float DrySprintStaminaStep(void* sprint, void* actor, float dt) {
    const bool enabled = RuntimeConfig.magic == 0x32434642u &&
        RuntimeConfig.version == RuntimeConfigVersion && RuntimeConfig.infiniteSprintStamina == 1;
    const bool active = field<u8>(sprint, 0x16) != 0;
    if (!enabled || !active || field<void*>(actor, 0) != engine<void*>(0x8e80f8) ||
        field<void*>(actor, 0x1f4) || field<void*>(actor, 0x28) || (field<u32>(actor, 4) & 0x20u) ||
        !LocalInfantryAccess::hasLocalSimulation() || !LocalInfantryAccess::aliveAndControlled(actor))
        return dt;
    void* response = field<void*>(actor, 0x48);
    if (!response || field<void*>(response, 0) != engine<void*>(0x9179f8) ||
        field<void*>(response, 0x18) != actor)
        return dt;
    // Only SprintState receives the adjusted time step. Soldier physics and
    // the separate jump stamina write still use their original inputs.
    return SprintStaminaPolicy::updateStep(enabled, active, !PhysicsAccess::swim(actor, response),
        field<float>(sprint, 0x10), field<float>(sprint, 0), field<float>(sprint, 0xc), dt);
}

static int __cdecl SwimStaminaUpdate(void* sprint, void* actor, u32 flags, bool blocked, float factor, float dt) {
    using namespace SwimRuntime;
    using namespace SwimBreathPolicy;
    const auto update = [&](void* state,bool stop,float amount,float step) {
        if(MotionDiagnostic::scheduleActive && !(flags&4u) && actor==local_actor())
            return MotionDiagnostic::ScheduleSprint(state,actor,flags,stop,amount,dt,step);
        return engine<SwimSprintUpdate>(0x66e860)(state,stop,amount,step);
    };
    const auto updateDry = [&] { return update(sprint, blocked, factor, DrySprintStaminaStep(sprint, actor, dt)); };
    if (actor != swimObservedSoldier && actor != swimBreathSoldier)
        return updateDry();
    Lock lock;
    if (!lock.held) return update(sprint, blocked, factor, dt);
    const Owner& binding = actor == owner.actor ? owner : breathOwner;
    const auto now = clock_ms();
    auto* world = terrain();
    auto* logic = *engine<void**>(0x99ef80);
    const float stamina = field<float>(sprint, 0x10);
    if (binding.actor != actor || !world || !logic || !LocalInfantryAccess::hasLocalSimulation() ||
        field<u32>(logic, 0x34) != 1 || binding.thread != __readfsdword(0x24) || !stillOwned(binding) ||
        !insideStillCurrent(binding) || field<void*>(actor, 0x1f4) || !breathLivingArmor(actor) ||
        !validGauge(stamina)) {
        clearBreath();
        return updateDry();
    }
    const bool wet = field<u8>(binding.response, 0xfb) != 0;
    const bool diving = wet && actor == owner.actor && submergedForBreath(now, world);
    const bool emerged = !wet || (currentBreathEye(now, world) && eye.y >= eye.height);
    const bool recovering = sameOwner(binding, breathOwner) && world == breathTerrain &&
        (emerged || (breath.phase == Recovering && currentBreathEye(now, world) &&
                     eye.height - eye.y < EntryDepthMetres));
    if (!diving && !recovering) {
        clearBreath();
        return updateDry();
    }
    auto* gauge = reinterpret_cast<float*>(static_cast<u8*>(sprint) + 0x10);
    // A render-only native update may still touch its stamina field.
    if (flags & 4u) {
        const int result = update(sprint, blocked, factor, 0.f);
        *gauge = stamina;
        return result;
    }
    if (!validStep(dt)) {
        clearBreath();
        return update(sprint, blocked, factor, dt);
    }
    if (diving) {
        breathOwner = binding;
        breathTerrain = world;
        swimBreathSoldier = actor;
        const u32 configured = RuntimeConfig.swimStaminaDurationSeconds;
        const u32 duration = configured >= 1 && configured <= 120 ? configured : 15;
        const float level = drain(breath, scene.session, stamina, dt, duration);
        *gauge = level;
        const bool belowStart = !field<u8>(sprint, 0x16) && level < field<float>(sprint, 8);
        const int result = update(sprint, blocked || level == 0.f || belowStart, factor, 0.f);
        // Some mods have a zero native recovery constant: even dt=0 writes 1.
        *gauge = level;
        return result;
    }
    const bool wasSprinting = field<u8>(sprint, 0x16) != 0;
    const int result = updateDry();
    if (wasSprinting || field<u8>(sprint, 0x16)) clearBreath();
    else {
        *gauge = recover(breath, stamina, dt);
        if (*gauge == 1.f) clearBreath();
    }
    return result;
}

static void __cdecl SwimDrowningTick(void* actor) {
    using namespace SwimRuntime;
    void* logic;
    void* armor;
    float beforeHp;
    u32 actorId;
    SwimDrowningVector position;
    {
        Lock lock;
        if (!lock.held || actor != owner.actor || owner.thread != __readfsdword(0x24) ||
            !breath.hitPending || breath.phase != SwimBreathPolicy::Diving) return;
        breath.hitPending = false;
        const u32 now = clock_ms();
        // A stale camera sample can retire the breath effect. It cannot reset
        // the minimum interval between authoritative hits on this soldier life.
        if (lastDrowning.actor == actor && lastDrowning.id == owner.id &&
            lastDrowning.epoch == owner.epoch && now - lastDrowning.at < SwimBreathPolicy::DamageIntervalMs) return;
        logic = *engine<void**>(0x99ef80);
        armor = breathLivingArmor(actor);
        if (!logic || !LocalInfantryAccess::hasLocalSimulation() ||
            field<u32>(logic, 0x34) != 1 || method<SwimGiveDamage>(logic, 0xe4) != engine<SwimGiveDamage>(0x4e0b20) ||
            !stillOwned(actor) || !insideStillCurrent(owner) || field<void*>(actor, 0x1f4) ||
            !field<u8>(owner.response, 0xfb) || !submergedForBreath(now, terrain()) || !armor) return;
        const float* body = bodyPosition(actor);
        if (!body || !coordinate(body[0]) || !coordinate(body[1]) || !coordinate(body[2])) return;
        position = {body[0], body[1], body[2]};
        actorId = owner.id;
        beforeHp = field<float>(armor, 0x10);
        lastDrowning = {actor, actorId, owner.epoch, now};
    }
    // Damage can enter death/health callbacks, so release the swim lock first.
    engine<SwimGiveDamage>(0x4e0b20)(logic, actor, SwimBreathPolicy::DrowningDamage, nullptr, nullptr, nullptr, -1,
        nullptr, nullptr, position, {0.f, 1.f, 0.f}, 78, false, true, false);
    if (LocalInfantryAccess::aliveAndControlled(actor) && field<u32>(actor, 0x10) == actorId &&
        breathLivingArmor(actor) == armor) {
        const float afterHp = field<float>(armor, 0x10);
        if (afterHp < beforeHp) BF2OESwimDrowningVoice(actor, beforeHp, afterHp);
    }
}

extern "C" void __cdecl SwimIntegrate(void* physics, void* nativeStack) {
    using namespace SwimRuntime;
    Lock lock;
    if (!lock.held || owner.physics != physics || !water.pending) return;
    water.pending = false; // At most one native integration consumes this response.
    const u32 now = clock_ms();
    if (owner.thread != __readfsdword(0x24)) return;
    if (!stillOwned(owner.actor) || !field<u8>(owner.response, 0xfb) || !fresh(now, packet.since) ||
        !fresh(now, water.since) || water.epoch != owner.epoch || VaultOwnsJump(owner.actor)) {
        clearDive();
        return;
    }
    if (!packet.hasDirections || (!diveActive && packet.intent >= 0)) return;
    if (!insideStillCurrent(owner)) {
        clearDive();
        return;
    }
    auto* world = terrain();
    const float* position = bodyPosition(owner.actor);
    const float dt = field<float>(nativeStack, 0x44);
    if (!world || world != water.terrain || !position || !(dt > 0 && dt <= .060f) ||
        !coordinate(position[1]) || !(abs(water.y - position[1]) <= .30f)) {
        clearDive();
        return;
    }
    const float x = position[0] + (field<float>(nativeStack, 0x10) + field<float>(physics, 0x20)) * .5f * dt;
    const float z = position[2] + (field<float>(nativeStack, 0x18) + field<float>(physics, 0x28)) * .5f * dt;
    if ((x != water.x || z != water.z) && !heightMatches(world, x, z, water.height)) {
        clearDive();
        return;
    }
    bool viewKnown = eyeKnown(now, world);
    if (viewKnown && (x != water.x || z != water.z))
        viewKnown = heightMatches(world, eye.x + x - water.x, eye.z + z - water.z, eye.height);
    float previousY = field<float>(nativeStack, 0x14), nextY = field<float>(physics, 0x24);
    const float depth = water.depth + water.y - position[1];
    const float stop = stopDepth();
    const float breathableDepth = viewKnown ?
        water.height - eye.height + water.y - water.lowest + eye.y - eye.actorY - EyeMargin : 0.f;
    const bool supported = PhysicsAccess::stableContact(owner.response);
    if ((!diveActive && supported) ||
         !step(previousY, nextY, dt, depth, stop, packet.intent, supported, viewKnown, breathableDepth)) return;
    const float delta = (previousY + nextY) * .5f * dt;
    if (!diveActive && delta < -.0005f)
        verticalTransition = {StartDive, world, water.height, position[1] - .0005f, now};
    else if (diveActive && packet.intent > 0) {
        if (delta > .0005f)
            verticalTransition = {FindSurface, world, water.height, position[1] + .0005f, now};
        else if (depth <= stop + FloatMargin + .001f && delta >= 0.f)
            verticalTransition = {FindSurface, world, water.height, position[1] - .0005f, now};
    }
    *(float*)((u8*)nativeStack+0x14) = previousY;
    *(float*)((u8*)physics+0x24) = nextY;
}

// B420 6EDFE8: the full response has finished its native depth and swim
// writes. EBX is the same pivot that supplied X/Z to the water query.
extern "C" __declspec(naked) void SwimObserveWaterHook() {
    __asm {
        pushfd
        cmp edi,dword ptr [swimObservedResponse]
        jne native_code
        pushad
        mov esi,esp
        sub esp,528
        and esp,-16
        fxsave [esp]
        fninit
        push 01f80h
        ldmxcsr [esp]
        add esp,4
        push dword ptr [ebp-30h]
        push dword ptr [ebp-18h]
        push ebx
        push dword ptr [ebp-0ch]
        push edi
        call SwimObserveWater
        add esp,20
        fxrstor [esp]
        mov esp,esi
        popad
    native_code:
        popfd
        mov cl,[ebp-5]
        mov edx,[ebp-78h]
        ret
    }
}

// B420 5AB973: shared land sprint and swim breath entry on the Soldier call.
// ECX is Soldier+334, ESI is the Soldier, and the three arguments are stacked.
extern "C" __declspec(naked) void SwimStaminaHook() {
    __asm {
        mov eax,[esp+4]
        mov edx,[esp+8]
        push dword ptr [esp+0ch]
        push edx
        push eax
        push dword ptr [ebp+0ch]
        push esi
        push ecx
        call SwimStaminaUpdate
        add esp,24
        ret 0ch
    }
}

// B420 5ABBE3: join after the existing Soldier environment damage check.
// The visual-only update mode (bit 2) has no authority to advance breath.
extern "C" __declspec(naked) void SwimDrowningHook() {
    __asm {
        pushfd
        cmp esi,dword ptr [swimObservedSoldier]
        jne native_code
        test byte ptr [ebp+0ch],4
        jne native_code
        pushad
        mov edi,esp
        sub esp,528
        and esp,-16
        fxsave [esp]
        fninit
        push 01f80h
        ldmxcsr [esp]
        add esp,4
        push esi
        call SwimDrowningTick
        add esp,4
        fxrstor [esp]
        mov esp,edi
        popad
    native_code:
        popfd
        mov byte ptr [ebp-2],0
        mov byte ptr [ebp-1],0
        ret
    }
}

// B420 5A2A19: ST0 holds the native water query result, with the original
// precision retained for the native camera anti-flicker lift.
extern "C" __declspec(naked) void SwimObserveEyeHook() {
    __asm {
        pushfd
        cmp esi,dword ptr [swimObservedEye]
        jne native_code
        pushad
        mov edi,esp
        sub esp,528
        and esp,-16
        fxsave [esp]
        fst dword ptr [esp+200h]
        fninit
        push 01f80h
        ldmxcsr [esp]
        add esp,4
        push dword ptr [esp+200h]
        push esi
        call SwimObserveEye
        add esp,8
        fxrstor [esp]
        mov esp,edi
        popad
    native_code:
        popfd
        fld dword ptr [esi+2b4h]
        ret
    }
}

// B420 6EAD5C: x87 is empty. ESI is the Soldier physics node and
// the pre-hook ESP holds the native integrator locals. Replay the X terms.
extern "C" __declspec(naked) void SwimIntegrateHook() {
    __asm {
        pushfd
        cmp esi,dword ptr [swimObservedPhysics]
        jne native_code
        pushad
        mov ebp,esp
        lea eax,[ebp+40]
        sub esp,528
        and esp,-16
        fxsave [esp]
        fninit
        push 01f80h
        ldmxcsr [esp]
        add esp,4
        push eax
        push esi
        call SwimIntegrate
        add esp,8
        fxrstor [esp]
        mov esp,ebp
        popad
    native_code:
        popfd
        fld dword ptr [esp+14h]
        fadd dword ptr [esi+20h]
        ret
    }
}
