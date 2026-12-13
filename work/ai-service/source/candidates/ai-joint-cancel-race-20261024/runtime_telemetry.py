"""Small snapshots of counters already owned by a lane; never reads the game."""
from collections import Counter, deque
import math
from pathlib import Path
import runpy

from telemetry_component import sample_workers
from worker_pool import physical_services

_advance = runpy.run_path(str(Path(__file__).resolve().parent.parent /
    'ai-native-timing-20261028/advance_timing.py'))
AdvanceTiming = _advance['AdvanceTiming']
allocation_identity = _advance['allocation_identity']
_updater = runpy.run_path(str(Path(__file__).resolve().parent.parent /
    'ai-native-timing-20261028/updater_timing.py'))


def initialize_updater_timing(tracker, reader, module):
    # The bridge manifest is already part of the lane's verified execution
    # identity. Missing older metadata means no new observation, never failure.
    try:
        import bridge_support
        metadata = bridge_support.manifest().get('updater_timing')
        tracker.updater_timing = _updater['UpdaterTiming'](reader, module, metadata) if metadata else None
    except Exception:
        tracker.updater_timing = None


def updater_sample(tracker):
    timing = getattr(tracker, 'updater_timing', None)
    return timing.sample() if timing is not None else None


def _disable_advance_timing(tracker, operation, error):
    tracker.advance_timing = None
    tracker.advance_timing_error = dict(schema='existing-advance-timing-v1',
        invalidated='observer_exception', operation=operation,
        errorType=type(error).__name__[:80],
        observation='timing unavailable; original runtime continues; elapsed TSC is not thread CPU')


def initialize_advance_timing(tracker, allocation, lane):
    try:
        identity = allocation_identity(allocation, lane)
        tracker.advance_timing = AdvanceTiming(identity)
        return identity
    except Exception as error:
        _disable_advance_timing(tracker, 'initialize', error)
        return None


def observe_advance_events(tracker, events, identity):
    timing = getattr(tracker, 'advance_timing', None)
    if timing is not None:
        try:
            timing.process(events, identity)
        except Exception as error:
            # Monitoring is never a prerequisite for dispatch or retirement.
            _disable_advance_timing(tracker, 'process', error)


def close_advance_timing(tracker):
    timing = getattr(tracker, 'advance_timing', None)
    if timing is not None:
        try:
            timing.close()
        except Exception as error:
            _disable_advance_timing(tracker, 'close', error)


def advance_sample(tracker):
    timing = getattr(tracker, 'advance_timing', None)
    if timing is not None:
        try:
            return timing.snapshot()
        except Exception as error:
            _disable_advance_timing(tracker, 'snapshot', error)
    return getattr(tracker, 'advance_timing_error', None)


class TimingSamples:
    """Bounded per-batch latency summaries; no worker drain or file I/O."""
    FIELDS = ('workerBatchWall', 'hostSubmitToReply')

    def __init__(self, window=256):
        if type(window) is not int or window < 1:
            raise ValueError('timing sample window must be positive')
        self.samples = {name: deque(maxlen=window) for name in self.FIELDS}
        self.counts = Counter()
        self.totals = Counter()
        self.maxima = Counter()

    def add(self, name, value_us):
        if name not in self.samples or isinstance(value_us, bool):
            return False
        if not isinstance(value_us, (int, float)) or value_us < 0:
            return False
        try:value_us = float(value_us)
        except (OverflowError,ValueError):return False
        if not math.isfinite(value_us):return False
        self.samples[name].append(value_us)
        self.counts[name] += 1
        self.totals[name] += value_us
        self.maxima[name] = max(self.maxima[name], value_us)
        return True

    def snapshot(self):
        result = {}
        for name, values in self.samples.items():
            ordered = sorted(values)
            count = self.counts[name]
            if not count:
                result[name] = dict(count=0, windowCount=0)
                continue
            result[name] = dict(count=count, windowCount=len(ordered),
                meanUs=self.totals[name] / count, maxUs=self.maxima[name],
                windowMedianUs=ordered[(len(ordered)-1)//2],
                windowP95Us=ordered[int((len(ordered)-1)*0.95)],
                windowMaxUs=ordered[-1])
        return result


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
        publisherOperations=p.get('calls', 0),
        publisherCompactReceiptBytes=p.get('compact_receipt_bytes',0),
        publisherFullProofBytes=p.get('full_proof_read_bytes',0))


