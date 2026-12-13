// Host-only boundary fixture. The three owner implementations below are real
// production headers, never copied/reimplemented. This is not an engine ABI.
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <type_traits>

using u32 = std::uint32_t;
#define __cdecl
#define __thiscall
#define CHECK(condition) do { if (!(condition)) throw std::runtime_error( \
    std::string(__func__) + ":" + std::to_string(__LINE__) + ": " #condition); } while (false)

namespace boundary {
struct Proxy { u32 refs = 0; void* object = nullptr; bool freed = false; };
static_assert(offsetof(Proxy, refs) == 0, "production release decrements first u32 directly");
struct Object {
    u32 id = 0;
    Proxy* proxy = nullptr;
    void* component = nullptr;
    bool supported = true;
};
struct Component { void* type = nullptr; void* context = nullptr; };
enum class GetResult { Canonical, Null, ForeignCell, WrongBacklink };
struct World {
    Object objects[4];
    Proxy proxies[32];
    Component components[3];
    int contexts[3] = {};
    int componentTag = 0;
    int wrongTag = 0;
    unsigned used = 0, gets = 0, frees = 0, componentReads = 0;
    GetResult result = GetResult::Canonical;
    Object* changeWhenGetting = nullptr;
    Object* changeIdOf = nullptr;
    World() {
        for (unsigned i = 0; i < 4; ++i) {
            objects[i].id = 100 + i;
            // One independently held fixture reference, NOT a claim about
            // whether the real engine itself owns a canonical reference.
            objects[i].proxy = makeProxy(&objects[i], 1);
        }
        for (unsigned i = 0; i < 3; ++i) {
            components[i].type = &componentTag;
            components[i].context = &contexts[i];
        }
        objects[1].component = &components[0];
    }
    Proxy* makeProxy(void* object, u32 refs) {
        CHECK(used < 32);
        Proxy* p = &proxies[used++];
        p->refs = refs;
        p->object = object;
        return p;
    }
    Object* asObject(void* p) {
        for (auto& object : objects) if (p == &object) return &object;
        throw std::runtime_error("field/method used an unknown object address");
    }
    Proxy* asProxy(void* p) {
        for (unsigned i = 0; i < used; ++i) if (p == &proxies[i]) {
            CHECK(!proxies[i].freed);
            return &proxies[i];
        }
        throw std::runtime_error("field/free used an unknown proxy address");
    }
};
static World* world = nullptr;
static void get(void* address, void** output) {
    World& w = *world;
    Object* object = w.asObject(address);
    ++w.gets;
    if (w.result == GetResult::Null) { *output = nullptr; return; }
    if (w.result == GetResult::ForeignCell) {
        *output = w.makeProxy(object, 1); // returned retained cell is not canonical
    } else {
        if (!object->proxy) object->proxy = w.makeProxy(object, 0);
        CHECK(!object->proxy->freed);
        ++object->proxy->refs;
        *output = object->proxy;
        if (w.result == GetResult::WrongBacklink) object->proxy->object = nullptr;
    }
    if (object == w.changeWhenGetting && w.changeIdOf) ++w.changeIdOf->id;
}
static void freeProxy(void* address) {
    Proxy* p = world->asProxy(address);
    CHECK(p->refs == 0);
    p->freed = true; // keep storage for deterministic double-free diagnostics
    ++world->frees;
}
static void unsupported() {}
static std::uintptr_t symbol(u32 address) {
    if (address == 0x720890) return reinterpret_cast<std::uintptr_t>(&get);
    if (address == 0x402d10) return reinterpret_cast<std::uintptr_t>(&freeProxy);
    if (address == 0x8f6ca0) return reinterpret_cast<std::uintptr_t>(&world->componentTag);
    throw std::runtime_error("unexpected engine address");
}
} // namespace boundary

