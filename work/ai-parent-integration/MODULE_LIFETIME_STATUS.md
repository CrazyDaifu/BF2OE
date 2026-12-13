# Private004E code lifetime — implemented source, not live acceptance

## Actual bootstrap

The real `missing_texture_startup/ai_route.hpp::select_and_load` now pins only the exact Async004E image. While its ordinary engine LoadLibrary acquisition is still owned, and after file/hash/path/export/config/inventory validation, it calls dynamically resolved `GetModuleHandleExW(FROM_ADDRESS | PIN, module, &retained)`. The returned module must equal the verified module. Failure returns `RejectReason::ModulePin`; only the failed ordinary load reference is released, with no async fallback. V022 does not require this additional API and retains its prior init/deinit/load/free behavior.

The main image exports `BF2OEAiModuleLifetime`: aligned 16-byte AIL1 `{magic=0x314c4941, bytes=16, module=0, policy=0}`. After a successful target-process loader PIN, module is written and policy=1 is published using the x86 interlocked intrinsic. Repeated same-module acquisition reuses the pin; a different module is refused. `assemble.py` projects its actual linked RVA as `aiSettingsQuery.lifetimeRva/lifetimeBytes`. There is no remote thread, CRT allocation, extra DLL initialization, new loader import, sleep or service-ready assertion in this path.

This PIN is irrevocable until process exit. It is stronger than a releasable LoadLibrary reference and deliberately trades a small permanent image residency for avoiding a new target-side release RPC/retirement protocol. Original owner cleanup remains authoritative; code remains resident throughout cold BridgeControl and after owner retirement, including abort/fault paths. No path releases the PIN. A failed/aborted native initialization after pinning also leaves the image resident. Restart the process to replace the private image; hot switching/updating is unsupported.

## Engine-object lifetime is distinct

PIN prevents loader unload/address ABA, **not** `deinitDll` destroying engine objects. No init/deinit interception or wait is installed. Read-only disassembly of the exact004E asset shows `initDll` at RVA0x241d0 takes its argument from `[ebp+8]`, returns a Boolean in AL and uses plain `ret`; `deinitDll` at0x24630 uses plain `ret`, calls destructor-like virtual methods, then clears object entries. This supports the working signatures `bool __cdecl(void*)` and `void __cdecl()`, but no Windows ABI execution test occurred.

A proposed deinit wait on Control was rejected, **not implemented**: existing owner retirement refuses ADOPTED slots and can retain dispatch after10 seconds; blocking the engine thread might itself prevent consume/release. There is no timeout that force-frees, no universal map barrier, no fabricated lifecycle flag permanently blocking admission and no replacement receipt/epoch ABI. Whether existing same-call snapshot/current-word/GEN/consume/release gates fully reject late immutable worker results through deinit is a separate concrete owner audit and live-test obligation, not evidence supplied by this PIN.

## Verification

- `test_module_lifetime.cpp` compiles the actual new portable pin core against FakeAPI: null, API failure, success publication, repeated same module, module replacement and corrupt magic/size/policy (8 cases). It does not execute a Windows API.
- Source regression verifies Async-only gating, validation-before-pin-before-return order, failure rejection, dynamic API resolution and actual metadata/export wiring.
- All15 branch source/portable tests pass, including unchanged existing registry, UI, bridge/config/inventory checks.
- Windows compilation/link/import audit, concurrent loader tests, engine init/deinit, real owner/service and game tests are NOT run. Historical artifacts are not rebuilt outputs. The paired producer/consumer requires new same-build metadata and checks AIL1 as code-residency evidence only.
