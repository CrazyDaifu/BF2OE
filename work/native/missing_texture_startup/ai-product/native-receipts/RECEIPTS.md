# Native receipt implementation

Actual product adapters: `ai_native_receipts.hpp/.cpp`; main-image POD state,
resolved APIs only, no thread creation, pin, synthetic init, or success stub.

- `54CEE7` GetProcAddress caller: exact verified `initDll = base+241D0` becomes
  cdecl `unsigned char(void*)` wrapper; original executes once; callback receives
  its real AL result. Init failure remains false and retains bound generation.
- `80F4D0` 6-byte detour: cleanup authorization precedes object destruction at
  `80F4E3`. Original thiscall body executes through the installer's trampoline.
- `54CDC2` caller: exact `deinitDll = base+24630`, cdecl `void()`, original executes
  once after an idempotent cleanup check. It is not treated as an unload receipt.
- `54CDD2` and init-failure `54CF02`: guard, real native FreeLibrary, then
  GetModuleHandleExW(FROM_ADDRESS|UNCHANGED_REFCOUNT) must prove absence with
  ERROR_MOD_NOT_FOUND. Only then does `module_absent` clear the bound generation.
  Saved direct FreeLibrary used for session extra-reference release bypasses the
  observer and cannot manufacture native unload evidence.
- Bound-module lifecycle exports/releases from unrecognized main-IAT callers,
  active unsupported cleanup, failed native release, ambiguous absence and
  rejected receipts invoke the real product fault callback then nonreturning
  `__fastfail(7)`. This is an explicit last-resort unsupported-path fault, not a
  successful map change or a swallowed native cleanup. Normal menu/type2/rotation
  must be postponed upstream and arrive with Released proof.

`missing_texture_startup.receipts.patch` applies to exact older integration cpp
SHA256 `514c9c96b1d1544e120398e6b36a9d2d33781cc5e729a2e24d85a5a237c5ebb9`.
It is a composable patch, not a replacement for the newer Windows cpp. It changes
IAT publication from two to four CAS-managed slots on the same page, requires
prepared receipt/trampoline state, restores partial publication in reverse order,
and forbids original WinMain after AI-enabled startup failure. The accompanying
`.reference.cpp` is only the exact patch-application reference. Actual coordinator
and startup preparation belong to the parent product-glue implementation.

## Verified

- Patch applied to an untouched CRLF baseline copy and compared exactly with the
  reference after line-ending normalization.
- Actual receipt cpp logic: native init/deinit once, AL/last-error preservation,
  pre-destruction gate, failed-init release, true native absence, foreign caller
  rejection; six failure modes reached the nonreturning fault. See test-results.
- Actual receipt cpp and actual parent `native/ai_product_runtime.cpp`: x86
  declaration-only Linux compile. Declaration fixtures are NOT Windows SDKs;
  no MSVC/link/runtime claim. Runtime undefined symbols are expected product
  endpoints/intrinsics, not CRT allocation helpers.
- Eight newly consumed stock instruction windows and immutable stock SHA checked
  offline, never by loading the image. Full SHA is NOT a runtime admission rule.
- No game, DLL, Windows process, production baseline or user directory was run or
  changed. Final MSVC main-image linking and actual game validation remain outside
  these cloud checks.