// Typed logical offsets avoid pretending a 64-bit host pointer fits a 32-bit
// engine field. Unknown addresses, offset/type pairs and freed proxy reads fail.
// Like runtime.cpp, field returns BY VALUE, not a writable reference.
template<class T> static T field(void*, int);
template<> void* field<void*>(void* address, int offset) {
    auto& w = *boundary::world;
    for (auto& object : w.objects) if (address == &object) {
        if (offset == 0x7c) return object.proxy;
        if (offset == 0x1a4) { ++w.componentReads; return object.component; }
        throw std::runtime_error("unexpected object pointer offset");
    }
    for (unsigned i = 0; i < w.used; ++i) if (address == &w.proxies[i]) {
        auto* p = w.asProxy(address);
        CHECK(offset == 4);
        return p->object;
    }
    for (auto& component : w.components) if (address == &component) {
        ++w.componentReads;
        if (offset == 0) return component.type;
        if (offset == 4) return component.context;
        throw std::runtime_error("unexpected component pointer offset");
    }
    throw std::runtime_error("field<void*> used null/unknown address");
}
template<> u32 field<u32>(void* address, int offset) {
    auto& w = *boundary::world;
    for (auto& object : w.objects) if (address == &object) {
        CHECK(offset == 0x10);
        return object.id;
    }
    auto* p = w.asProxy(address);
    CHECK(offset == 0);
    return p->refs;
}
template<class T> static T engine(u32 address) {
    return reinterpret_cast<T>(boundary::symbol(address));
}
template<class T> static T method(void* address, int offset) {
    CHECK(offset == 0x18);
    auto* object = boundary::world->asObject(address);
    return reinterpret_cast<T>(object->supported ?
        reinterpret_cast<std::uintptr_t>(&boundary::get) :
        reinterpret_cast<std::uintptr_t>(&boundary::unsupported));
}
static_assert(!std::is_reference<decltype(field<u32>(nullptr, 0))>::value,
              "production accessor contract is by-value");

#include "../work/native/action_core/NativeIdentityCell.h"
#include "../work/native/action_core/ActionBareOwner.h"
#include "../work/native/action_core/ActionOwnerSession.h"

