# Asynchronous geometry candidate superset — 2026-10-20

## Scope and files

Independent x86 C++17 algorithm candidate. No native hooks, behavior writes, game files, networking or engine ownership. This directory reuses the pure DTO definitions from `../ai-spatial-service-20261020/spatial_types.h` and leaves the previous service/consumer interfaces unchanged.

`spatial_candidates.h/.cpp` implements candidate construction and current-observation refinement. `tests.cpp` compares every complete result with the independently compiled previous `aispatial::brute` oracle. `build.cmd` builds with `/W4 /WX` and executes tests. `TEST_RESULTS.json` records 330 passing fixture/random cases. This is offline evidence; it does not prove native CPU migration or gameplay acceptance.

## Interface

```cpp
Stats workerStats;
CandidateSet candidate = build(submitted, 8.0, &workerStats);
Refined answer = refine(submitted, candidate, current);
```

Namespaces are `aicandidates` for algorithm and `aispatial` for shared Snapshot/Result DTOs. `CandidateSet` is 25,672 bytes in the tested x86 build, trivially copyable, with no pointers or dynamic storage. It supports 1,024 entities and 128 diagnostic queries, storing one 1,024-bit candidate mask for every submitted query. `Refined` returns output, statistics and `Outcome` (`Refined`, `BruteFallback`, `InvalidCurrent`).

The caller retains the **exact original submitted Snapshot**, including coordinates. Candidate metadata binds service session, epoch, sequence, scene revision, local creation QPC, source scope, original capture timestamps, counts and ordered product identity lists. The masks must come from this trusted algorithm; identity/header checks do not cryptographically authenticate masks or prove the retained coordinates were not modified.

Entity identity is `(id, observation_token)`, strictly a product observation identity. Tokens are not native object generations or proof of native lifetime. `included` and `candidate_flag` preserve diagnostic producer semantics, not native alive/eligibility claims. Duplicate identities and invalid coordinates are rejected. Candidate geometry deliberately includes submitted rows regardless of inclusion/team labels, so current label changes cannot cause omissions.

## Why old candidates can safely exclude current pairs

Let radius be `R=80`, explicit product margin be `m` (the example is 8 world units), old query/entity positions be `q0/e0`, and current observed positions be `q1/e1`.

Worker sets a bit for every old pair within `R+m`. On the host:

- Map current query/entity product identities to their submitted identities.
- Precompute each continuous entity's displacement `de=|e1-e0|` once.
- Compute each continuous query displacement `dq=|q1-q0|` once.
- A set bit receives exact current distance evaluation.
- A clear bit can be skipped only when `dq+de <= m`.
- Otherwise the pair receives exact current evaluation (`repair`).

For a clear bit, `|e0-q0| > R+m`. By the triangle inequality,

`|e1-q1| >= |e0-q0| - de - dq > R`.

Thus a skipped pair cannot be a current radius-R neighbor. New entity identities have no old bound and are evaluated directly. Disappeared entities are absent from the current collection. New query identities and queries moving farther than margin use a whole-query current all-pairs fallback. Reordered rows map by product identity; nearest output indices and equal-distance tie breaks use **current** indices. Self-exclusion uses the current product identity pair.

Floating boundaries are conservative: build radius and its square are rounded outward with `nextafter`; nonzero `hypot` displacements and their sum are rounded upward. This can produce extra evaluations rather than intentional exclusion at an uncertain boundary. Zero-margin behavior is conservative and may repair all clear-bit pairs.

If candidate binding, retained input validity, service session or epoch cannot be reused, the algorithm falls back to a full scan of the current observed collection. Current invalid input returns `InvalidCurrent`. Scene/sequence changes are allowed in this **new** geometry algorithm because outputs are recomputed from current observations; this does not relax the previous ShadowConsumer snapshot-equality policy.

The no-omission statement concerns the supplied **current observed collection only**. It does not claim those observations are a complete game world, fresh at engine execution time, or safe for engine object access. Hidden changes between samples remain outside this model.

