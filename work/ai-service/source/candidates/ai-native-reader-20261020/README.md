# Native raw capture candidate — 2026-10-20

Purpose: move the existing Python bulk reader's bounded RPM loop into a standalone
x86 C++ process. This reduces Python/ctypes dispatch overhead; it does not move a
native AI task out of BF2 and is not evidence of FPS improvement.

## Build and protocol

`build.cmd` uses VS 18 x86 `/O2 /W4 /WX /MT` and builds both executables.

`native_reader.exe <pid> <creation_filetime_ticks> <exe_base> <exe_size> <aidll_base>`

All arguments are unsigned decimal. The executable requests only
`PROCESS_VM_READ | PROCESS_QUERY_LIMITED_INFORMATION`, verifies exact creation
FILETIME and non-exited status at startup and before/after every capture. It
never switches to another process automatically. It performs no target write,
allocation, remote call, injection, game configuration or DLL replacement.

This executable **does not approve a binary profile**. The Python controller must
establish actual loaded identities and the existing six live windows before
starting it. There is no fixture/test switch on the capture executable.

Startup returns a `ready` JSON line with scope `EXTERNAL_NATIVE_RAW_CAPTURE`,
PID, creation ticks and QPC frequency. Send `<epoch> <sequence>\n` on stdin.
Each request returns one `capture` JSON line, or a bounded `capture_error` line
if the batch fails. Protocol/identity/lifecycle failures terminate nonzero with
stderr; EOF exits cleanly. Raw QPC ticks remain unsigned integers; conversion to
the controller's QPC/perf_counter coordinate belongs to the bridge.

The capture payload contains `entities`, `producer_rejected`,
`capture_read_metrics` (`calls`, `requested_bytes`, `failed_calls`) and
`bulk_read_metrics` (`bulk_attempts`, `bulk_successes`, `fallback_groups`).
Position values are serialized with 17 digits after conversion from float32 to
double, matching Python `struct.unpack('f')` values exactly after JSON parsing.

## Preserved observation boundaries

- Default `Layout` RVAs only, with supplied verified runtime bases.
- Manager/vtable, roster bounds/count, BotMain/player vtable and position-getter
  gates retained; 1–256 roster slots.
- Player `[0, DC)` and owner `[0, C4)` wide reads, decoding only the existing
  fields. Unreadable wide reads fall back to the original narrow field reads.
- Per-row chain, identity, flags and position rereads plus final whole-roster
  reread retained, in the existing order. No cross-frame memory cache.
- Raw team/index bytes have no inferred game semantics. Source keys describe
  observed pointer chains and do not establish native generation/lifetime.
- No BotMain plan/order/Fire/A0 read, no controls and no engine apply.

## Artificial fixture verification

`fixture_host.exe` allocates its own marker and object memory, publishes metadata
with scope `ARTIFICIAL_CROSS_PROCESS_FIXTURE` and lives until stdin `exit`/EOF.
It does not enumerate or access BF2. Commands `move`, `flags`, `getter`,
`guard_player` and `manager` change only fixture-owned memory.

`test_native_reader.py` uses actual cross-process RPM against that artificial
host. Nine tests cover exact native/Python bulk raw equality (including float32
decimal values and read metrics), row rejection, unavailable manager recovery,
creation mismatch, x86 layout overflow, invalid protocol, target exit and EOF.
These are fixture results, not real-game or performance acceptance. Wide-span
fallback is implemented but no concurrent protection race is manufactured by
the fixture; no claim that such a live fallback occurred is made.
