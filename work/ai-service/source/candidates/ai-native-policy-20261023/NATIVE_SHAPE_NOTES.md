# Native-shape policy shadow and persistent worker

V022 E896 identity reused from project records. Addresses below are RVA.
No game process access, DLL/EXE replacement or native path adoption occurs here.

## Implemented shape and its evidence

- One mutable search node per polygon. `D9370` looks up an existing polygon in
  the manager hash; `D948A-D94CB` distinguishes existing open/closed entries.
- `f = g + distance(portal, goal)` follows `D8CE0` and `D95C4-D95D3`.
- A newly discovered goal candidate terminates immediately (`D959C/D959F`,
  `D9611`, resource `4B69C-4B6AD`). It is not an h=0 optimal path oracle.
- Existing polygon updates require `newf + 0.5 < oldf` (`D8F70-D8FB0`), and
  closed entries may re-enter the frontier (`4B5CD-4B5F5`).
- The direct previous polygon is skipped in the expansion loop
  (`4B544-4B57E`, repeated at `4B633-4B66A`); start has no parent and is not
  updated by `D8EE0` (`D8F0E`).
- Same-polygon request returns the initial node with cost zero, without
  computing a terminal segment (`47E9C-47ED4`).
- For a strictly positive edge, `D8E40` adds the parent g. For a zero edge,
  `D8E70` takes the return branch without adding parent g. This is explicitly
  reproduced; it is not ordinary zero-weight shortest-path accumulation.
- Terminal cost uses **the parent/current polygon's** material and normal,
  the candidate/goal polygon normal, candidate portal point and actual goal
  XYZ. `D95F0` loads the parent polygon ID before `D95FF` calls `D8B60`.

## Explicit model boundaries

The worker uses a global minimum-f priority queue with insertion-order ties.
Native `46770` routes entries between a sorted frontier and a secondary
container; `4B140` repopulates an empty frontier via `4A5D0`. That complete
two-tier policy and tree tie/reshaping behavior are not reproduced here.

Arithmetic uses binary64 under `/fp:strict`. Native float storage and x87
extended intermediates are not reproduced. Nonzero config +2C/+30 is rejected.
Negative start/goal material is reported blocked except for the same-polygon
shortcut; invalid geometry, nonfinite values and unsupported sets are not
silently filled with guessed data.

The owned snapshot postdates historical requests. Its capture sequence is an
owner-defined graph generation, not a native game epoch. No independent graph
revision or native lifetime pin has been established by this worker.

## Offline results

`worker-fixture-results/1792734533962744800/RESULT.json` binds the initial
implementation test. Against the retained 128 native parent chains of
`temp/runs/ai-portal-shadow-20261023/1792733740422002600`, polygon sequences
matching increase from the prior portal model's 87 to 127; 40 improve and none
regress. All 128 final costs are near within the existing tolerance, maximum
absolute difference 0.0000499126114. This does not prove native equivalence.

The remaining request is epoch1429. Its path branches after polygon30862:
native uses `61638,22275`, model uses `18109,545`, then both enter65506 and
share the rest. Recomputing the two local candidate f values from the captured
native parent g gives 49.0097883 versus 48.9649972. This is not a local float
tie. Earlier frontier or shared-node update states remain unknown; the exact
cause is unresolved. See `remaining-1429-local.json` in the same result folder.

## Persistent protocol

`worker.exe --serve graph.bin threads` loads one zero-job PASTAR01 graph and
creates a persistent pool of the requested 1..64 threads. READY is one JSON
line: `{"ready":true,"schema":1,"actual_threads":4,"graph_generation":17}`.

Input is binary little endian: u32 payload length, followed by
`JOBS` + u64 batch ID + u64 expected graph generation + u32 count + count*64B
PASTAR01 jobs (`QQII6I4I`). `QUIT` is a four-byte payload in the same frame.
A generation mismatch returns an error JSON line and no result paths; the
process remains available for later valid frames. A different graph requires
a fresh worker process.

Results retain the existing raw request echoes. `finished_tsc/finished_aux`
stamp each completed solve using RDTSCP+LFENCE. `published_tsc/published_aux`
stamp immediately before JSON serialization. Neither is a pipe-receipt or
native-consumer adoption time. Compare cross-process TSC only under the main
controller's clock gates and same-AUX rules.

`test_worker.canonical()` strips completion timestamps when comparing ordered
1/2/4-thread results. `test_service_client.py` exercised the actual asynchronous
controller's Service and Clock, two batches, raw echoes, stamps and clean QUIT;
result `service-fixture-results/1792734653245034600/RESULT.json` passed.
