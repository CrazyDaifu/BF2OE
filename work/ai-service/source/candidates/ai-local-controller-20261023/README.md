# Local controller lifecycle hardening

Library candidate for the new joint lifecycle launcher. No game discovery, deployment, payload, worker algorithm, or native owner changes in this directory.

## Wiring

1. Insert this directory ahead of `ai-path-expanded-20261023` on `sys.path`, then import `run`. Run the existing base `run.native.require_validation()` before substituting its native owner, as the prior joint launcher does. That gate still concerns the base payload/owner/fixtures only; it does not qualify these new Python sources.
2. Bind `run.native.NATIVE` and `publisher.HERE` to the same existing joint local owner executable/directory after the base gate. The new joint gate must independently bind `run.py`, `publisher.py`, and `service.py` from this directory and the actual owner/capture child.
3. Keep worker asset selection on `run.HERE` (the expanded BASE directory), not this library directory. `run.CANDIDATE` is this directory. Snapshot, warmup, geometry, mailbox, and algorithm remain the base implementation.
4. `run.live_phase`, `run.Publisher`, `run.plan_module`, `run.Service`, `run.Clock` retain the old API. Provide the joint capture child through the existing `command` argument.
5. This directory's `run.py` command-line entry is disabled: there is no independently qualified standalone live launcher. Use the new joint execution gate.

## Changes

- Publisher constructor closes its stderr handle even if Popen fails. READY/malformed/EOF failures terminate and reap transport.
- Timeout, response identity mismatch, or pipe write failure marks the stream uncertain. Later calls, including DONE, cannot consume a stale reply.
- On controller exception, a separate native `--request-stop` channel asks the owner to stop early. Healthy publisher finishes normally; uncertain transport is terminated and reaped before standalone `--publisher-done` obtains the exclusive publisher lease. Original exception escapes; cleanup failures are recorded separately.
- Worker constructor timeout/READY mismatch/parser failure aborts and reaps the subprocess and pipe threads. Worker finish failures also terminate/reap. A bounded 64 KiB stderr tail is drained while the worker runs to prevent stderr pipe backpressure.
- Packet/proof files close during abort. No uncertain packet is retried or republished.

## Verification

Actual artificial V022 host, owned snapshot, existing native joint local capture/publisher and two-thread worker:

- `controller-error-results/1792763464722783500-6316/RESULT.json`: constructor_failure, response_mismatch, response_timeout, publisher_popen_failure. All four preserved the injected error, requested early STOP, confirmed original hook bytes, restored/freed, kept the host alive after cleanup, then host exit 0 with all wrong_* counters zero. Each actual capture stopped below 2 seconds of the requested 3 seconds.
- `integration-results/1792763521842134500-4408/RESULT.json`: normal 50 publications/adoptions/native outputs/matched releases, 48 slot reuses; complete final ring drain and cleanup. All wrong_* counters zero.
- `service-error-results/1792763505462741100/RESULT.json`: real subprocess READY timeout, READY mismatch, malformed stdout, 200 KiB stderr backpressure, nonzero finish exit, Popen failure. All six passed; started child processes were reaped. The test shortened READY timeout to 0.2 s only inside the test.

The normal integration receipt's `candidate_identity` is the unchanged payload/mailbox/native-owner identity, not a signature of these Python files. The joint launcher is responsible for its new full execution identity. Moving the explicit joint-owner assignment from library initialization into these test callers retained the tested runtime owner; normal and error execution paths otherwise unchanged.

## Remaining boundaries

These are artificial controller/transport tests, not gameplay or FPS acceptance. Process death, game map/content epochs, arbitrary busy native instruction retirement and external hard kills remain governed by the native owner rules. If STOP/DONE or restoration cannot be confirmed, the candidate reports retained hooks/private allocation rather than freeing uncertain state. No watcher for total Python host crash is implemented here; that belongs to the joint supervisor/lane lifecycle work. The former published or gameplay-tested source directories were not edited.