def local_sample(tracker, publisher, reader, services, state, *, cleanup=None):
    c = publisher.counters
    physical = physical_services(services)
    workers = sample_workers(physical)
    held=tracker.pending_summary()
    return dict(counters=dict(requestsObserved=getattr(tracker,'total_requests',len(tracker.requests)),
        localHeldReady=held['held_ready'],localHeldSkips=held['held_skip'],localHeldFaults=held['fault_counts'],
        localHeldRequests=held['actual_held_requests'],localActiveHeld=held['active_held'],
        dispatched=tracker.counters['dispatched'], replies=tracker.counters['replies'],
        published=c['published'], successAdopted=c['adopted'],nativeRetiredUnused=c['native_retired_unused'],
        nativeFallbackReturned=c['native_fallback_returned'],
        nativeSearchBypassed=c['adopted']+c['terminal_adopted'],
        inactiveBeforePublish=c['inactive_or_already_advanced'],
        proofRejected=max(0, sum(publisher.rejections.values())-c['native_retired_unused']),
        planRejected=c['plan_rejected'],
        notAdopted=max(0, c['harvested']-c['adopted']-c['terminal_adopted']),
        successOutput=c['output_verified']+c['consume_witnessed'], successReleased=c['released'],
        terminalAdopted=c['terminal_adopted'], terminalConsumed=c['terminal_consumed'],
        terminalReleased=c['terminal_released'], successfulNodes=c['adopted_nodes'],
        publishedAwaitingProof=len(publisher.slots),
        workerPendingBatches=sum(s.metrics()['pending_batches'] for s in physical),
        slotReuses=c['slot_reuses']), workers=workers,
        rejections=dict(publisher.rejections),
        timingUs=tracker.timing.snapshot(),
        controllerStages=tracker.controller_timing.snapshot() if hasattr(tracker,'controller_timing') else None,
        advanceTiming=advance_sample(tracker),
        updaterTiming=updater_sample(tracker),
        missedRingEvents=state.get('logical_missed', state.get('missed', 0)),
        transport=transport_sample(reader, publisher.connection), cleanupConfirmed=cleanup)


class ClusterCounters:
    """Account only proofs that have passed the existing mailbox verifier."""
    def __init__(self):
        self.counts = Counter()
        self.rejections = Counter()
        self.slots = Counter()
        self.terminal_types = {1:Counter(),2:Counter()}

    def published(self, slot):
        self.counts['published'] += 1
        if self.slots[slot]:
            self.counts['slotReuses'] += 1
        self.slots[slot] += 1

    def proof(self, value):
        if value.get('result_kind')==3:
            self.counts['nativeFallbackReturned']+=int(value.get('native_return_accepted',False))
            self.counts['nativeReturnDuplicates']+=int(value.get('native_return_duplicate',False))
            if not value.get('native_returned'):
                self.counts['nativeReturnRejected']+=1
                self.rejections[str(value['reject_reason'])]+=1
            return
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
            kind=value['result_kind'];self.terminal_types[kind]['adopted']+=1
            self.terminal_types[kind]['consumed']+=value['terminal_consumed'];self.terminal_types[kind]['released']+=value['released']

    def sample(self, tracker, reader, connection, services, pending, state, *, cleanup=None):
        physical = physical_services(services)
        counters = {name: self.counts[name] for name in (
            'published', 'successAdopted', 'successOutput', 'successReleased',
            'terminalAdopted', 'terminalConsumed', 'terminalReleased',
            'successfulNodes', 'slotReuses','cutTerminalAdopted','disabledGoalAdopted',
            'nativeFallbackReturned','nativeReturnDuplicates','nativeReturnRejected')}
        counters.update(requestsObserved=tracker.total_requests,
            dispatched=tracker.counts['dispatched'], replies=tracker.counts['replies'],
            nativeRetiredUnused=0,
            nativeSearchBypassed=self.counts['successAdopted']+self.counts['terminalAdopted'],
            inactiveBeforePublish=tracker.counts['late_reply'],
            proofRejected=sum(self.rejections.values()),
            planRejected=tracker.counts['packet_rejected'],
            notAdopted=sum(self.rejections.values()),
            publishedAwaitingProof=len(pending),
            workerPendingBatches=sum(s.metrics()['pending_batches'] for s in physical))
        return dict(counters=counters, workers=sample_workers(physical),
            rejections=dict(self.rejections),
            timingUs=tracker.timing.snapshot(),
            controllerStages=tracker.controller_timing.snapshot() if hasattr(tracker,'controller_timing') else None,
            advanceTiming=advance_sample(tracker),
            missedRingEvents=state.get('logical_missed', state.get('missed', 0)),
            transport=transport_sample(reader, connection), cleanupConfirmed=cleanup)
