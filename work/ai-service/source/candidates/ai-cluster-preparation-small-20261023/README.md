# Compact cluster preparation only

Independent variant129 preparation observer derived from variant28. Does not replace the formal cluster payload or owner and does not enable external adoption.

- Allocation: `0x110000` (1.0625 MiB), previously `0x490000` (4.5625 MiB).
- Event ring: `0x10000`, 8192 physical 64-byte halves / 4096 logical events.
- Removed unused legacy `0x210000..0x410000` path region and its dump read.
- Eight dormant mailbox slots remain at `0x90000`, preserving owner stop/pin/retirement operations. Native capture refuses nonzero hold-enable/count; Python phase refuses maps/services.
- Header variant, reader, code ring mask, native allocation extent and dump limits match the new layout.
- Owner is built as x86 with `/LARGEADDRESSAWARE` and uses `MEM_TOP_DOWN`; no game executable is changed.

## Integration

Load `preparation.py` with importlib under a unique name. It imports only standard library modules and exposes:

```python
prepared, summary = preparation.phase(metadata, reader, seconds, output_folder)
```

`prepared.requests` contains request dictionaries keyed by request id, including the same ready event required by the existing cluster snapshot selection. A separate Python child isolates its `run`, `payload` and `observe` imports from the formal controller. The adapter writes `PREPARE_INPUT.json`, `preparation.stdout.txt`, `preparation.stderr.txt`; the child writes the normal `ALLOCATED.json`, `CAPTURE.json`, `REQUESTS.json`, `SUMMARY.json` and raw capture artifacts.

The external STOP watcher **must select `preparation.NATIVE` for this preparation folder**. Its `--request-stop pid creation_ticks base` command matches the old CLI, but the old variant28 owner correctly rejects this variant129 header. Formal allocation must continue using its own original owner.

## Verification

`test_preparation.py normal|grow|empty` uses the actual 32-bit native fixture and this exact subprocess adapter for six seconds. Each case exercises ring wrap, verifies 4096 retained logical records against the live stream with no misses, eight hook readbacks, restored/free confirmation, zero adoption, six FP configurations and `wrong_fp=0`.

Final `/LARGEADDRESSAWARE` + `MEM_TOP_DOWN` owner receipts; all three ran with `/LARGEADDRESSAWARE` artificial target, independently asserted allocation >= `0x80000000`, and exercised payload hooks at that high address:

- `fixture-results/1792771409766454200-24716/RESULT.json` normal, 13788 physical halves.
- `fixture-results/1792771409766454200-45592/RESULT.json` grow, 13788 physical halves.
- `fixture-results/1792771409765454100-57836/RESULT.json` empty, 13860 physical halves.

These are artificial native process checks, not BF2 gameplay, performance or crash acceptance. Formal allocation size is unchanged by this preparation candidate.
