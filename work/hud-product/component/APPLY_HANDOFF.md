# Current corrective integration handoff

Read `../../../docs/HUD_UNIFIED_R7_20261028.md` and `README.md` first.

R7 uses one eight-entry COM-identity cache for inspection and lazy derived VS.
Only program data is cached. Every live draw consumes a current upload ticket,
keeps mutable target/protection checks, submits once and restores state.

Ordinary nonfullscreen GUI and compatible fast/Map batches are implemented;
older notes restricting generic support to one fullscreen plane are historical.
Unknown or mixed paths retain native rendering. Fullplane coverage can stretch
internal content; geometry does not establish the texture author's intent.

Full HUD takeover still needs common lifetime, input, clip and material ownership.
Do not enable old mode-1 projection/Split hooks alongside this component.
