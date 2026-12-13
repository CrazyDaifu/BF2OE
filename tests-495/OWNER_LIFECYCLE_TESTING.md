# Owner lifecycle: actual production headers, portable boundary tests

Run from the candidate root:

```sh
python3 tests-495/test_owner_lifecycle.py
```

The 19 cases compile **the actual** `NativeIdentityCell.h`, `ActionBareOwner.h`
and `ActionOwnerSession.h`. No owner implementation is copied or stubbed. Only
`field`, `method` and the three engine addresses those headers use are doubles.
The offset/type adapter returns values, rejects unknown accesses and avoids
misrepresenting 64-bit host pointers as the engine's 32-bit memory layout. Proxy
reference counts remain real first-member `u32` storage, so the production raw
decrement/free path is exercised. Get/Free and fault timing are deterministic
fixture behavior, not an assertion that these doubles implement the engine.

Coverage: normal identity retention; first canonical cell creation; independent
retains and idempotent cleanup; recapture/partial-failure rollback; invalid
existing or returned proxies; same-address actor **and** weapon ID replacement;
actor/weapon pointer switching; lost backlinks/canonical cells; null members;
aliased members; component attachment/removal/replacement, wrong class and
context changes; a deterministic change during the second Get boundary.

The contracts are intentionally different:

- **Bare** retains only actor/weapon identities; equipment selection may precede
  component binding. Component/context changes do not invalidate it.
- **Session** also snapshots the exact component/context. Missing components or
  a null context are allowed at capture; subsequently attaching/changing them
  invalidates that snapshot. `Live` is a predicate, not an irreversible latch.
- Bare capture checks each individual cell but does not finally recheck the pair;
  Session capture does. The reentry case records this current behavior rather
  than silently strengthening Bare's contract.

Direct production consumers reviewed to choose these expectations include
`runtime.cpp` quick-attack and inspect tickets, `QuickEquipService.h`,
`NativeRootReloadPolicy.h` and `OwnedMotionBridge.h`. They add their own admission,
current-selection, context and mechanical-receipt rules. These tests do **not**
execute those entire consumers or claim their integration was verified.

Requirements: Python 3 and a Linux/macOS host C++ compiler (`CXX`, default `c++`).
The runner builds only a temporary `.so`/`.dylib` and calls it through ctypes;
it does not compile an EXE, Windows product, assembly hook or `runtime.cpp`.
Missing prerequisites fail explicitly. Temporary output is cleaned up. This is
not real-engine, x86 ABI, concurrency, process-memory-safety or in-game validation.