namespace cases {
using boundary::World;
using boundary::GetResult;
static void empty(const NativeIdentityCell& cell) {
    CHECK(!cell.object && !cell.proxy && !cell.id);
}
static void empty(const ActionBareOwner& owner) { empty(owner.actor); empty(owner.weapon); }
static void empty(const ActionOwnerSession& owner) {
    empty(owner.actor); empty(owner.weapon); CHECK(!owner.component && !owner.context);
}
static void balanced(const World& w) {
    for (unsigned i = 0; i < 4; ++i) CHECK(w.proxies[i].refs == 1);
}
struct Pair {
    ActionBareOwner bare = {};
    ActionOwnerSession session = {};
    void capture(World& w) {
        CHECK(ActionBareCapture(bare, &w.objects[0], &w.objects[1]));
        CHECK(ActionOwnerCapture(session, &w.objects[0], &w.objects[1]));
    }
    void live(World& w, bool expectedBare, bool expectedSession) {
        CHECK(ActionBareLive(bare, &w.objects[0], &w.objects[1]) == expectedBare);
        CHECK(ActionOwnerLive(session, &w.objects[0], &w.objects[1]) == expectedSession);
    }
    void clear() { ActionBareClear(bare); ActionOwnerClear(session); empty(bare); empty(session); }
};

static void stable_identity(World& w) {
    NativeIdentityCell cell = {};
    auto& actor = w.objects[0];
    CHECK(NativeIdentityCapture(cell, &actor));
    CHECK(cell.object == &actor && cell.proxy == actor.proxy && cell.id == actor.id);
    CHECK(actor.proxy->refs == 2 && w.gets == 1);
    for (int frame = 0; frame < 32; ++frame) CHECK(NativeIdentityLive(cell, &actor));
    CHECK(actor.proxy->refs == 2 && w.gets == 1); // Live never silently rebinds
    NativeIdentityClear(cell); empty(cell); balanced(w);
    NativeIdentityClear(cell); empty(cell); CHECK(w.frees == 0); balanced(w);
}
static void first_canonical_cell(World& w) {
    auto& actor = w.objects[0];
    actor.proxy = nullptr;
    NativeIdentityCell cell = {};
    CHECK(NativeIdentityCapture(cell, &actor));
    auto* created = actor.proxy;
    CHECK(created && created == cell.proxy && created->refs == 1);
    CHECK(NativeIdentityLive(cell, &actor));
    NativeIdentityClear(cell); empty(cell);
    CHECK(created->refs == 0 && created->freed && w.frees == 1);
    NativeIdentityClear(cell); CHECK(w.frees == 1);
    // No further object read: fixture does not assume how engine Free repairs
    // an object's weak canonical pointer after releasing the last reference.
}
static void recapture_releases_previous(World& w) {
    NativeIdentityCell cell = {};
    CHECK(NativeIdentityCapture(cell, &w.objects[0]));
    CHECK(NativeIdentityCapture(cell, &w.objects[2]));
    CHECK(w.proxies[0].refs == 1 && w.proxies[2].refs == 2);
    CHECK(!NativeIdentityLive(cell, &w.objects[0]));
    CHECK(NativeIdentityLive(cell, &w.objects[2]));
    CHECK(!NativeIdentityCapture(cell, nullptr)); empty(cell); balanced(w);
    CHECK(NativeIdentityCapture(cell, &w.objects[0]));
    w.objects[2].supported = false;
    CHECK(!NativeIdentityCapture(cell, &w.objects[2])); empty(cell); balanced(w);
    CHECK(w.gets == 3);
}
static void invalid_existing_proxy(World& w) {
    NativeIdentityCell cell = {};
    auto* proxy = w.objects[0].proxy;
    for (u32 refs : {0u, 0x7fffffffu, 0xffffffffu}) {
        proxy->refs = refs;
        CHECK(!NativeIdentityCapture(cell, &w.objects[0])); empty(cell);
        CHECK(proxy->refs == refs && w.gets == 0 && w.frees == 0);
    }
    proxy->refs = 1;
    for (void* object : {static_cast<void*>(nullptr), static_cast<void*>(&w.objects[2])}) {
        proxy->object = object;
        CHECK(!NativeIdentityCapture(cell, &w.objects[0])); empty(cell);
        CHECK(w.gets == 0 && proxy->refs == 1);
    }
    proxy->object = &w.objects[0]; balanced(w);
}
static void invalid_get_results(World& w) {
    NativeIdentityCell cell = {};
    w.result = GetResult::Null;
    CHECK(!NativeIdentityCapture(cell, &w.objects[0])); empty(cell); balanced(w);
    w.result = GetResult::ForeignCell;
    CHECK(!NativeIdentityCapture(cell, &w.objects[0])); empty(cell); balanced(w);
    CHECK(w.proxies[4].freed && w.proxies[4].refs == 0 && w.frees == 1);
    w.result = GetResult::WrongBacklink;
    CHECK(!NativeIdentityCapture(cell, &w.objects[0])); empty(cell); balanced(w);
    CHECK(w.frees == 1 && w.gets == 3);
}
static void live_identity_guards(World& w) {
    NativeIdentityCell cell = {};
    CHECK(!NativeIdentityLive(cell, nullptr));
    CHECK(!NativeIdentityLive(cell, &w.objects[0]));
    CHECK(NativeIdentityCapture(cell, &w.objects[0]));
    CHECK(!NativeIdentityLive(cell, nullptr));
    CHECK(!NativeIdentityLive(cell, &w.objects[2]));
    auto* proxy = w.objects[0].proxy;
    proxy->object = nullptr;
    CHECK(!NativeIdentityLive(cell, &w.objects[0]));
    proxy->object = &w.objects[2];
    CHECK(!NativeIdentityLive(cell, &w.objects[0]));
    proxy->object = &w.objects[0];
    w.objects[0].proxy = nullptr;
    CHECK(!NativeIdentityLive(cell, &w.objects[0]));
    w.objects[0].proxy = w.makeProxy(&w.objects[0], 1);
    CHECK(!NativeIdentityLive(cell, &w.objects[0]));
    w.objects[0].proxy = proxy;
    CHECK(NativeIdentityLive(cell, &w.objects[0]));
    NativeIdentityClear(cell); balanced(w);
}
static void shared_retained_cells(World& w) {
    Pair p; p.capture(w); p.live(w, true, true);
    CHECK(p.bare.actor.proxy == p.session.actor.proxy);
    CHECK(p.bare.weapon.proxy == p.session.weapon.proxy);
    CHECK(w.proxies[0].refs == 3 && w.proxies[1].refs == 3);
    ActionBareClear(p.bare); empty(p.bare);
    CHECK(w.proxies[0].refs == 2 && w.proxies[1].refs == 2);
    CHECK(ActionOwnerLive(p.session, &w.objects[0], &w.objects[1]));
    p.clear(); balanced(w); p.clear(); balanced(w); CHECK(w.frees == 0);
}
static void same_address_id_replacement(World& w) {
    for (unsigned changed : {0u, 1u}) {
        Pair p; p.capture(w);
        auto* oldProxy = w.objects[changed].proxy;
        const u32 oldId = w.objects[changed].id;
        ++w.objects[changed].id;
        CHECK(w.objects[changed].proxy == oldProxy);
        p.live(w, false, false);
        CHECK((changed ? p.bare.weapon.id : p.bare.actor.id) == oldId);
        CHECK((changed ? p.session.weapon.id : p.session.actor.id) == oldId);
        p.clear(); balanced(w);
        p.capture(w); p.live(w, true, true); p.clear(); balanced(w);
    }
}
static void actor_or_weapon_switch(World& w) {
    Pair p; p.capture(w);
    for (unsigned changed : {0u, 1u}) {
        void* actor = &w.objects[changed == 0 ? 2 : 0];
        void* weapon = &w.objects[changed == 1 ? 3 : 1];
        // Equal IDs cannot make a different address the captured owner.
        w.objects[changed == 0 ? 2 : 3].id = w.objects[changed].id;
        CHECK(!ActionBareLive(p.bare, actor, weapon));
        CHECK(!ActionOwnerLive(p.session, actor, weapon));
    }
    p.live(w, true, true);
    CHECK(ActionBareCapture(p.bare, &w.objects[2], &w.objects[3]));
    CHECK(ActionOwnerCapture(p.session, &w.objects[2], &w.objects[3]));
    p.live(w, false, false);
    CHECK(ActionBareLive(p.bare, &w.objects[2], &w.objects[3]));
    CHECK(ActionOwnerLive(p.session, &w.objects[2], &w.objects[3]));
    CHECK(w.proxies[0].refs == 1 && w.proxies[1].refs == 1);
    p.clear(); balanced(w);
}
static void bare_precedes_component_binding(World& w) {
    ActionBareOwner owner = {};
    w.objects[1].component = nullptr;
    CHECK(ActionBareCapture(owner, &w.objects[0], &w.objects[1]));
    CHECK(ActionBareLive(owner, &w.objects[0], &w.objects[1]));
    w.objects[1].component = &w.components[0];
    CHECK(ActionBareLive(owner, &w.objects[0], &w.objects[1]));
    w.components[0].context = &w.contexts[1];
    w.components[0].type = &w.wrongTag;
    CHECK(ActionBareLive(owner, &w.objects[0], &w.objects[1]));
    w.objects[1].component = &w.components[1];
    CHECK(ActionBareLive(owner, &w.objects[0], &w.objects[1]));
    CHECK(w.componentReads == 0);
    ActionBareClear(owner); empty(owner); balanced(w);
}
static void session_without_component(World& w) {
    Pair p;
    w.objects[1].component = nullptr;
    p.capture(w); p.live(w, true, true);
    CHECK(!p.session.component && !p.session.context);
    w.objects[1].component = &w.components[0];
    p.live(w, true, false); // binding later cannot inherit a session snapshot
    CHECK(ActionOwnerCapture(p.session, &w.objects[0], &w.objects[1]));
    p.live(w, true, true);
    p.clear(); balanced(w);
}
static void session_context_replacement(World& w) {
    Pair p; p.capture(w);
    void* oldContext = p.session.context;
    w.components[0].context = &w.contexts[1];
    p.live(w, true, false); CHECK(p.session.context == oldContext);
    w.components[0].context = nullptr;
    p.live(w, true, false);
    w.components[0].context = oldContext;
    p.live(w, true, true); // Live is a predicate, not a permanent invalidation latch
    p.clear(); balanced(w);
    w.components[0].context = nullptr;
    p.capture(w); p.live(w, true, true); // null context is not itself forbidden
    w.components[0].context = oldContext;
    p.live(w, true, false); p.clear(); balanced(w);
}
static void session_component_replacement(World& w) {
    Pair p; p.capture(w);
    w.components[1].context = p.session.context;
    w.objects[1].component = &w.components[1];
    p.live(w, true, false); // same context does not excuse a different component
    CHECK(p.session.component == &w.components[0]);
    w.objects[1].component = nullptr;
    p.live(w, true, false);
    w.objects[1].component = &w.components[0];
    p.live(w, true, true); p.clear(); balanced(w);
}
static void invalid_component_class(World& w) {
    Pair p; p.capture(w);
    w.components[0].type = &w.wrongTag;
    p.live(w, true, false);
    CHECK(!ActionOwnerCapture(p.session, &w.objects[0], &w.objects[1]));
    empty(p.session);
    CHECK(w.proxies[0].refs == 2 && w.proxies[1].refs == 2);
    CHECK(ActionBareCapture(p.bare, &w.objects[0], &w.objects[1]));
    CHECK(ActionBareLive(p.bare, &w.objects[0], &w.objects[1]));
    p.clear(); balanced(w);
}
static void null_owner_members(World& w) {
    for (unsigned absent : {0u, 1u}) {
        Pair p; p.capture(w);
        void* actor = absent == 0 ? nullptr : &w.objects[0];
        void* weapon = absent == 1 ? nullptr : &w.objects[1];
        CHECK(!ActionBareLive(p.bare, actor, weapon));
        CHECK(!ActionOwnerLive(p.session, actor, weapon));
        CHECK(!ActionBareCapture(p.bare, actor, weapon)); empty(p.bare);
        CHECK(!ActionOwnerCapture(p.session, actor, weapon)); empty(p.session);
        balanced(w); p.clear(); balanced(w);
    }
}
static void invalid_owner_member_rolls_back(World& w) {
    for (unsigned invalid : {0u, 1u}) {
        Pair p; p.capture(w);
        w.objects[invalid].supported = false;
        CHECK(!ActionBareCapture(p.bare, &w.objects[0], &w.objects[1])); empty(p.bare);
        CHECK(!ActionOwnerCapture(p.session, &w.objects[0], &w.objects[1])); empty(p.session);
        balanced(w);
        w.objects[invalid].supported = true;
        w.objects[invalid].proxy->object = nullptr;
        CHECK(!ActionBareCapture(p.bare, &w.objects[0], &w.objects[1])); empty(p.bare);
        CHECK(!ActionOwnerCapture(p.session, &w.objects[0], &w.objects[1])); empty(p.session);
        balanced(w);
        w.objects[invalid].proxy->object = &w.objects[invalid];
    }
}
static void lost_proxy_invalidates_both_owners(World& w) {
    for (unsigned invalid : {0u, 1u}) {
        Pair p; p.capture(w);
        auto* oldProxy = w.objects[invalid].proxy;
        oldProxy->object = nullptr;
        p.live(w, false, false);
        oldProxy->object = &w.objects[invalid];
        w.objects[invalid].proxy = nullptr;
        p.live(w, false, false);
        w.objects[invalid].proxy = w.makeProxy(&w.objects[invalid], 1);
        p.live(w, false, false);
        p.clear(); balanced(w); // releases retained old cells, never new cells
        CHECK(w.objects[invalid].proxy->refs == 1);
        w.objects[invalid].proxy = oldProxy;
    }
}
static void aliased_owner_members(World& w) {
    ActionBareOwner bare = {};
    ActionOwnerSession session = {};
    CHECK(ActionBareCapture(bare, &w.objects[0], &w.objects[0]));
    CHECK(ActionOwnerCapture(session, &w.objects[0], &w.objects[0]));
    CHECK(w.proxies[0].refs == 5);
    CHECK(ActionBareLive(bare, &w.objects[0], &w.objects[0]));
    CHECK(ActionOwnerLive(session, &w.objects[0], &w.objects[0]));
    ActionBareClear(bare); ActionOwnerClear(session); balanced(w);
}
static void capture_reentry_contract_difference(World& w) {
    ActionBareOwner bare = {};
    ActionOwnerSession session = {};
    w.changeWhenGetting = &w.objects[1];
    w.changeIdOf = &w.objects[0];
    // BareCapture captures each cell, but admission still needs BareLive.
    // SessionCapture additionally validates the whole pair before returning.
    CHECK(ActionBareCapture(bare, &w.objects[0], &w.objects[1]));
    CHECK(!ActionBareLive(bare, &w.objects[0], &w.objects[1]));
    ActionBareClear(bare); empty(bare); balanced(w);
    CHECK(!ActionOwnerCapture(session, &w.objects[0], &w.objects[1]));
    empty(session); balanced(w);
}
} // namespace cases

