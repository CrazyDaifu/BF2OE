# Joint AI compute and binary transport candidate

Derived from `ai-joint-address-20261023`. This new candidate joins:

- Existing local variant26, preserving the native D9740 201-pointer limit.
- `ai-compute-batch-20261024` cluster variant29: up to512 result nodes, compact exact-word validation up to12288 words /0xBF00 encoded bytes, same64KiB slot and0x490000 formal allocation.
- `ai-worker-transport-20261024`: same owned algorithms, binary framed replies and batched pipe writes, explicit READY/QUIT acknowledgement, bounded queue and complete finish/drain lifecycle.
- New PWB1 publisher pipe: trimmed-zero-tail packet prefix, exact native zero extension; sparse/raw lossless proof response. Native publish/recycle/lease/pin ordering remains intact. It does not reduce operation count or whole-slot WriteProcessMemory bytes.
- One30-second joint exercise with command prompts, actual coverage/transport counts, restoration and independent exception capture. Preparation is separate.

Public entry: `releases/candidate/ai-joint-batch-20261024/Run_Combined_AI_Test.cmd`.

## Validation

`run.require_validation()` binds the current joint execution identity and all nine relevant native transport/lifecycle cases, plus both component qualification receipts. Artificial shared-image tests exercise the real hooks and original output routines, including high addresses. `test_long_joint.py` adds current four-worker/PWB1/binary512-node adoption in normal and grow modes. `test_launcher.py` executes the public finite-session controller against an artificial target. `test_diagnose.py` exercises collector READY, real AV, pre-READY identity rejection and capture loss with a stub AI experiment.

Native owners: `build_owners.cmd`; standard shared-image fixture: `build_fixture.cmd`; long fixture: `build_long_fixture.cmd`. All owners remain i386 LAA/topdown.

`coverage.py` aggregates original output/release proofs and byte counters; `final_report.py` adds observed cancellation/reuse and debugger state after teardown. Missing rare branch counters stay missing coverage. New game capture, FPS benefit, seamless map replacement and custom-kit-enabled compatibility are not claimed. No game files or accepted V022 artifacts were changed.
