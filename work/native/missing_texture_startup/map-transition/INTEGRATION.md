# Map transition gate handoff — source only, not a deployed fix

## Files

- `ai_map_transition.hpp`: allocation-free 20-byte event ownership, exact AIL2 `StopToken`, shared continuation arbitration, rotation decision, load-success candidate helper.
- `native_hooks_x86.hpp/.cpp`: MSVC x86 adapter implementations for the four proven seams below. Host-resident only; no installer and no game execution.
- `test_map_transition.cpp`, `run_tests.py`: nine portable groups, including the actual adjacent `lifecycle-fix/ai_session_lifetime.hpp` Controller.
- `verify_fixture.py`, `fixture_validation.json`: read-only SHA256 and eight exact byte-window verification.

Production source was not edited. Include the adjacent `lifecycle-fix/ai_session_abi.hpp` (24-byte stop token, all 64-bit identity fields retained). Windowsluna is the single integrator.

## Exact native adapter sites

Stock base `00400000`, SHA256 `2f08d8fced27d8512fc0d0681c33a0eb066947af08d156b191744cc89f4ac257` only.

| Site | Verified original bytes | Adapter/continuation |
| --- | --- | --- |
| `40BDDB` | `FF 52 28 84 C0` | CALL PopShim; copy original Event* argument, fastcall core, `TEST AL,AL`, `RET 4`; original JE at `40BDE0` sees correct flags. |
| `4DC66E` | `C7 81 E8 02 00 00 00 3C 1C 46` | JMP RotationShim + 5 NOP. Replay timer=9999 then `4DC678`, or defer to `4DC6B0` (`POP EBP;RET 4`). Countdown is <=0, not strictly negative. Pending preserves timer/index. |
| `4CEA60` | `55 8B EC 81 EC AC 01 00 00` | JMP LoadShim plus entry trampoline copying these whole 9 bytes and jumping `4CEA69`. `AL!=0 && server+100==2` produces LoadSucceeded only. Failure callback invalidates candidates. |
| `40CFF9` | `E8 12 35 03 00` | CALL SafeTickShim; preserve GPR/flags/x87/SSE, saved ESI is App; after helper tail-call original `440510`, returning to original `40CFFE`. |

Rotation and safe-tick helper thunks use aligned FXSAVE/FXRSTOR with a configure-time FXSR check. Native configure checks these windows and original `440510` but does **not** hash/patch memory. Exact-image verification, patch transaction, executable trampoline allocation, rel32 reachability, instruction-cache flush and rollback remain the integrator's existing installer responsibilities. Nothing in this folder claims those steps were run.

## Mandatory host wiring (not implemented by these callback declarations)

1. Register callbacks in the main host; compile/link this x86 source and audit actual generated prologues/imports/assembly. Configure before installing hooks. No game/DLL run is authorized here.
2. Under the shared engine-owner gate, `request` closes new-start admission before observing session state; calls actual AIL2 `request_stop_once`, then immediately queries it; queues supervisor STOP exactly once per complete token only when retirement is pending. AIL2 can immediately grant a never-acquired session after closing admission, without fake lane-DONE or loader release. Otherwise both lane retirements, callback return/worker join and successful ordinary extra-reference release must precede `Granted`. Failed release keeps its debt. `NoSession` is only legal after atomic no-session/no-debt proof and a reservation keeping start closed across native continuation; a snapshot alone is insufficient. Callbacks must be nonthrowing, nonblocking and not reenter the native pump.
3. Client and server must use the **same** `Coordinator`: pending menu/exit takes precedence over waiting rotation; one token grants only one native continuation. `allowed` is not an unload receipt. Do not reset token counters or open admission in this callback.
4. Actual init success/native module identity and actual unload/deinit observations must connect to AIL2. Invalidate any ready candidate at actual `80F4D0` unload (do not skip that cleanup). A new candidate is associated only with the newly successful completed load, not an entry generation accidentally erased while loading clears the old map.
5. `load_succeeded` records same-generation candidate, never starts workers. `load_failed` invalidates it. `safe_tick` is called only after the entire menu pump returned and checks no pending menu, App byte `+48==0`, globals `[99E348]`/`[99EF80]`, exact server/game vtables, server DWORD `+100==2` and game BYTE `+38!=0` (not a DWORD influenced by adjacent `+39`). The host callback must additionally revalidate captured identities and full AIL2 generation, no newer stop/unload/cancel, and the user's enabled setting under the owner gate before `confirm_map_ready`/automatic startup. This closes the real `4CABD0` post-`4CEA60` failure/unload window.
6. Pending event owns the original old-MSVC vector. Never run a new compiler's `std::vector`/`std::string` destructor. Only move the complete 20-byte representation and clear source offsets 8/12/16; successful replay returns it to native `408510`. Invalid token/queue mismatch/error retains ownership fail-closed. Do not unload/remove this host while pending; any explicit cancellation needs the exact original destructor on the owner thread.

Unknown cleanup paths are **unsupported for an active session**, not a license to return early from `403C50`/deinit while callers continue freeing/reconnecting. Only the enumerated menu events (including type 2 exit) and proven server rotation postponement are supported here. Pure multiplayer-client readiness is not claimed.

## Validation

Run `python3 recovery/feedback496/map-transition-fix/run_tests.py` from the workspace. Optimized `g++ -std=c++14 -Wall -Wextra -Werror -pedantic` and ASan/UBSan pass. LeakSanitizer is unavailable under this ptrace host and is disabled explicitly. Cases cover full ownership/order, token high-bit mismatch, same-stop/no duplicate STOP, actual execution debt, failed-release retry, process exit, queue mismatch, menu/rotation arbitration and no-session start reservation. Fixture validation reads bytes only.

MSVC x86 compilation, installer/relocation verification, real supervisor wiring, and game acceptance are **not run**. Until those are complete this is integration source, not a claim that automatic cross-map AI is fixed in the shipped build.
