# 4.9.5 Kit retained-object lifetime correction (source only)

## Confirmed defect, not a claim of the user's sole gameplay cause

`editor.hpp` had a 256-entry `Extras` ledger. `pruneExtras(incomingKit)` only
removed records for that same address when its ID/template/tree changed.
Destroyed Kits at different addresses occupied slots indefinitely until a
`gameLogic.setKit(team=1,slot=0)` reset. `makeExtra` then returned zero for a new
weapon, whereas `directItem` could still return an existing weapon. This gives
a concrete partial-selection failure without reconnecting. No gameplay trace
was supplied to prove this is the sole cause of the reported second-round issue.

The former reset also blindly set ExtraCount to zero. If a native Kit survived
that reset, its extra equipment lost both the eligibility-exclusion and
retirement provenance. An editor/resource generation is not object destruction.

## Narrow correction

- Each created extra retains the existing native Kit identity **proxy cell**,
  not a reference that keeps the Kit alive. The shared identity implementation
  is reused unchanged.
- Before an equipment creation, incoming-Kit prune, or existing editor reset,
  reclaim only records whose retained proxy no longer points to their Kit.
  Historical Kit/item pointers are never read to infer destruction. A live
  object's ID change is deliberately left for the existing current-Kit prune.
- Batch retirement keeps each record until that item succeeds. Mid-batch
  failures retain the remaining records; a failed native retirement of an
  already-detached item is quarantined (reason 36), never blindly retried or
  dereferenced again, and reclaimed only after owner destruction.
- Record deletion releases the proxy reference, including batch retirement;
  failed preparation releases its temporary lease. The 256 live-record ceiling
  is retained; no eviction of live records, every-frame purge, resource reload,
  new engine hook, Python dependency, or shared weapon/ammo change was added.
- Editor reset retains still-live provenance. `knownExtra` requires exact
  canonical owner, object ID/template/tree, and item ID/template. Current
  selected-item and policy admission checks remain unchanged.

## Native evidence

Read-only `work/inputs/stock-bf2-150.gz`, SHA256 after decompression:
`2f08d8fced27d8512fc0d0681c33a0eb066947af08d156b191744cc89f4ac257`.
Kit vtable `008E5FB0+18` points to canonical proxy Get `00720890`.
That routine returns/increments the proxy reference. Destruction at
`007207B0` and `00720819` writes zero to proxy+4 and drops the object's own
reference independently of retained clients. The regression pins these bytes;
it never executes the stock image.

## Directory / resource / player review

`CustomKitP349ObserveKit` still owns the setKit-based directory generation.
A missing round increment alone is not proof of stale template application:
normal editor opening recollects the directory using current `refreshKitName`
and `lookupTemplate`, and `resolveChoice` again checks current template name,
type, weapon slot and source container when applying a selection. No retained
old template pointer or previous player's weapon index is applied by that path.
Current live owner proxies, not Python player indexes, key the new cleanup.
Existing native player history boundaries and Python epoch resets are unchanged.
There is no newly guessed generic round or object-destruction hook.

## Offline validation

Run `python tests-kit-round495/test_extra_lifetime.py`.
The fixture mechanically extracts production `makeExtra`, `knownExtra`,
`ResetEditor`, cleanup helpers and all four `NativeIdentityCell` functions.
Only native calls and engine-memory reads are explicit doubles (host uintptr_t,
not a final x86/MSVC artifact). It covers five consecutive rounds with 80 new
Kits each, destruction/disconnect, same address and ID reuse, live object ID
change, weapon-ID reuse, distinct same-Kit inventory ordinals, reset/resource
-generation survival, failed capture/policy reference balance, and full live
capacity without evicting owners. A no-cleanup mutation fails the consecutive
round creation test; the corrected production logic passes 63,953 assertions. Mid-batch second-item
detach failure/retry and uncertain retirement also pass, including proof of no
duplicate native map erasure/retirement and no read of a destroyed item.

Related checks passed: slot/catalog native fixture (370), Bot receive/selector
fixture (180), Traveler preparation (22,764 assertions / 157 scenarios), Traveler
runner (8 tests), Bot history (3), Python/native bridge contract (15).
Traveler/holster integration was attempted: baseline reproduced as expected,
but its current fixture does not supply GenericHolsterEquipmentContext,
TravelerHistory or TravelerSelectedTargets required by newer production headers;
the fixed integration stage did not compile and is NOT counted as a pass. Two old fixture extractors needed their
missing production selection-history declarations/current Player-key boundary
updated; these are test-only repairs, not gameplay behavior changes.

No product EXE was built, no game was deployed or run. Final Windows linking,
ABI validation and same-map/next-map in-game reproduction remain unverified.
