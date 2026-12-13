# Protection delta validation

Current new production manager85 and isolated receipt29 strict + ASan/UBSan PASS.
All inherited portable suites plus actual-source ASM864 PASS. Windows probe
source includes offscreen/read-only depth/stencil cases; not compiled/run here.
See PROTECTION_DELTA.md. Previous baseline results follow as historical context.

# Corrective source validation — 2026-10-24

Passed production core tests: batch64; whole-batch20; shader20; source/math,
producer, recording, cleanup, loader image and transaction48-fault regressions.
Corrective manager/admission FakeCOM53; actual parser19. Strict C++17 builds.
Source guards: manifest6, loader12, corrective ABI6, legacy ABI7, wiring5,
transaction guards. Actual-source ASM Unicorn864 paths: six outcomes × nine
seams/branches ×16 stack residues; draw/accounting counts, EAX/flags/ESP/GPR/FX,
and modeled LastError. Native fixture explicitly checks actual TEB LastError.

ASan/UBSan passed corrective53 and wholebatch20 with leak detection disabled
because host ptrace prevents LeakSanitizer. FakeCOM drained live refs return0. An isolated quarantined subprocess verifies
intentional retained refs and Busy state until OS process exit. Lost/failedReset
never uses Get/Set; successful simulated Reset preserves cache identity.

Not performed: Windows compile/link, native ABI fixture execution, actual D3D9
HAL/driver, hook transaction against a live process, Reset/loss, game or visuals.
Unicorn does not establish x87 FIP restoration; native probe checks it later.

Important release gates: native compilation+disassembly; knownlost/unknown cooperative classification review; disposable D3D9 drain/fault/ABI execution; then authorized real-game test.
