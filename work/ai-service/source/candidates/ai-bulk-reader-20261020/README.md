# Bulk producer candidate — 2026-10-20

## Purpose and interface

`bulk_producer.read_raw_frame(reader, layout, epoch=..., sequence=..., identity=...,
profile_gates_passed=..., clock=...)` is the isolated bulk backend. `Layout` is
imported from the original minimal producer; callers must put the original
`ai-minimal-producer-20261020` directory on Python's import path (as the existing
testkit already does). It opens no process and approves no binary profile.

All output fields retain the original meaning and bounds. The only extra output
is `bulk_read_metrics`: actual read attempts, requested/returned bytes, bulk
attempts/successes and fallback group counts. Failed attempts count towards calls
and requested bytes, but not returned bytes. The runtime wrapper may separately
record `capture_read_metrics` across either backend.

## Read changes

- Player `[0, 0xDC)`: interpret only vptr at 0, controlled holder at +0x80,
  raw index at +0xB8 and raw team at +0xD8.
- Controlled owner `[0, 0xC4)`: interpret only vptr/flags at 0/+4 and position
  bytes at +0xB8.
- All intervening bytes are **opaque and uninterpreted**. Readable fixture padding
  is synthetic `0xA5`, not evidence of a native struct or new confirmed fields.
- Bot reads remain individual vptr and +0xB0 reads; no plan/order/Fire/A0 range is
  read. Adapter/holder/getter checks remain narrow.
- Each group is freshly read again during the row recheck. Global manager,
  manager bounds, roster slot, every pointer chain, vptr/flags, getter and exact
  position bytes retain their checks. Final manager/vptr/bounds/roster check is
  unchanged. There is no cross-frame cache and two reads are not an atomic
  snapshot or a native lifetime guarantee.
- When a wider span returns unreadable, retry only its original requested fields.
  This preserves coverage where an opaque gap is unreadable. Failure of any
  original field still rejects the row. No other exception triggers fallback.

## Verification and expected tradeoff

Eight directed tests pass, including 17 individually mutated identity/state gates,
static invalid flags/getter/vptr/NaN, field-unreadable rejection, opaque-gap
fallback, no bot-plan reads, upper-layer gate retention and fresh next-frame data.
A valid static raw frame equals the original after excluding the extra metrics.

Single-row fixture: original 35 reads / 176 requested bytes; bulk 27 reads / 936
requested bytes, four bulk groups and no fallback. This reduces calls by 8 per
valid row (22.9% in the one-row fixture), at the cost of reading more opaque bytes.
It does **not** prove an 8 ms capture reduction. ABBA live measurement should
compare actual calls, failures, batch duration, accepted/rejected rows and source
age. No game was read, modified or deployed by these tests.

Run:

```powershell
& '<bundled-python.exe>' -B -m unittest discover -s source/candidates/ai-bulk-reader-20261020 -v
```
