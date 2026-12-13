# Minimal external-observation producer core

`minimal_producer.py` has no process opening, supported identity registry, or live launcher. It accepts an injected bounded Reader and caller-selected Layout. Runtime use additionally requires the upper layer to establish actual loaded identity/profile gates; a caller boolean is not proof of those checks. EXE2907 is not approved here.

Reads only roster, BotMain/adapter/Player identity chain, index/team, controlled-object cache and position. Plan/order/Fire/A0 are not read. Position uses the existing flags/getter/cache rules; all chain fields and position are rechecked. Whole-slot-array changes reject the batch even if vector bounds stay unchanged. These checks do not exclude native ABA or create an atomic engine snapshot.

Output is raw observation input for the existing snapshot adapter. `producer_rejected` separately reports minimal-reader rejections; normalization may add its own counts and must not erase the former in a future telemetry bridge. A `source_key` identifies an observed chain and is not a lifetime/generation. No engine results are applied.

Verification: `python -B -m unittest -v test_minimal_producer.py`. Ten fixture tests cover normal and changing chains, roster mutation, capacity, position rules, absent upper-layer runtime gate, no plan/order/Fire/A0 reads and compatibility with the existing normalizer. This is fixture evidence, not current runtime capture or profile acceptance.

## Current raw spatial profiles

`read_raw_frame(...)` is a separate current-profile API. It does not decode Player index/team candidate offsets. `team_raw` (including values outside 1/2) and the independent roster/controlled holder chains stay in host diagnostics. The caller still establishes exact PE/live signatures before invoking it.

`raw_normalize.normalize` checks the two exact raw profile/hash pairs `BF2-2907+STOCK-4F56` and `BF2-2907+V022-E896` and producer gate declaration. It emits constant worker query group 1, with `unclassified_xz_proximity_no_team_semantics`; this is not native faction membership. Host `raw_fields` and producer rejection counts must be retained by the stream bridge or original raw archive. Untrusted JSON cannot establish runtime identity by claiming gates passed.

`python -B -m unittest -v test_minimal_producer.py test_raw_producer.py` passes 14 tests: original ten plus four targeted raw-profile tests. No actual RPM sampling was performed for these changes.
