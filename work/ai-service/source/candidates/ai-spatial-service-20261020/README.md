# AI spatial service candidate — 2026-10-20

## Scope

Windows x86 C++17 **shadow only**. No BF2 imports, native pointers, native calls, patching, injection, gameplay actions, or deployment. This service has not displaced native AI CPU work. The extracted geometry algorithm derives from `temp/runs/async-ai-spatial-20261020/shadow.cpp`; old files and frozen releases are untouched.

`spatial_types.h` defines bounded pure-data DTOs; `spatial_algorithm.*` owns spatial indexing/query; `spatial_service.*` owns transport/lifecycle. `worker.cpp` is the process host; `demo.cpp` is a driver, not the service.

## Product data semantics

- `id` and `observation_token` are producer-owned observation identifiers. They are not native object addresses, native generations, or proof of uninterrupted actor lifetime. Stream mode uses the product observation token for both fields.
- `included` means the producer included the row in this diagnostic batch. It does not mean alive, spawned, or an authoritative BOT.
- `candidate_flag` is an explicit producer diagnostic label. Stream mode sets it to zero; no AI eligibility is inferred.
- Stream mode uses the first `min(row_count,128)` rows as diagnostic query participants. This is not proof of BOT ownership.
- Results report horizontal radius-80 neighbors, nearest friendly/enemy, and explicit diagnostic candidate counts. They do not calculate visibility, native perception, threat, pathfinding, or behavior.
- `captureStartNs`, `captureEndNs`, and `sourceScope` survive the service round trip unchanged. Source 1 is fixture, source 2 is previously captured external runtime observation. Replaying source 2 remains **offline replay**, not new live acceptance.
- `created` is local replay QPC, in a different clock domain from capture nanoseconds. Never subtract capture timestamps from QPC, or treat a fresh replay timestamp as fresh world data.

## Public interface

```cpp
Service service;
service.init(Mode::Process, absoluteWorkerExecutable); // control path
// One host owner; init/shutdown must never overlap these calls.
Take t = service.try_take(result, currentEpoch);
Submit s = service.try_submit(snapshot);
service.shutdown(); // control path only
```

`init` may allocate, create handles, spawn, and throw. `shutdown` may wait for thread/process termination. Neither belongs in a game callback.

`try_submit`/`try_take` never wait for worker completion, allocate queues, launch processes, or calculate neighbors. They perform a bounded copy and zero-time process-health/state checks. They are not guaranteed hard-real-time wall-clock deadlines under OS scheduling. One request/result slot means at most one in-flight batch; busy drops the attempted new submission without replacing existing input or accumulating backlog.

State ownership: host 0→1 publishes; worker CAS 1→2 acquires; worker 2→3 publishes result; host 3→0 consumes/discards. Windows interlocked operations provide publication ordering. Events wake an idle persistent worker; neither mode starts a worker per batch. Worker failure surfaces as `Dead`, with no synchronous computation fallback. Process startup can fail asynchronously; health is checked on following calls. The test-only termination method targets only the service's own child.

Every init gets a new process-local session serial; a new unique mapping prevents prior-session results from leaking into a restart. `try_take` discards a mismatched session/epoch and frees the slot without copying stale output. `Ready` only proves transport/session/epoch readiness. A future host consumer must separately validate scene revision, membership/observation tokens, geometry and age before considering adoption; this candidate supplies no native adoption.

Geometry cache stores positions/index connectivity only. Identity, team, inclusion and candidate labels are read from each current batch. Coordinate/order/count/epoch changes invalidate geometry as needed. Dense occupancy can select independent brute-force scanning rather than forcing the grid.

## Build and checks

`build.cmd` uses installed Visual Studio `vcvars32.bat`, builds worker/demo with `/W4 /WX`, then runs native synthetic self-tests. Test coverage includes same-batch all-pairs equivalence, dynamic fields with reused geometry, coordinate/epoch invalidation, invalid coordinates, busy, completion across frames, stale epoch discard, restart, process child death, and shutdown state.

`test_wire.py` adds 14 focused persistent stream and malformed input checks. `WIRE_TEST_RESULTS.json` records that synthetic run. No BF2 process is used.

## Stream CLI and wire v1

```
demo.exe --self-test
demo.exe --stream input.bin thread
demo.exe --stream input.bin process
```

All integers/floats are little-endian; no implicit struct padding in the file:

