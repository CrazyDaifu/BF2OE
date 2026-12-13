# Live adapter source delivery — not a Windows/runtime acceptance

> **Current 2026-10-24 working update:** the AIL1 paragraphs below are historical and are superseded by the in-progress AIL2 migration described here. The producer emits `BF2OE_AI_LIVE_BINDING_V3` for same-build `BF2OEAiSessionBindVerified` / `BF2OEAiSessionSnapshot` function windows and a 96-byte ABI-v2, policy-2 snapshot. The C++ core now requires a completed synchronous main-image snapshot RPC and exact MapReady module/session/lease tokens; its old no-RPC entry point refuses. The Python metadata consumer rejects V2/AIL1 and validates AIL2 MapReady tokens. Final assembler projection, actual owner RPC provider/callsite, and full Windows rebuild remain pending; no V3 product binding has been generated.

## Implemented

The selected owner contract `requireLoadedParent(HANDLE, PID, creationTicks, privateBase)` now has a real read-only Windows implementation when matching metadata is compiled in. No-metadata builds still refuse; the existing query regression tests this intentional fallback, not the real implementation.

- `produce_binding.py`: parses PE **as data**, derives query/config RVAs from the matching assembler metadata, verifies packaging template provenance, derives actual generated Config offsets, validates exact004E asset and ABI, emits reloc-aware identity windows and paired native-header/JSON metadata. Existing old template metadata missing `aiSettingsQuery` is rejected. It does not invent addresses. BF2.exe is **not hashed for runtime admission**.
- `live_binding_core.hpp`: actual shared native checks, strict CV132/672-byte ABI, exact parent/child/debug offsets468/664/668, loaded image/code/config checks, double config read, fresh successful policy query and final process/module recheck.
- `live_binding_windows.hpp`: caller-retained process handle + PID/GetProcessTimes/exit identity; Toolhelp module discovery; committed readable MEM_IMAGE/AllocationBase and exact ReadProcessMemory; loaded PE32 headers; canonical private path, held deny-write/delete private file handle,004E SHA256/file identity, relocated code windows. Fresh IsWow64Process must succeed and report TRUE; GetProcessDEPPolicy must succeed with flags exactly0. No policy write exists.
- Service overlay `product_live_adapter.py`: real ctypes implementation of the same schema, retained read-only handles, independently pinned package digest, strict loaded Control identity/initial idle, service config identity and debug-mode drain check. It implements actual `run.execute` methods. Fake API tests explicitly report simulation.
- Native install repeats full admission **after** the existing Frozen acquire before activation writes. Reservation already checks there. Allocation checks before existing cold RPC. Cleanup/STOP/harvest/consume/release/free never use this admission guard and remain governed by original owner proof/PIN/GEN gates even when parent OFF.
- `stage_binding_sources.py`: copies the adapter + matching generated header into a fresh source-only materialized closure, emits native defines/link requirements, and embeds the JSON digest into controller source. No compiler or loader is invoked.

## Exact remaining bootstrap / no readiness claim

