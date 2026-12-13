# Source-only loaded AI settings seam

`native/ai_async_query.hpp` is included in the real runtime next to existing AI accessors and exported by `payload.def`. It reads **actual game-owned RuntimeConfig**. The 36-byte AIQ1/version1/size query contains config magic/version/size and raw parent/child/debug flags. Parent OFF does not erase child intent. Invalid magic/version/non-boolean fields fail closed. It is a startup-immutable configuration query, **not** a runtime-available or native adoption/retirement receipt. Normal and debug remain subject to identical owner GEN/current actual DWORD compare and consume/release gates.

The existing assembler symbol projection now emits `aiSettingsQuery` with query RVA and config RVA derived from final loaded image addresses, plus generated config version/size. Existing `config_offset` is a file offset and must never be used as a live RVA. No assembly/build was performed; copied older artifacts are not metadata for these sources.

## Explicit remaining resolver/binding work

The actual service macro contract accepts the provided `product_parent_adapter.hpp`; it always throws. This is deliberate: there is no packaged helper or trusted same-build discovery in this branch. Nothing claims readiness. The existing service fallback also continues to throw until explicitly linked.

A future host resolver should reuse the existing bounded module/diagnostic read conventions, not scan all process memory or hash BF2.exe for AI admission:

1. Bind process handle to requested PID and GetProcessTimes creation timestamp, check both before and after reads (PID reuse fails). Resolve the loaded product module, not merely selected disk path.
2. Obtain authenticated **same-build** query/config metadata through product packaging. Check RVAs plus lengths overflow-safely inside the currently loaded product image and readable mapped regions; refuse missing/stale metadata. Validate exact query code/identity or product build marker using existing diagnostic conventions. A file offset is never a live pointer.
3. Validate the supplied bridge module against the supported private004E identity and module bounds independently of the product table; leave root user AIDLL unowned. Read the actual loaded parameter table at its validated RVA (or use the in-process query through an authorized binding), requiring exact config magic/version/size and boolean flags. Require loaded parent **and** child before admission; retain raw debug as requested mode only. Disk settings or a caller's asserted boolean are not proof.
4. Recheck under service reservation/activation synchronization; mode changes drain/restart, not disable native validation. No hot writes are introduced here. If future parent/child hot changes are added, establish their synchronization before allowing them.
5. STOP, result harvesting, consume/release, recovery and guarded free remain callable with parent OFF or failed proof; admission guard is never cleanup authorization. Existing owner locks, PIN/state/executing/quiescence checks continue to govern retirement. Lifecycle/Kit-independent notification wiring remains separate and unimplemented.

Portable test compiles **the actual generated Config and actual query header**, not a replacement implementation; exercises all eight flag combinations, exact output sizing, invalid config/scalars, and unconditional adapter refusal. This does not test Windows loader discovery, WOW64/DEP/private004E admission, lifecycle races or sustained service.

Run after settings generation:

```
g++ -std=c++11 -Wall -Wextra work/ai-parent-integration/test_query.cpp -o /tmp/bf2oe-ai-query-test
/tmp/bf2oe-ai-query-test
```

`payload.def` retains the symbol in the separately linked payload so the existing assembler can project its address. The final product is raw appended code/data in BF2's image; this does **not** create a discoverable DLL export in the running game. No GetProcAddress/bootstrap fiction is provided. Runtime discovery and trusted packaging of the projected RVA remain deliberately unwired.

## Superseding source update

The deliberate all-admissions stub described above is now replaced by a real,
metadata-gated Windows consumer plus packaging producer and service Python
adapter. Missing rebuilt metadata still refuses. See **LIVE_BINDING_STATUS.md**
for current delivered files, actual verification and exact remaining bootstrap /
private-module lifetime/recovery boundaries. The historical limitations above
must not be read as evidence that a Windows product was built or qualified.
