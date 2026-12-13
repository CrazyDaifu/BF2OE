# Cluster worker bounded cut candidate

This candidate preserves the previous cluster A* model and adds a separate
over-approximate connectivity calculation only after that model returns
`disconnected`. It does not treat arbitrary model exhaustion as native failure.

For each reached cluster, every selected outgoing portal destination is a
potential edge. The calculation ignores weights, reverse matching, parents and
frontier ordering; it only filters destinations whose request-owned enabled
truth value is zero. A certificate exists only when this superset closure
contains the original start and excludes the distinct, enabled goal. Invalid
destinations or selected spans, more than 8192 clusters or 65536 enumerated
edges cannot produce a certificate. These limits do not narrow successful search.

`unreachable_cut` returns `cut_node_count`, `cut_member_count`, `cut_edge_count`
and `cut_bitmap_hex`. The bitmap has exactly `ceil(node_count/8)` bytes, cluster
`i` is bit `i % 8` in byte `i // 8`, and unused high bits are zero. Edge count is
the sum of reached row degrees, including `FFFF` portals. There is no successful
path or fabricated node chain. Other statuses carry zero counts and empty hex.

CLJ2 requests are unchanged. RES5 carries and validates actual wire echoes of
request/generation/revision, start/goal/XYZ/selector/limits and the whole enabled
overlay. Answer JSON retains the previous API without duplicating the overlay;
the service checks its wire echo against its copied pending request. The worker
pool accepts 1–4 compute threads and receives only owned value inputs.

The bitmap is a proposed proof, not permission to write raw3. The original owner
must validate the exact current request/lifetime, graph descriptors and bounded
closure against current destination/enabled values; enabled changes need the
existing revision refresh contract. Native consumption/release is qualified by
the separate owner/host components. This worker receipt is offline evidence only.

Build with `build.cmd`, then run `test_cut.py` with Python. The current receipt
and `REAL_CASES.json` are linked by `VALIDATION_CURRENT.json`. Real request 1807
has 1959 graph nodes, 1943 closure members and 7633 enumerated edges. Enabling
cluster 357 produces a successful path and no cut. The directed checks also
retain model `disconnected` for connected potential graphs with negative weights
or missing reverse portals, preserve five captured successful results and one
captured disabled-goal result, and cover mixed-thread isolation and bounds.