- Header `<8sII>`: `B2STRM01`, version 1, batch count (1..10000).
- Batch `<IIIIQQ>`: epoch, sequence, row count (0..256), source scope, capture start ns, capture end ns.
- Each row `<IIff>`: observation token (nonzero/unique per batch), team (1/2), x, z.
- Epoch is nondecreasing; within the same epoch sequence strictly increases. Zero epoch/sequence, nonfinite/out-of-domain coordinates, duplicate tokens, truncated or trailing data are rejected.

One service instance spans all batches. Driver `Sleep(1)` simulates frame spacing; a final bounded drain belongs only to the driver. Some batches will be busy-dropped. Every completed result is compared against the **submitted batch's retained snapshot**, never the later current frame, using independent all-pairs scanning. JSON includes exact completed epoch/sequence/session, original capture metadata, row neighbor outputs, `same_batch_oracle`, and submitted/busy/completed/stale accounting. This oracle proves same-batch computation, not that delayed results are suitable for a current game frame.

## Host-side diagnostic consumer gate

`shadow_consumer.*` is separate from transport and never applies engine state. Typical single-owner flow:

```cpp
// Only after try_submit() == Submitted:
consumer.remember_submitted(snapshot, service.session());
// After try_take() == Ready, pass a freshly captured diagnostic current snapshot:
Decision d = consumer.inspect(result, current, service.session(), nowQpc, maxAgeQpc);
// DiagnosticAccepted permits diagnostic use only. No engine lifetime is proved.
```

`remember_submitted` owns one fixed-capacity submitted snapshot and returns Recorded/Busy/Invalid/ReusedBatch. `inspect` has no waits or dynamic allocations and performs bounded linear validation. `cancel_pending` abandons an in-flight diagnostic submission during lifecycle changes. The owner must call lifecycle/service/consumer methods serially.

Policies:

- Session, epoch and result sequence identify the exact submitted batch. Foreign result session/epoch/sequence does **not** evict the existing pending batch.
- Once a result matches the pending identity, acceptance or rejection is terminal. Duplicate delivery returns AlreadyConsumed; the previously consumed batch cannot be re-registered within that session/epoch. A restart uses a new service session.
- Result headers must agree with the retained submission, including valid/count, scene revision, transport QPC creation time, original capture metadata and scope. QPC age is checked with `now >= created` and `now-created <= maxAge`; future time/negative limits fail. Capture nanoseconds are never used as QPC age.
- A current snapshot may have a later sequence while accepting an unchanged scene. Exact sceneRevision equality is required; the producer must retain the revision for unchanged relevant scene state and advance it when relevant state changes. Independently, every row's ordered membership, observation token, inclusion, team and position is compared. A reorder, disappearance/reappearance token change, move, team change or candidate label change is conservatively rejected, even if the producer forgot to change revision.
- Result query identity must match its submitted row. Nearest targets must map to an included submitted entity, have correct team relation, finite radius-bounded distance, and not refer to the query itself. Empty targets require all-zero sentinel fields. Counts are bounded by included per-team sets and explicit labels. The gate does not re-run all-pairs geometry; computation correctness is checked separately by shadow oracle comparisons.
- The gate cannot discover hidden movement between two identical observations, token ABA caused by an incorrect producer, changes omitted from the DTO, or a native object's validity. DiagnosticAccepted is **not** engine-safe acceptance.

`demo.exe --consumer-test` executes 42 targeted checks for valid static cross-frame use, expired/future results, disappearance/reappearance observation token, inclusion/team/position changes, scene revision, session/epoch/sequence mismatches, restart, duplicates, malformed headers/query/targets/counts and invalid current coordinates. `build.cmd` now runs this after existing service tests. Existing stream CLI/output is unchanged.

## Parent/worker process lifetime binding

Process mode owns a non-inherited Windows job with `JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE`. The service creates its own child suspended and without a window, assigns it to that job, then resumes it. Job creation/configuration/assignment/resume failure aborts initialization and tears down that exact child; there is no unbound-worker fallback. Thread mode does not create a job. Normal shutdown retains its existing stop/wait path; if the hosting process exits unexpectedly, closing its job handle also terminates the assigned worker.

`orphan_test.exe` is a separate focused test for this failure mode. It starts its own test host; that host records its own worker PID and Windows process-creation timestamp after matching parent PID and exact worker executable path. The test opens that recorded child, checks creation identity, force-terminates only its own host, and requires the same child handle to signal exit. Cleanup never scans or kills unrelated processes; it can terminate only its own host and its identity-checked child. `ORPHAN_TEST_RESULTS.json` records the passing targeted run. The existing graceful-shutdown and explicit-child-death checks were not rerun for this focused change. `build.cmd` builds the new executable; run `orphan_test.exe` to reproduce this specific check.
