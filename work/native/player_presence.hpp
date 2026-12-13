#pragma once

// B420 PCOWithPlayerPredicator consumes only getAllPlayers' non-empty result.
// Keep every live query/child traversal in its original order; avoid building
// that private temporary list. The shared native collector remains untouched.
namespace player_presence {
static __declspec(noinline) void collect(void* object,bool& found) {
    typedef void* (__thiscall* Query)(void*,u32);
    typedef void* (__thiscall* Pointer)(void*);
    typedef bool (__thiscall* Alive)(void*);
    const u32 selector=*engine<volatile u32*>(0x91c410);
    void* control=method<Query>(object,0x0c)(object,selector);
    if(control) {
        void* player=method<Pointer>(control,0x10)(control);
        if(player&&method<Alive>(player,0x68)(player))found=true;
    }
    void* child=method<Pointer>(object,0xec)(object);
    while(child) {
        collect(child,found);
        // A descendant query may change its sibling link. Read it afterwards,
        // as the original recursive collector does, even after a live hit.
        child=field<void*>(child,0x2c);
    }
}
}

// Native predicate ignores ECX (its this) and pops one candidate argument.
// __fastcall's two register arguments preserve that exact stack interface.
extern "C" bool __fastcall PlayerPresencePredicate(void*,void*,void* object) {
    bool found=false;
    player_presence::collect(object,found);
    return found;
}