struct Case { const char* name; void (*run)(boundary::World&); };
#define OWNER_CASE(name) {#name, &cases::name}
static const Case allCases[] = {
    OWNER_CASE(stable_identity), OWNER_CASE(first_canonical_cell),
    OWNER_CASE(recapture_releases_previous), OWNER_CASE(invalid_existing_proxy),
    OWNER_CASE(invalid_get_results), OWNER_CASE(live_identity_guards),
    OWNER_CASE(shared_retained_cells), OWNER_CASE(same_address_id_replacement),
    OWNER_CASE(actor_or_weapon_switch), OWNER_CASE(bare_precedes_component_binding),
    OWNER_CASE(session_without_component), OWNER_CASE(session_context_replacement),
    OWNER_CASE(session_component_replacement), OWNER_CASE(invalid_component_class),
    OWNER_CASE(null_owner_members), OWNER_CASE(invalid_owner_member_rolls_back),
    OWNER_CASE(lost_proxy_invalidates_both_owners), OWNER_CASE(aliased_owner_members),
    OWNER_CASE(capture_reentry_contract_difference)
};
static std::string lastError;
extern "C" int owner_lifecycle_case_count() { return sizeof(allCases) / sizeof(allCases[0]); }
extern "C" const char* owner_lifecycle_case_name(int index) {
    return index >= 0 && index < owner_lifecycle_case_count() ? allCases[index].name : nullptr;
}
extern "C" const char* owner_lifecycle_error() { return lastError.c_str(); }
extern "C" int owner_lifecycle_run(int index) {
    lastError.clear();
    try {
        CHECK(index >= 0 && index < owner_lifecycle_case_count());
        boundary::World world;
        boundary::world = &world;
        allCases[index].run(world);
        boundary::world = nullptr;
        return 1;
    } catch (const std::exception& error) {
        lastError = error.what();
    } catch (...) {
        lastError = "unexpected non-standard C++ exception";
    }
    boundary::world = nullptr;
    return 0;
}