## Cost accounting

The first implementation intentionally has a straightforward worker `O(B*N)` build. It does not claim a faster worker geometry algorithm. Candidate bitsets move this reusable work into a potential worker, while the host still performs:

- bounded hash identity validation/mapping (power-of-two active capacity based on actual count; only active key slots are cleared);
- `O(N+B)` displacement magnitudes;
- worst-case `O(B*N)` cheap bit/bound checks for repair queries; qualifying fast-bound queries instead visit submitted mask words/set bits and new identities;
- exact current distance tests for set candidates, repairs, new identities or whole-query fallback.

So fewer exact distance evaluations do **not** imply lower total host CPU. Hash setup, validation, displacement/hypot, masks and transport can outweigh a simple current all-pairs loop. A moving far entity can prevent the global fast bound, but is then repaired individually by the existing per-entity route rather than forcing every query to fall back. A fast/new query deliberately falls back instead of forcing misleading reuse.

`Stats` records identity probes, displacement calculations, bounds checked, candidate evaluations, exact distance tests, safely skipped pairs, repairs, new-identity pairs and fallback query counts. Nanosecond measurements cover validation, mapping, entity displacement and the query phase (including query lookup/displacement/bounds/exact tests), plus complete worker build. All these costs must remain in real-replay comparisons. The fallback query timing includes its direct scan and validation; statistics are diagnostic work accounting, not a native profiler.

## Tests

Coverage includes R and R+margin boundaries, equal-distance tie ordering, combined displacement bounds, margin crossing repair, excluded-self identity, current entity/query reordering, observation token replacement, new/disappeared rows, current inclusion/team/label changes, large coordinates, empty collections, new/fast query fallback, session/epoch/batch mismatch, invalid margin, duplicate identity rejection and 300 deterministic randomized moving observations.

Each valid refinement is compared in every output field with independent current all-pairs results, including nearest identity/index/distance. Native pointer validity, live observation consistency, IPC scheduling and BF2 behavior are not tested here.


## One measured-negative optimization attempt

The initial 600-frame native replay was correct but slower than the independent current brute baseline (host refine median approximately 209.8 us versus 120.7 us on the reported dense 107-row observation workload). This motivated one bounded optimization, not a native performance claim:

1. Construct `old-index -> current-index`, a list of new current product identities, and the maximum continuous-entity displacement `maxDe` in the existing linear mapping/displacement passes.
2. For a continuous query, conservatively round `dq+maxDe` upward. When this bound is within margin, every continuous entity satisfies the same no-omission proof. Iterate only the submitted candidate mask's set bits, map each to current index, ignore disappeared rows, and evaluate usable current rows; evaluate all new identities separately.
3. If the aggregate bound fails, retain the existing per-entity bound/repair route. New/fast queries retain whole-query fallback.
4. Use an index active capacity proportional to actual count, clearing only active keys. Values are read only after a key was inserted.

For the fast route, every omitted old clear-bit continuous pair is safe because its individual `de <= maxDe`; new identities have no such guarantee and are always tested. Geometry, team, inclusion, candidate labels and tie-breaking are still taken from the **current** row. Reordering does not change tie semantics because `consider` receives the mapped current index. `skipped` counts omitted eligible current pairs without counting self pairs; it is not presented as exact-distance work performed.

`fast_bound_queries` counts qualifying queries; `direct_candidate_visits` counts every set bit visited, including bits mapping to disappeared or excluded rows. `distance_tested` still counts only exact current pair distance evaluations. Existing `bounds_checked` remains the number of per-pair repair-route bound checks, so a fast-bound query can correctly have zero such checks. Existing 330 tests still pass, with static-path assertions proving actual direct-mask execution (16 fast queries / 45 bit visits in that synthetic run). Actual overall improvement must be measured by relinking both process worker and host and replaying the same source; reducing pair checks alone is not proof of a speedup.