1. A later authorized native rebuild must produce **new matching** assembler template/metadata including exported `BF2OEQueryAiSettings`; this task did not build them. Run producer on the **final composed** template and its final matching metadata/generated config (after every append/integration stage, not an intermediate native template; final SizeOfImage and RVAs must agree), exact private004E DLL/ABI, then source staging. The query identity is its bounded span to the next exported symbol; packaging refuses missing, non-file-backed, non-executable or >4096-byte spans rather than guessing a size. Query HIGHLOW relocations are preserved only when each complete, nonoverlapping DWORD targets the same-build Config magic/version/parent/child/debug fields; arbitrary Config offsets or other targets are rejected.
2. Compile both selected x86 owner variants with staged defines. MinGW needs explicit `-lbcrypt`; MSVC can use `bcrypt.lib`/included pragma. Compile/link checks and runtime Windows checks have **not** run. Historical owner/helper binaries are not patched implementations.
3. Trusted product controller must import the embedded digest, retain correct PID+creation, pass a protected **exclusive** recovery root, construct ProductAdapter and pass it to real `run.execute`. JSON plus its own adjacent digest is not a trust anchor. Protect the packaged controller/source/binary by the existing product trust/distribution boundary.
4. **Process-lifetime pin source is now connected through AIL1.** The in-process route publishes `{magic=0x314C4941,bytes=16,moduleBase,policy=1}` only after its real pin succeeds. Binding schema V2 requires the same-build `BF2OEAiModuleLifetime` export/RVA and validates bounded, nonoverlapping loaded AIL1 twice against the verified private bridge base. Missing V2/pin evidence refuses. The producer verifies initial image `{magic,16,0,0}`, not a fabricated already-pinned value. This proves code residency for existing cold RPCs, **not** init/deinit semantics, map resource lifetime, owner readiness or a global barrier. No lifecycle phase gate/deinit observer is introduced by the consumer. Existing actual owner GEN/current-word/consume/release proofs remain authority. Process-lifetime pin deliberately lasts until process exit; it is not a releasable service reference. Native source still needs same-build rebuild and Windows qualification.
5. Recovery marker is durable before admission and retained on OFF/fault/exit. Current adapter conservatively refuses prior debt and does not automatically delete it; bootstrap must connect existing actual owner retirement/recovery proof before clearing. This is a safe recovery block, **not** completed unattended restart orchestration. Native original owner remains authority.
6. After those seams, qualify real >120-second service, native policy failure/reuse/short-read/config mutation, concurrent unload/reload, STOP/drain/Kit lifecycle and combined budget/Follow/inventory private route before product readiness or final Host build.

## Verification (portable, not Windows evidence)

```
python work/ai-parent-integration/test_binding_packaging.py
c++ -std=c++11 -Wall -Wextra -Werror work/ai-parent-integration/test_live_binding.cpp -o /tmp/bf2oe-live-test
/tmp/bf2oe-live-test
python ../ai-product-prototype/service/source_overlay/test_product_live_adapter.py
python -m unittest discover -s source-checks/tests -v
```

16 packaging tests read real bridge bytes without execution and use a **synthetic product PE**; actual core positive +27 negative cases use **simulated memory/API**;24 Python adapter tests use **FakeAPI**;15 branch source/portable regressions pass. Query fallback regression also passes. None prove Windows ABI/linking, loaded game behavior, lifetime synchronization or production trust bootstrap.

V2 pin update also passed a Linux-only compile/validate of the producer-emitted header from a synthetic product PE. No Windows code was compiled or executed.

Pin implementation and rejected deinit-wait analysis: see [MODULE_LIFETIME_STATUS.md](MODULE_LIFETIME_STATUS.md). First later live candidate is scoped to an already-loaded map: explicitly STOP and obtain original-owner confirmed retirement before leaving/reloading. This is an experimental qualification boundary, not automatic cross-map product readiness.

Producer relocation correction:16 portable packaging tests now pass, including legal child-target preservation and wrong-target/partial-window/overlap rejection. Parent supplied successful Windows compile evidence for final template SHA256 `1dfc2ac5b43a35f8f9e20f8170867f3c83043ed870f5b1d1a171895bd3e93565` (query RVA0x7528F0, lifetime0xAF22E0, config0x9E1C98); this local correction did not access Windows or execute those artifacts. The earlier compile-only ZIP retains its original identity and does not contain this later source correction; do not relabel it as updated.

The Python metadata front-door now applies the same Config-field-only HIGHLOW target validation instead of rejecting all product relocations. A synthetic208-byte query with the six Windows-observed offsets89/101/113/119/125/159 passes producer→canonical JSON→Python metadata validation; this is not Windows execution.24 FakeAPI tests also prove legal relocated query full-byte comparison remains active and Config+8 targets fail closed.
