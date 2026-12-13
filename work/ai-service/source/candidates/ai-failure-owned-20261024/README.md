# Offline local failure coverage

This component adds no runtime hooks, game memory access or failure adoption.
Its reusable entry is `failure_summarize.summarize(requests, events)`, taking the
decoded committed local `STREAM_REQUESTS.json`/`STREAM_EVENTS.json` arrays and
returning a JSON-ready dictionary without modifying those arrays.

Call `qualification.require_validation()` before use. Run
`test_failure_summarize.py` with ordinary Python to refresh the nine focused
identity/status checks after changes. The current receipt binds both source
files. It does not depend on pefile, capstone or unicorn.

`test_original_failure.py` is a separate bounded original-x86 diagnostic fixture
using the installed Python with those packages. Its evidence and limitations
are in `research/ai-failure-owned-20261024/REPORT.md`. It does not qualify any new
live failure writes.
