"""Bounded host-only idle backoff. In-flight work keeps the original 1ms poll.

This does not sleep on a game thread, alter request eligibility, or own STOP.
An arrival during the longest idle sleep can be discovered up to 3ms later
than the old fixed 1ms sleep, excluding ordinary scheduler delays.
"""
from worker_pool import physical_services


class IdlePoll:
    def __init__(self):
        self._next = .001

    def delay(self, *, active=False, stopping=False):
        if active or stopping:
            self._next = .001
            return .001
        delay = self._next
        self._next = min(.004, 2 * delay)
        return delay


def has_work(tracker, services, *, publisher=None, pending=None, state=None):
    """Conservative test after the existing drain, publish and retirement work.

    A current held owner stays busy through retirement. Non-current external
    work remains covered by existing attempts, publication and worker queues.
    Historical request/archive rows are never traversed just to choose sleep.
    Unknown tracker/service shapes keep the old poll interval.
    """
    if (not isinstance(state, dict) or state.get('closed') or state.get('waiting_header')
            or 'next_seq' not in state or 'counter_extended' not in state):
        return True
    if state.get('next_seq', 1) <= state.get('counter_extended', 0):
        return True
    if pending:
        return True
    if publisher is not None:
        for name in ('pending', 'slots', 'return_waits', 'new_proofs'):
            if not hasattr(publisher, name) or getattr(publisher, name):
                return True
    for name in ('batches', 'attempts', 'new_replies', 'new_request_ids'):
        if getattr(tracker, name, None):
            return True
    active = getattr(tracker, 'active', None)
    if not isinstance(active, dict):
        return True
    for request in active.values():
        if not isinstance(request, dict):
            return True
        if (not request.get('retired') and
                ('ready_event' not in request or request.get('async_held') is not False)):
            return True
    for endpoint in services.values():
        if hasattr(endpoint, 'pool'):
            # Completed physical replies can already be routed but not yet
            # received by the tracker. Keep their logical output queue busy.
            if endpoint.sent != endpoint.completed or not endpoint.outputs.empty():
                return True
    for service in physical_services(services):
        # Tracker attempts cover the decode-to-output enqueue interval too.
        # These public counters/queues add independent checks without taking
        # the worker transport's private mutex on every idle poll.
        if (not hasattr(service, 'sent') or not hasattr(service, 'completed')
                or service.sent != service.completed):
            return True
        for name in ('inputs', 'outputs', 'errors'):
            queue = getattr(service, name, None)
            if queue is None or not queue.empty():
                return True
    return False
