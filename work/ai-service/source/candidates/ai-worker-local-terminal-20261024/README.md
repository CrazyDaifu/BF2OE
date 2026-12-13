# Local current-snapshot negative-goal worker

This candidate adds one narrow terminal certificate. The accepted local success
model and JOB2/RES1 wire layout remain unchanged. It is not a general failed-search
replacement or a reproduction of the native two-tier frontier.

## Accepted certificate domain

`status=negative_goal`, `terminal_reason=negative_goal`, `terminal_polygon=goal`
is emitted only after the existing input/config/ID/XYZ validation and same-polygon
success branches, with different start/goal, `config2c=config30=0` and a finite
selected goal material cost strictly below zero. There is no search, path or portal
output. Negative zero does not satisfy the predicate. General `blocked`,
`disconnected`, configured alternate-goal and configured-region results remain
distinct and must not be converted to this terminal by the controller.

The result's existing `cost` is the exact owned float widened to double. The new
`Service` parses the owned graph once and adds `goal_material` and `goal_cost_bits`
to a valid certificate without reading live memory or changing the binary layout.
The normal `submit/drain/finish/metrics` interface is preserved.

## Commit requirements

The original game owner must recheck the current request generation, owner,
manager, tree and selected cost identity, true endpoint node IDs, endpoint values,
current goal row material, selected finite-negative cost bits and zero config.
The host graph or worker certificate alone never authorizes writing raw status.
On validated current-state early failure the intended consumer contract writes
only raw status 3, preserving result/containers for the original failure consumer
and matching release. See the companion `ai-local-terminal-20261024` component.

This is an intentional current-state fail-fast policy, matching the cluster
disabled-goal strategy. A material change may make the request reachable later;
the certificate is not a claim about the native request's entire future lifetime.

## Directed validation

`build.cmd` builds PE32/i386 with Large Address Aware. `test_terminal.py` checks
entry ordering, config exclusions, finite cost boundaries, owned material 0 to 1,
four-thread independent jobs, saved real request 25927 and selected saved success
requests against the previous worker. It never accesses a running game. Current
source/binary receipt is exposed by `qualification.require_validation()`.
