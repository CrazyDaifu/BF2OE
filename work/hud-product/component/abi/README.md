# Six-hook diagnostic ABI — offline results, not installation authority

`live_stubs.asm` is the actual production adapter source; all six adapters use the
same aligned FXSAVE/FXRSTOR, pushad/pushfd, DF-clear and masked empty-FP callback
ABI. C callbacks preserve LastError separately. `HudStubActive` covers callback
and native replay; entire diagnostic-image and native-frame exclusions remain
necessary around the pre-increment/post-decrement tails. No APPLY path exists.

The first three replay entry, sibling branch and the complete post-Commit native
DrawPrimitive once. `seams.asm` retains their earlier independent source fixture.
The three new adapters are:

* `HudFast`: completed fast packet8C1AF; saved EBP−14 identifies quad, saved EAX
  identifies packet. Native `mov esp,ebp; pop ebp; ret18h` exactly once.
* `HudSlow`:8CF9B native `add [edx+60h],edi` before callback; after restore,
  `sub esi,1` then indirect continuation to original8CFA1 JNE. Helper flags cannot
  leak into that branch.
* `HudUpload`:8D0F5 callback followed by native CMP. Newly assembled local JE
  routes NULL to8D11E; nonzero replays MOV and continues8D0FC. The old short-JE
  displacement is never copied into a trampoline.

## Tests performed in this executor

```
python abi/test_contract.py
PYTHONPATH=/tmp/bf2oe-test-deps python abi/test_batch_emulator.py
```

* **7 structural tests passed**: shared stack layout/save order, old replay bodies,
  six balanced counters, exact new replay sequence and no APPLY.
* **144 emulated cases passed**: all nine seam/branch paths × all16 stack residues.
  `test_batch_emulator.py` narrowly translates the actual MASM adapters and the
  actual `native_probe.asm` to GNU-as Intel syntax, assembles/links them offline,
  and executes with Unicorn2.1.4. Tests cover original EAX and fast ret18 cleanup;
  +3 visible before slow callback, loop/final JNE; NULL/copy upload continuations;
  all GPRs, stack, arithmetic flags/DF, XMM0–7, x87 register/tag/control state and
  MXCSR. Mock observers check DF=0, empty masked FP/MXCSR and active counter=1,
  then deliberately smash registers/FP/flags. Native draw is counted exactly once
  with original arguments and failing HRESULT preserved.

**Important emulator limitation:** Unicorn2.1.4 did not restore x87 FIP with
FXRSTOR. Only bytes8–11 (FIP) are excluded from emulator comparison; the Windows
native harness still checks all architecturally defined FXSAVE fields, including
FIP. This is not a claim of complete native-machine FX coverage.

## Windows compile-only handoff and remaining gates

`../BUILD_LIVE.cmd` builds `native_probe.cpp`, `native_probe.asm`, and the actual
`live_stubs.asm` as an isolated executable without linking the diagnostic DLL.
This harness has no process patching, module loading, game imports or injection.
Its144 source cases use synthetic frames, objects, and a mock COM vtable.
**It has not been compiled with Microsoft's ml, disassembled or run here.**
GNU-as/Unicorn results do not establish MASM object identity, Windows calling
behavior, real VB ownership, real game inputs, or current target mathematics.
Before any separately authorized native run: compile/disassemble with Microsoft
x86 tools and review relocations/branches. Windows native execution, production
C++ LastError/SEH wrappers, pending/unmasked/full/sparse x87 environments, callback
reentrancy/thread races, transaction freezing and real COM/game observations are
not closed by this harness. It must never be launched automatically by a build.

The branch is tick-batch provenance diagnostics only. No forced flush, split,
shader correction, resource whitelist, or claimed full widescreen compatibility.

## Corrective outcome extension (2026-10-24)

`HudDraw` now calls `DWORD ObserveDraw(HudSavedFrame*)`. Zero authorizes the
original COM draw once; any nonzero result skips it and uses the HRESULT written
to saved `frame->eax`. Selection occurs before `popfd`; both paths restore the
saved FX image/GPR state and converge on exactly one active-counter decrement
and one jump to native accounting at 580E. The fallback path preserves its actual
COM EAX/flags/volatile output. Handled paths preserve incoming flags/non-EAX GPRs
and return the callback's explicit HRESULT. No test assumes undefined driver
flags from an internally submitted draw are an ABI contract.

`test_batch_emulator.py`: 864 translated **actual-source** cases passed: six
outcomes × nine original seams/branches × sixteen stack alignments. The outcomes
are native fallback, submitted-success, submitted-failure, restoration-failure
post-submit, restoration-failure pre-submit, and busy/no-submit. Each draw
continuation checks native/corrective submission counts and accounting once.
Native assembly mock callbacks deliberately smash GPR/FX/flags and LastError.

Native compile-only probe uses real x86 TEB `fs:[34h]` for LastErrorValue. Its
wrapper saves/restores this value around the mock observation; native fallback
changes LastError and that output survives. The portable emulator explicitly
maps that operand to a test memory field: this verifies boundary logic, **not
Windows TEB behavior**. Production C++ ObserveDraw must continue to preserve
GetLastError/SetLastError around observation. Actual Windows probe remains
unexecuted. Unicorn's FIP FXRSTOR limitation remains excluded from portable
comparison; native probe compares it. No SEH/nonlocal callback unwinding, full
or pending x87, Windows loader, game, or GPU validation is claimed.

`tests/test_corrective_abi.py` adds six actual-source shape/stack/outcome checks.
The old `seams.asm` remains an unlinked historical native-only fixture; current
corrective behavior is solely `live_stubs.asm`.
