# Actual native hook publication + final build identity

This directory is production source, not a hook-install recipe. The main-image
runtime calls `install_native_hooks(ops, identity, callbacks, cleanup, imageBase)`.

## Publication

- Fixed transaction: `40BDDB` CALL5; `4DC66E` JMP10; `4CEA60` JMP9;
  `40CFF9` CALL5; `80F4D0` JMP6.
- `VirtualAlloc` creates one RW block; 9-byte load / 6-byte cleanup prologues
  contain no relative operands. Append JMPs return to `4CEA69` / `80F4D6`.
  The block becomes RX and is flushed before any site publication.
- Check all original windows first, configure actual callbacks/trampolines,
  obtain all page write permissions, publish/read back all five sites, flush,
  and restore protection. Publication requires **pre-original-WinMain startup
  quiescence**; a multi-site detour is not CPU-atomic.
- Report `Installed` only after all confirmations. Every recoverable failure
  restores exact original bytes, cache and protection. Only then reset callbacks
  and free the trampoline. Inconclusive rollback returns `RestartRequired` and
  retains executable memory/callbacks; the caller must not run original WinMain.
- Install the native-receipts IAT transaction only after this succeeds; publish
  no worker admission until both transactions and the coordinator are ready.

## Final identity producer and Apply consumer

`work/build_current_native.py` calls `integrate_final_build_stamp.py` after it
composes the native payloads, error wrapper, and HUD component binding. The helper stamps the
actual final `runtime-template.exe` and updates the catalog Edits/Append/SHA,
runtime metadata, project native SHA and wrapper receipts together.

`stamp_final_build.py` verifies the stock SHA **only as offline producer input**,
then checks 14 final-image critical windows and stores the final PE metadata,
copied record RVA and tag in the exported 96-byte `BF2OEAiHookFinalBuild` record.
The whole final EXE is never required to equal the stock SHA.

The host uses `work/bf2-native/Host/Build/AiNativeBuildIdentity.cs` from
CurrentPeBuilder and OutputVerifier. Every Apply
therefore verifies the final loaded-image fields/record/windows. CurrentPeBuilder
copies the complete already-stamped final template; its projection changes only
configuration, conditional instructions and large-address flag. SettingsRecord
adds an overlay and recomputes CheckSum. Those mutable fields are deliberately
excluded from runtime identity, so ordinary option changes do not reject a valid
product image. Apply does not restamp or bless an unknown modified target.

`build-tools/build.py` compiles `ai_native_hook_install.cpp` and
`native_hooks_x86.cpp` into the main-image payload with the coordinator.
The sibling `core` directory supplies `ai_session_abi.hpp`.

## Verification actually performed

- 49 focused transaction / partial-write / rollback-failure / rel32 cases:
  optimized and ASan+UBSan pass (LSan disabled for the runner's ptrace limit).
- 7 offline final-stamp cases pass, including a modified final fixture distinct
  from stock; all 14 stock windows verified without loading the PE.
- Final producer/catalog roundtrip, idempotent restamp and stale-input rejection
  pass using synthetic final PE fixtures; no product or DLL executed.
- Both unified patches dry-run apply to the named source baseline, preserving
  its mixed CRLF/LF files.
- Installer implementation compiles as x86 against a declaration-only Win32
  shim. GCC emits its known thiscall-typedef attribute warning; this check is
  explicitly NOT a Windows SDK/MSVC ABI, linker, C# or runtime qualification.

Final MSVC x86 native linking, actual payload relocation/export copying,
CurrentPeBuilder C# compilation and Windows artifact build remain for the
explicitly authorized Windows compile-only integration. No game run is claimed.
