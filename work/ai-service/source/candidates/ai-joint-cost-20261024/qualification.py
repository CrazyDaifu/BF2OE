"""Pure result qualification; cleanup success is not a successful AI exercise."""


def qualify(summary, requested_seconds, stopped=False):
    lanes = summary.get('lanes', {})
    done = all(lanes.get(k) and lanes[k].get('passed') for k in ('local', 'cluster'))
    adopted = all(lanes.get(k) and lanes[k].get('adopted', 0) > 0 for k in ('local', 'cluster'))
    overlap = summary.get('formal_overlap_seconds')
    window = overlap is not None and overlap >= max(0, requested_seconds - .1)
    cleanup = all(summary.get('restore_free', {}).get(k) for k in ('local', 'cluster'))
    planned = bool(summary.get('resident') and summary.get('planned_explicit_stop')
        and not summary.get('session_guard'))
    status = ('failed' if summary.get('errors') or not cleanup or not done else
              'stopped' if stopped and not planned else 'passed' if adopted and window else 'insufficient')
    return dict(status=status, cleanup_passed=cleanup, both_lanes_done=done,
                both_lanes_adopted=adopted, full_joint_window=window,
                functional_passed=status == 'passed',
                limitation='Cleanup alone does not establish simultaneous AI adoption or the requested window.')
