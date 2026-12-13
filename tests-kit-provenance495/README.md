# Kit provenance candidate (597690 destructor boundary)

Fixes the DIAG1-proven A identity renewal → B global cleanup → A reuse loss of Extra provenance. An invalid owner proxy is not proof the Kit was destroyed. Records now survive renewal until exact old-node cleanup on trusted Kit receive, or concrete Kit destruction. Fixed 256 simultaneous records remain bounded; actual destruction releases slots. No item-body/tree reads occur in the destructor callback. It releases ledger proxy references only.

Only existing 597690 HookKitDestroy gains the `RealEquipmentDropEnabled || CustomKitEnabled` installation group. Existing 5976BF remains drop-only and unchanged. Internal relocatable cdecl callback bridges drop payload to native export; no RuntimeConfig ABI/layout/version change. Rebuild matching native/drop/integrator metadata together; this is not a binary hotpatch.

Diagnostics retained: DROP phase 3 means concrete destructor ledger cleanup, phase 2 exact old-node cleanup, former phase 1 owner-invalid deletion removed. File and all other diagnostic field meanings unchanged.

Run:
- `python tests-kit-provenance495/test_provenance.py`
- `python tests-kit-provenance495/test_bridge.py`
- `python tests-kit-round495/test_extra_lifetime.py`

Actual production function extraction + NativeIdentity code, explicit engine doubles. 1,040 create/destroy cycles reclaim slots; 256 simultaneous live records still reject overflow. A→B→A old mutation fails, fixed path succeeds, old item body marked inaccessible. Nonzero node owner, node identity, changed template/head, duplicate destructor, flags 0/1 and optional zero bridge covered. Bridge test executes production pointer-fill/HIGHLOW statements against synthetic image and checks all four feature combinations. These are not BF2 runtime or full MSVC/linker tests.

Other regressions: BOT 210; Traveler 22,880/157; runner 8; holster fixed 29,808/55 (baseline bug reproduction 1,932/4); diagnostic header 15 + integration 10; source preflight 44. Native ABI template test not run: current cloud environment lacks pefile/capstone, including supplied /tmp/bf2oe495-python path. No EXE built or game modified.

Scope limitation: does not independently prove safety if an item dies within an unchanged live Kit identity. The concrete recorded premature-clear defect is fixed; user replay is still necessary. Existing 5976BF flags-0 branch-into-patch issue was not modified or expanded.
