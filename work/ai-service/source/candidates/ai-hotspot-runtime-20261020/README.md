# Temporary x86 hotspot runtime observer

This tool installs a bounded in-memory logger into an explicitly identified process. It does not replace native calculations or write game files. The current launcher/payload generator lives in `../ai-hotspot-observer-20261021/`.

## Commands

All numeric arguments accept decimal or `0x` hexadecimal; `creationticks` is the exact Windows process creation FILETIME integer. Hooks require a 32-bit target and matching complete instruction windows.

```text
observer.exe --allocate pid creationticks 0x50000
observer.exe --capture pid creationticks modulebase allocbase entryRVA exitRVA entryHEX exitHEX payload.bin outdir seconds
observer.exe --recover pid creationticks modulebase allocbase entryRVA exitRVA entryHEX exitHEX outdir
observer.exe --free pid creationticks allocbase
```

`--allocate` prints JSON including the allocation base. Generate the payload using that base and the actual module base, then call `--capture`. Capture accepts up to 120 seconds and stops early when the event buffer fills. Allocation initialization is outside the thread suspension window.

`--free` is only for an uninstalled or already restored allocation. It refuses an allocation whose lifecycle marker says hooks may remain installed. If an installed observer process is interrupted, use the exact fields saved in `recovery.json` with `--recover`. Exiting the target also destroys its temporary observer allocation. Do not free an installed hook allocation directly.

## Layout

- Allocation: `0x50000` (320 KiB), private RWX; header magic `BF2HSP01`, version 1.
- enabled +12, atomic reservation counter +16, capacity +20 = 4096, event size +24 = 64.
- +28 is tool lifecycle: 1 means installation may exist; 2 means restored.
- Entry stub +0x100, exit stub +0x300, events +0x10000.
- Payload owns preservation of native registers/flags/stack. The tool verifies the header, exact native windows and installation readback.
- Current known entry `D9370`: `558bec81ec10010000` (9 bytes); exit `D9632`: `c20c00cccc` (5 bytes). Fixture uses those exact windows.

## Outputs and restoration

Before any instruction patch, `recovery.json` persists process identity, hook addresses, original/patch bytes and allocation base. `CAPTURE.json` reports reserved/captured counts and cleanup status; `events.bin` stores the bounded raw records and `header.bin` the header. Reservation is not completion: consumers must verify each event commit equals index+1.

Target threads are suspended once each (an extra thread-list pass catches newly observed threads), instruction pointers checked, exact windows rechecked, then only the short patch transaction occurs. Every opened thread resumes once through RAII. Native protections and the instruction cache are restored. Failed installation attempts restore touched windows. Restoration refuses unrecognized hook bytes, permits already-original windows, and verifies originals after writing. If execution remains in the observer allocation, allocation release is withheld and reported.

## Focused artificial tests

Build: `build.cmd` (VS x86 C++17, `/W4 /WX`).

- `test_fixture.py`: real cross-process installation into our own executable, 5-second observation, 12-second return-value checks, creation identity rejection, native byte mismatch rejection/cleanup.
- `test_recovery.py`: terminates the installed observer controller in an artificial host, verifies direct free refusal, then restores/frees through `--recover` and checks native return values.
- Results: `fixture-results/RESULT.json`, `fixture-results/interrupted/RESULT.json`.

Actual run: 62,600 committed records (31,300 entry + 31,300 exit), 75,900 synthetic calls with zero incorrect returns; restore/free passed. Interrupted-controller test: 38,000 synthetic calls with zero incorrect returns and successful recovery/free. These are artificial fixture observations, not BF2 runtime acceptance or a performance result.

Compact buffer update (2026-10-21): current capacity is 4096, allocation 320 KiB, native tool linked LARGEADDRESSAWARE. New fixtures are under fixture-results/compact-buffer: 4096 committed records / 2047 pairs (one unmatched entry and exit at boundaries), 76100 calls with zero wrong returns; active-capture interruption/recovery: 38100 calls, zero wrong returns. Historical larger-buffer results above are retained. Killing during the short suspended-thread install/restore transaction can leave suspension counts behind; recover only restores instruction windows/allocation and cannot infer those prior counts. Close the target if it is stuck. The interruption test now waits for enabled=1 before killing.

Seven-exit update: capture/recover exitRVA and exitHEX accept matching comma-separated lists (1 to 7). Exit stubs are +0x300+i*0x200; recovery.json includes all patches. Current D9370 exit windows start at D9404,D94AA,D94C7,D9543,D95E3,D9617,D962E, each 7 bytes 5b8be55dc20c00. Payload executes original pop ebx/mov esp,ebp/pop ebp before logging, then ret C. Previous single D9632 window missed all observed game returns and is obsolete for current launcher. Seven-exit artificial test: 2048 pairs, all seven arms covered, 76700 calls with zero incorrect returns; interruption recovery: 38000 calls, zero incorrect returns. See fixture-results/seven-exits.
