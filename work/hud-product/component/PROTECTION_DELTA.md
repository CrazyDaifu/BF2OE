# First-release write/target protection boundary (protocol 6)

Independent new copy of frozen79 corrective package. No original source or product
wiring is modified. Default OFF, explicitly selected at install. Scope is narrower
than generic ordinary-Quad correction; no whole-engine isolation claim is made.

## Required on EVERY corrective draw, including native ticks

Manager captures the actual post-Commit state inside the owning render callback,
after TestCooperativeLevel and before creating/binding corrective shader state:
- RT0 canonical `IUnknown` COM identity equals primary swapchain0 backbuffer0.
  Matching dimensions, format, interface pointer, or renderer identity is NOT proof.
- No other supported MRT slot is bound. Only explicit D3DERR_NOTFOUND with null
  output proves no target; unexpected HRESULT/null/contradictory ref rejects.
- `D3DRS_ZWRITEENABLE == FALSE`.
- `D3DRS_STENCILENABLE == FALSE` OR `D3DRS_STENCILWRITEMASK == 0`.

Read-only depth testing remains allowed. No depth/stencil/target states are changed
by this guard. Expected receipt failures fall through to exactly one native draw,
with no corrective shader setters, including after a warmed cache. Device-loss
classification and driver-fault quarantine retain the established stricter safety
behavior; uncertain SEH state is never treated as permission to retry.

Temporary target/swapchain/IUnknown references are released inside this render
callback on all HRESULT exits. MSVC query and individual Release SEH wrappers
attempt remaining cleanup and report DriverFault; a release fault may leave an
unproven reference, so the manager quarantines and cannot claim a clean Stop ACK.
Neither external Stop nor DllMain performs releases.

## Additional generic fullcanvas provenance

EVERY completed production interval must lie inside an actually observed, paired
Native Transform GUI Draw scope. The top observed frame is freshly class-checked
against the native Transform class at every interval, with nonzero entry serial,
healthy same-thread stack. `allObservedGui` is a monotonic AND for the generation;
a manager/controller merely being present does not satisfy it. It never requires
four-tick fields, a single Picture, a resource name, or an unproven singleton.
Native tick authority remains independently strict. Six-plane geometry/coverage/
upload/source/half-pixel and post-Commit protections still apply.

## Explicitly unsupported in this first release

GUI drawn to offscreen targets (even identical-size targets), additional-swapchain
backbuffers, mixed MRT passes, depth writers, stencil writers, and generic batches
with any unobserved/non-GUI interval are NOT corrected. They retain native draws.
Same-primary-backbuffer non-GUI postprocessing cannot qualify merely from globals.
This is a conservative boundary, not full REST/LogDepth/WDM compatibility or visual
acceptance. Fullplane geometry still stretches content inside that plane.

## Tests

Production manager85 + isolated actual-receipt29 strict and ASan/UBSan pass; prior
core/wholebatch/parser and actual-source ASM864 regressions pass. Tests cover both
correction kinds and warmed cache, canonical identity aliases, same-size offscreen,
MRT, depth/stencil writes, read-only positives, unreadable/contradictory API results,
lost no-Get gate, references, absent/mixed GUI scopes and no monotonic washout.
Windows compile-only Reset probe additionally sets a safe harness pass and includes
real offscreen/depth/stencil negative receipt cases. No Windows/game execution here.

## Windows-fixed baseline and merge instructions

Apply to task2's corrective v5 baseline INCLUDING its already approved Windows
build fixes: link `/NOIMPLIB`, and DEF stdcall aliases such as
`HudInstall=_HudInstall@4`. Both fixes are preserved in this delta's full-file
references; the build/DEF changes here only select the new protected artifact
name/protocol. Never revert these fixes to the historical frozen79 file bytes.

Task2 may already have product-binding identity slot edits. Hunk-merge this small
protection delta when a listed target's before-SHA differs; do not wholesale copy
over those edits. `SOURCE_TARGET_MAP.json` maps relative source to target paths,
`SOURCE_MANIFEST.json` identifies supplied file contents, and the patch has been
verified against a disposable copy of the Windows-fixed v5 baseline.
