# 4.9.5 BOT history lifecycle regression

Run from the source root:

```sh
python3 tests-bot-history495/test_bot_history.py
PYTHONPATH=/tmp/bf2oe495-python python3 tests-bot-history495/test_wrapper_abi.py
```

The second command needs `unicorn`, GNU `as`/`ld`, and `g++` with i386 code generation. The PYTHONPATH above is the cloud review's installed-tool directory, not a shipped dependency. The test fails explicitly if its required compiler/emulator is absent. It never launches BF2 or uses game memory.

## What changed and why

C2 cleared the entire bounded BOT book on every AI `PlayerDisconnect`. Python `player.index` had not been proven equal to native Player+B8. 4.9.5 does **not** assume that mapping. Instead three original native calls receive the exact native Player pointer before making the host event arguments:

| VA | Original bytes | Original target | Event |
|---|---|---|---|
| 004C80E8 | E8 23 DB FF FF | 004C5C10 | PlayerConnect / 0E |
| 004CE55A | E8 B1 76 FF FF | 004C5C10 | PlayerConnect / 0E |
| 004CCE69 | E8 A2 8D FF FF | 004C5C10 | PlayerDisconnect / 0F |

Evidence is the supplied stock `work/inputs/stock-bf2-150.gz`, decompressed size 6,556,160 and SHA256 `2f08d8fced27d8512fc0d0681c33a0eb066947af08d156b191744cc89f4ac257`:

- Each call is immediately followed by `mov eax,[eax]; push eax; push 0E/0F` and original event dispatch.
- Native table at 0096F0A8 maps 0E to `PlayerConnect` (0089DEB0), 0F to `PlayerDisconnect` (0089DE9C).
- 004C5C10 preserves incoming EDX as EBX. At 004C5C3A it loads `[EBX]` into ECX and calls 0045E270, the IPlayer-to-Python converter. ECX at packer entry is its output slot, EDX is the address of the native Player argument, not a Python object or index.
- Wrapper reads that one live argument, compares its scalar pointer against book entries, cancels only a matching pending receipt, then tail-jumps to **unchanged** 004C5C10. It never dereferences a historical Player pointer or calls Python.
- Hook installation is unconditional shared-core infrastructure. Clearing an empty book does not enable custom kits or BOT randomization. Round/session resets remain full clears.

`eraseSubject` clears all generations/keys for that Player address but does not advance the entire book's revision. Thus unrelated BOT history **and unrelated pending success receipts** survive. Connect also clears the same address before its new connection can inherit previous history. The existing (generation, Player address, native key, team/class/group) selection key, 256-entry bound, eligible-subset mapping, random generator, and success-only receive/inventory/ownership/policy checks are unchanged. A new pending Player check prevents the retired receipt from committing.

Python still handles the local-human Traveler disconnect and Reset. AI/remote-human disconnects no longer clear BOT history. An unreadable Python event can only clear Traveler, not every BOT.

## Executed results

- `test_bot_history.py`: 3 tests PASS. Compiles actual production Book, receipt and boundary helper; checks two-BOT isolation including pending receipts, duplicate/unknown/null boundaries, reused address and same native key, new-generation/key isolation, bounded capacity, full reset, and no-repeat/singleton index mapping. A deliberate global-clear mutation fails the other-BOT history assertion (reproduces C2 failure).
- `test_wrapper_abi.py`: PASS in Unicorn i386. Mechanically extracts production inline assembly, assembles it with GNU as, compiles the actual C++ helper for i386, and checks all incoming GPRs/flags, original return address/ESP, x87 register/control state, XMM registers and MXCSR at the original-callee stub. The native-callee sentinel returns once with its result forwarded.
- Unicorn 2.1.4 does not restore the x87 last-instruction pointer in FXRSTOR. An isolated FXSAVE/FNINIT/FXRSTOR fixture reproduces this emulator limitation. The ABI comparison excludes **only FIP bytes 8–11** of the FXSAVE image, not x87 values/control or XMM/MXCSR. This is not evidence about the final MSVC-linked payload's FIP behavior.
- Existing `tests-py-mechanism/test_runner_loading_contract.py`: 26 PASS after replacing obsolete 6000-byte loader test with actual C++ buffer/reserve inequality including NUL. Frozen C2 was already 6755 bytes; revised loader 6848 fits unchanged 8192-byte buffer.
- Existing `tests-py-mechanism/test_runner_native_contract.py`: 15 PASS.

## Remaining boundary

GNU-assembled extracted wrapper plus actual compiled helper is not a final MSVC payload build. Final Windows product build and compiled-payload ABI test must still verify export/relocations and patched sites. BF2 gameplay (AI disconnect/rejoin and randomization across respawns) has **not** been run. No game deployment occurred.

## Mandatory final linked-payload gate

After producing `work/artifacts/bf2-native-v440/runtime-template.exe` and `runtime.json` from the final sources, run:

```text
python tests-bot-history495/test_built_wrapper_abi.py
```

Requires the same `pefile`, `capstone`, and `unicorn` environment as the product hook ABI checks. Optional `--art PATH` and `--output PATH` select explicit artifact/report directories. Missing artifacts, export, or installed CALL sites fail rather than skip.

The gate disassembles the **actual linked export**, verifies the sole direct helper call and native tail target, checks the three patched CALL instructions, then executes nine cases (three sites × null/two distinct Player pointers). Its helper stub deliberately clobbers caller-saved GPRs/flags/x87/SSE/MXCSR. Its native stub verifies original state, argument and return address, records exactly one call, and returns distinct native result/register/flag sentinels. An execution allowlist prevents original BF2 instructions from running. Results include the actual runtime image SHA256 in `work/artifacts/validation495-bot/built-wrapper-abi-results.json`.

Cloud authoring validation: Python compilation passed, and the gate's nine cases passed against a temporary **synthetic** PE containing the GNU-assembled wrapper to test harness behavior. This is only a harness self-check; **the final MSVC-linked payload gate has not yet run** because that artifact is not present in this cloud source workspace. It remains mandatory after the final build. The same isolated Unicorn FIP limitation applies.
