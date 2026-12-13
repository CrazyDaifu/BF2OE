# Joint AI lifecycle: large-address-aware owners

New candidate derived from ai-joint-lifecycle-small-20261023. It preserves formal local variant26 / cluster variant28 payloads, workers, eight mailbox slots, each 0x490000 formal allocation, shared start barrier, stop and retirement protocol.

## Changes

- Both formal x86 owners link /LARGEADDRESSAWARE and use MEM_TOP_DOWN for their existing remote allocation. This permits a LAA target's high virtual addresses instead of competing only for the fragmented lower 2GiB. A non-LAA target still receives a low address naturally.
- Local preparation uses ai-preparation-address-20261023: same small 0xD0000 buffer, LAA/topdown owner.
- Cluster preparation uses ai-cluster-preparation-small-20261023: preparation-only variant129, 0x110000 instead of 0x490000. Formal adoption is unavailable in that preparation process. The stop watcher selects its matching preparation owner.
- Artificial joint host links LAA. Formal lifecycle tests record allocations above 0x80000000 and exercise actual payload execution, adoption, native output, matched release, stop, restart and controller loss there.

Allocation regression evidence: ../ai-allocation-address-fixture-20261023/RESULT.json. Five native cases reproduce error8 with a non-LAA helper and exhausted low2GiB, then check automatic LAA allocation, explicit high placement, and topdown for both LAA/non-LAA targets. Successes verify cross-process write/read/free. This is artificial evidence, not the exact game's failing instant.

Fresh identity-bound lifecycle receipts qualify the changed owners. Old receipts do not qualify new binaries. No BF2 game files changed, no BF2OE package generated. Earlier custom-kit crash cause remains unresolved; game acceptance and performance remain pending.

Public diagnostic entry remains releases/candidate/ai-crash-diagnostic-20261023/Run_Diagnostic_AI.cmd once its supervisor uses this engine. Old lifecycle remains held.
