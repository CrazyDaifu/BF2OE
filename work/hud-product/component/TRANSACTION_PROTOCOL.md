# Corrective transaction protocol — source implementation, not live approval

`src/transaction.*` owns target state; `loader_transaction.*` owns suspension.
The DLL is intentionally pinned after initialization. Removal means removing the
six diagnostic patches, **not unloading the DLL**. Corrective rendering is not
implemented or enabled by this subsystem.

1. Explicit-PID x86 loader obtains nonblocking default-ACL global PID mutex before
   any remote mutation, including LoadLibrary. An abandoned mutex is a recovery
   error, not permission to retry blindly.
2. LoadLibrary, image validation, event creation, permanent worker creation, plan
   construction and all target allocation occur before suspension. Initialize must
   never run under DllMain. Prepare rejects concurrent controls. Target plan covers
   patch seams and **all diagnostic DLL executable code**, not only callback starts.
3. Worker publishes READY and waits for GO/CANCEL. Loader duplicates target events,
   repeatedly snapshots and suspends every other target thread until a stable set;
   each handle records the prior suspend count. Only the single increment owned by
   this attempt is resumed. Churn/open/context failures cancel without issuing GO.
4. Loader checks each suspended EIP against ranges and reads active/cache counters.
   Worker rechecks counters and expected live bytes. Frozen backend only protects,
   writes fixed byte arrays, restores protection, and flushes instruction cache.
   Partial-write rollback includes the currently touched record and runs in reverse.
5. Worker publishes terminal state/completed epoch only after mutation/rollback
   unwind, then DONE. Loader resumes only on matching completion; it sends ACK
   after its suspension increments have been restored. Until ACK, Start/Stop remain
   gated. Stop first requests render-owned cache drain while authority/service stays installed;
   only after a clean ACK does it disable authority. Nonzero active/cache counters
   return Busy. Current diagnostic has no COM cache. Any future cache requires a
   real render-thread clear before removal and must keep cacheLive nonzero until done.

## Failure boundaries

- A READY timeout can cancel safely before GO. After GO, timeout is **uncertain**:
  `Poll` returns `ERROR_IO_PENDING`, keeps suspension ownership, and reads matching
  status rather than inferring "no bytes written". Caller must keep polling and keep
  process/session/mutex handles alive. Do not create another attempt or unload.
- Failed rollback or worker death without completion reports recovery failure and
  intentionally does not resume potentially malformed executable code. It does not
  force-exit the target. The polling owner retains thread handles and the PID mutex
  until the target exits through operator/process-level recovery; poison is not a
  terminal scope-exit path that discards ownership.
- No software protocol can guarantee a bounded safe recovery from an OS-hung patch
  syscall. The destructor waits for an in-flight operation; forcibly ending the
  loader can leave its suspension increments outstanding. This remains an explicit
  real-machine acceptance/recovery gate, not a claimed solved failure mode.
- Stable snapshots cover target-created threads whose creators are frozen. They do
  not defend against an unrelated third party creating remote threads concurrently.
- Resume, CANCEL and ACK failures are explicit pending cleanup, separate from patch
  completion. Retries keep remaining owned increments; already resumed handles are
  removed so they cannot be resumed twice. ACK retries even when no threads remain.
  Event duplication needed for cancellation/ACK is retried with the same rights.
  Process exit safely retires remaining handles without resuming them. The
  destructor runs this same pending lifecycle rather than dropping recovery state.
  Exact rights must be verified on Windows; never relax ACLs or change TEMP.

## Evidence available here

Portable `transaction_core_test.cpp` runs the actual templated patch engine with a
mock backend: successful install/remove; 48 primary protect/write/restore/flush
failure points with successful rollback; rollback-failure poison. Structural
`transaction_source_test.py` checks limited source invariants. The actual cleanup
engine is also exercised by `cleanup_core_test.cpp`: repeated resume failure,
zero-thread ACK failure, combined cancellation/resume failure, process exit and
consumed-stage idempotence. None is Windows
process proof. Actual MSVC x86 /MT compilation, disassembly of Frozen/Backend/core
and reachable worker code (no CRT/allocation/import-loading while frozen), fault
fixtures against a disposable Windows process, and authorized game dry-run remain
separate gates. `/GS- /O2 /Oi` is not itself proof that no helper call was emitted.

## Narrow SEH policy (2026-10-24 source revision)

The two frozen `__except` filters (expected-byte/counter reads and patch/rollback
byte writes) accept only `EXCEPTION_ACCESS_VIOLATION` (0xC0000005) or
`EXCEPTION_IN_PAGE_ERROR` (0xC0000006). These are the explicitly modeled memory
access failures; accepted faults return `ERROR_NOACCESS` into the existing
validation/rollback protocol. C++ EH (0xE06D7363), stack overflow, illegal
instruction, breakpoints and all other codes return `EXCEPTION_CONTINUE_SEARCH`.
`Prepare`'s catch-all stays unchanged because it executes outside suspension.

This change only prevents these two handlers from converting an unknown exception
into a supposedly recovered NOACCESS/normal completion. It does **not** establish
that arbitrary exception propagation is lock-free or that it rolls back safely.
Unexpected exceptions may leave no matching completion; loader ownership remains
pending, and worker/process death follows the existing recovery handling. No
vectored handler is installed, no CRT code is modified, and SEH is not removed.

Microsoft's [exception-filter documentation](https://learn.microsoft.com/en-us/cpp/cpp/writing-an-exception-filter?view=msvc-170)
describes filtering by exception code and continuing the handler search for other
codes. That language contract is not a substitute for auditing this build's x86
`__except_handler3`: the revised **final DLL** must prove where the user filter is
called relative to the previously observed C++ cleanup/destructor/COM paths.
The final binary was not available to this source-editing task; therefore whether
this exact runtime takes any such path **before** consulting the filter is still
an explicit binary-review obligation, not a claimed isolation result. Third-party
VEH, debugger hooks, outer exception handlers and arbitrary runtime cleanup remain
outside the limited expected-access-fault proof. A disposable-process fixture
must separately exercise real AV/in-page recovery and the unknown-exception
boundary; no BF2 injection is authorized by these source tests.

## Separate batch-provenance branch

Corrective wire protocol 5 and transaction ABI 2 must be used together with this
branch's loader; a v3 loader/DLL is incompatible. The fixed patch capacity is six
(entry, exit, draw, completed fast-six, completed slow-three, Lock result).
The original lifecycle, narrow frozen SEH and rollback behavior are unchanged.
Manifest additions pin full Lock/Unlock/bind wrappers, constructor/reset and the
primary quad vtable through reset slot +18, alongside the existing complete
append/flush/Commit/state-preparation windows, for both authorized renderer files.
These are preflight live-memory checks, not claims about Windows execution.
Corrective defaults OFF and requires install-time --corrective; real-game VB/visual results
remain separate gates. This branch must not replace collecting v3.
