# Owned x86 advance timing records

These seven 320-byte images are owned fixture output from R13's executed
production-codegen comparison in
`temp/ai-perf-r13-20261028/native-timing/`. They are not captured game data.
Each contains the 64-byte existing ring header followed by two committed
128-byte logical events. The test maps the event portion to the ordinary
`+0x10000` ring address and uses the production double-read commit reader.

The four local samples cover native, pending skip, successful adopt seam and
actual native-return; the three cluster samples cover native, pending skip
and successful adopt seam. The original native focused fixtures separately
prove register/flags/FX state and original-versus-instrumented behavior.
These saved events exercise the actual host runtime seam and Tracker without
starting a process or reading game memory; they do not establish game CPU cost.
