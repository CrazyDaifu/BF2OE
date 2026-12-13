# P1 persistent geometric candidate shadow

Build with `build.cmd` (VS18 x86, `/O2 /W4 /WX`). Outputs `ai_shadow_host_p1.exe` and `candidate_worker.exe` beside it. Algorithm dependency: `../ai-spatial-candidates-20261020`; snapshot/oracle dependency: `../ai-spatial-service-20261020`. P0 source is not modified.

CLI: `ai_shadow_host_p1 thread|process max_age_ms`. Binary stdin uses the existing `B2LIVE01` version1 header and batch/row layout. JSON scope is `EXTERNAL_AI_CANDIDATE_SHADOW_HOST`. Only geometry and product observation tokens cross the boundary. A query group is not a decoded native faction.

`CandidateService` has one shared slot. Submission/take never wait; busy input is dropped by the host caller. Shutdown happens outside callbacks. The process child starts suspended, joins a kill-on-close Job owned by the host, then resumes. Thread/process worker builds a fixed, trivially copyable candidate set with margin8; no engine interface is called.

Every ready candidate is checked against retained submitted metadata/identities and an independent expanded88-radius all-pairs bit oracle (including unused bits). `same_batch_oracle:true` means that check actually passed. Eligible same-epoch results are refined against the current observation, allowing changed positions/membership; `current_observed_oracle:true` means the refined result exactly matched the independent existing all-pairs `aispatial::brute(current)`.

Age checks use host QPC receipt age; Python's live producer/controller must separately enforce actual capture age. Expired/cross-epoch results are discarded. `RefinedDiagnostic` is current copied-observation geometry, not native world eligibility or permission to issue actions. No BF2 process, deployment, or AI cost replacement occurs here.

Tick counters include worker candidates/distance tests and host distance tests/bounds/repairs/fallback queries. Wall timings separate worker build, host refine, current brute oracle and candidate oracle. Oracles are intentionally additional validation work, not production offload cost. Refinement may cost more than direct brute even when it reduces exact-distance tests.

`python -B test_host.py` passed 14 moving-geometry pipe batches in each thread/process mode, with current oracle matches, an expired result and cross-epoch rejection. This fixture is not the historical600-batch replay or current BF2 runtime evidence. EOF abandons pending work and shuts down; it does not wait for a final result.
