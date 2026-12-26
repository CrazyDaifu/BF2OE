# BF2OE HUD corrective backend — 4.9.7 R7

Current architecture, changes and remaining takeover work are recorded in
`../../../docs/HUD_UNIFIED_R7_20261028.md`. Earlier delta notes describe their
historical experiments; use current production source and that entry point.

## Live flow

The product uses protocol 6 and transaction ABI 3. Eight hooks observe GUI entry
and exit, the native draw, fast/slow vertex generation, upload, and Split entry
and exit. Admission follows the current generation through source geometry,
upload, actual stream, viewport and final draw. No resource-name or FX-file
profile grants drawing authority.

Tick, ordinary GUI quad, complete compatible fast-quad batches and observed Map
batches have separate admission rules. Fullscreen/overscan geometry retains its
coverage policy. Unsupported/mixed batches keep the native draw. The bounded
group-edge mechanism inherits one temporary parent rectangle across a proven
subtree; it does not infer arbitrary MOD layout semantics.

For an admitted draw, POSITION writes in the original shader are redirected and
the final position is rebuilt from original input using the current coordinate
policy. UV, color and pixel shader effects remain authored. Native 800x600 source
projection and the mode-1 layout hooks must stay inactive for this backend.
Host applies the two finite reference group/map CALLs separately and pairs their
actual bytes with this component.

## Program cache and state ownership

One fixed eight-entry LRU owns original VS identities by COM reference, captured
programs, structural diagnostics and lazy derived shaders. Inspection and draw
share it. Hot hits do not call GetFunction or compare program words. The cache
does not retain draw admission, geometry, matrices, targets or upload tickets.

Only the serialized owning render callback creates/releases COM. Every draw
still reads its current mutable protection state, saves the four constants and
VS, submits at most once, and restores. A failed submitted draw is never retried
through native fallback. Restoration or unknown driver failures retain the
existing quarantine behavior.

Stop requests a render-owned drain; it stays Busy until state and all references
are released. Even a getter failure that retained only a device reference is
reported live. Known device-lost state allows Release without further Get/Set;
unknown non-OK state does not acknowledge clean. The cache owns no default-pool
render targets, depth surfaces, additional swapchains or stateblocks. Shaders can
survive Reset of the same device; viewport/draw evidence is always reacquired.
DllMain and static destructors do not perform COM cleanup or hot-unload work.

## Coordinates and limits

The native reference and corrective projection/edge policies share
`../../native/widescreen_hud/layout_policy.hpp`. The loader and correction DLL
share renderer checks with the native runtime through
`../../native/action_core/RendererContract.hpp`. Keep the work/ source layout.
`package_source.py` includes both headers.

The output mapping is height-preserving with logical height 600 and width
600*W/H. This shared math is a foundation: runtime input, CPU clipping, scissor,
special UV/PS semantics, group lifetime and all unknown MOD anchors are not yet
fully owned by BF2OE. Do not describe R7 as an arbitrary-shader HUD replacement.

## Validation

`build-tools/test_hud_corrective.py --output <project-temp-directory>` from the
project root compiles/runs coordinate and owned FakeCOM regressions with MSVC
x86. The normal component build runs these along with actual Host Apply,
upgrade/rollback and embedded-resource checks. None starts BF2 or the loader.

Source/FakeCOM/build checks do not prove HUD visuals, FPS, map transitions or
device-reset behavior inside BF2. Those remain user runtime checks.
