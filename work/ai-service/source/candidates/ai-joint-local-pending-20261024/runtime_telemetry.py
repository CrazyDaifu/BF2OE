"""Small snapshots of counters already owned by a lane; never reads the game."""
from collections import Counter

from telemetry_component import sample_workers


def transport_sample(reader, connection):
    r = getattr(reader, 'metrics', {})
    p = connection.metrics if connection is not None else {}
    return dict(engineRemoteReadCalls=r.get('remote_read_calls', 0),
        engineRemoteRequestedBytes=r.get('remote_read_requested_bytes', 0),
        controllerSharedReadCalls=r.get('shared_read_calls', 0),
        controllerSharedReadBytes=r.get('shared_read_bytes', 0),
        publisherRemoteReadCalls=p.get('remote_read_calls', 0),
        publisherRemoteWriteCalls=p.get('remote_write_calls', 0),
        publisherSharedReadBytes=p.get('shared_read_bytes', 0),
        publisherSharedWriteBytes=p.get('shared_write_bytes', 0),
        publisherLockAcquisitions=p.get('operation_mutex_acquired', 0),
        publisherLockReleases=p.get('operation_mutex_released', 0),
        publisherOperationBatches=p.get('batches', 0),
        publisherOperations=p.get('calls', 0))


def local_sample(tracker, publisher, reader, services, state, *, cleanup=None):
    c = publisher.counters
    workers = sample_workers(services.values())
    held=tracker.pending_summary()
    return dict(counters=dict(requestsObserved=len(tracker.requests),
        localHeldReady=held['held_ready'],localHeldSkips=held['held_skip'],localHeldFaults=held['fault_counts'],
        localHeldRequests=held['actual_held_requests'],localActiveHeld=held['active_held'],
        dispatched=tracker.counters['dispatched'], replies=tracker.counters['replies'],
        published=c['published'], successAdopted=c['adopted'],
        successOutput=c['output_verified'], successReleased=c['released'],
        terminalAdopted=c['terminal_adopted'], terminalConsumed=c['terminal_consumed'],
        terminalReleased=c['terminal_released'], successfulNodes=c['adopted_nodes'],
        publishedAwaitingProof=len(publisher.slots),
        workerPendingBatches=sum(s.metrics()['pending_batches'] for s in services.values()),
        slotReuses=c['slot_reuses']), workers=workers,
        rejections=dict(publisher.rejections),
        missedRingEvents=state.get('logical_missed', state.get('missed', 0)),
        transport=transport_sample(reader, publisher.connection), cleanupConfirmed=cleanup)


class ClusterCounters:
    """Account only proofs that have passed the existing mailbox verifier."""
    def __init__(self):
        self.counts = Counter()
        self.rejections = Counter()
        self.slots = Counter()

    def published(self, slot):
        self.counts['published'] += 1
        if self.slots[slot]:
            self.counts['slotReuses'] += 1
        self.slots[slot] += 1

    def proof(self, value):
        if not value['adopted']:
            self.rejections[str(value['reject_reason'])] += 1
            return
        if value['result_kind'] == 0:
            self.counts['successAdopted'] += 1
            self.counts['successOutput'] += value['consumed']
            self.counts['successReleased'] += value['released']
            self.counts['successfulNodes'] += value['node_count']
        else:
            self.counts['terminalAdopted'] += 1
            if value['result_kind']==2:self.counts['cutTerminalAdopted'] += 1
            elif value['result_kind']==1:self.counts['disabledGoalAdopted'] += 1
            else:raise ValueError('unknown verified cluster result kind')
            self.counts['terminalConsumed'] += value['terminal_consumed']
            self.counts['terminalReleased'] += value['released']

    def sample(self, tracker, reader, connection, services, pending, state, *, cleanup=None):
        counters = {name: self.counts[name] for name in (
            'published', 'successAdopted', 'successOutput', 'successReleased',
            'terminalAdopted', 'terminalConsumed', 'terminalReleased',
            'successfulNodes', 'slotReuses','cutTerminalAdopted','disabledGoalAdopted')}
        counters.update(requestsObserved=len(tracker.requests),
            dispatched=tracker.counts['dispatched'], replies=tracker.counts['replies'],
            publishedAwaitingProof=len(pending),
            workerPendingBatches=sum(s.metrics()['pending_batches'] for s in services.values()))
        return dict(counters=counters, workers=sample_workers(services.values()),
            rejections=dict(self.rejections),
            missedRingEvents=state.get('logical_missed', state.get('missed', 0)),
            transport=transport_sample(reader, connection), cleanupConfirmed=cleanup)
