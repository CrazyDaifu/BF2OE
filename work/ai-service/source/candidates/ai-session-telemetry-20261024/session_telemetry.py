"""Small controller-owned live snapshots. No engine reader or proof oracle.

Each lane owns its JSON file; the supervisor alone owns AI_TELEMETRY.json.
Call emit_due() from the existing control loop. The factory is evaluated only
when due. This module starts no thread, process, worker, or engine scan.
"""
from dataclasses import dataclass
from datetime import datetime, timezone
import json
import math
import os
from pathlib import Path
import time


MAX_BYTES = 64 * 1024
COUNTERS = (
    'requestsObserved', 'dispatched', 'replies', 'published', 'successAdopted',
    'successOutput', 'successReleased', 'terminalAdopted', 'terminalConsumed',
    'terminalReleased', 'successfulNodes', 'publishedAwaitingProof',
    'workerPendingBatches', 'slotReuses', 'nativeFallbackReturned',
    'nativeRetiredUnused', 'nativeSearchBypassed', 'inactiveBeforePublish', 'proofRejected',
    'planRejected', 'notAdopted',
)
CUMULATIVE = frozenset(COUNTERS) - {'publishedAwaitingProof', 'workerPendingBatches'}
LANES = ('local', 'cluster')
TRANSITIONS = {
    'preparing': {'preparing', 'running', 'stopping', 'error'},
    'running': {'running', 'stopping', 'error'},
    'stopping': {'stopping', 'stopped', 'error'},
    'stopped': {'stopped'},
    'error': {'error'},
}


@dataclass(frozen=True)
class PublishResult:
    written: bool
    error: str | None = None


def _integer(value, name, *, positive=False):
    if isinstance(value, bool) or not isinstance(value, int) or value < int(positive):
        raise ValueError(name + ' must be a ' + ('positive' if positive else 'nonnegative') + ' integer')
    return value


def _json_safe(value):
    if isinstance(value, int) and not isinstance(value, bool) and abs(value) > 2**53:
        return str(value)
    if isinstance(value, dict):
        return {str(k): _json_safe(v) for k, v in value.items()}
    if isinstance(value, (list, tuple)):
        return [_json_safe(v) for v in value]
    return value


def _identity(pid, creation_ticks, nonce):
    _integer(pid, 'pid', positive=True)
    ticks = int(creation_ticks)
    _integer(ticks, 'creation_ticks', positive=True)
    if not isinstance(nonce, str) or not nonce or len(nonce) > 200:
        raise ValueError('a nonempty session nonce of at most 200 characters is required')
    return dict(sessionId=f'{pid}-{ticks}-{nonce}', process=dict(pid=pid, creationTicks=str(ticks)))


class _Writer:
    def __init__(self, path, *, clock, interval_seconds):
        if not math.isfinite(interval_seconds) or interval_seconds < 1:
            raise ValueError('live telemetry interval must be at least one second')
        self.path = Path(path)
        self.clock = clock
        self.interval = float(interval_seconds)
        self.last_write = None
        self.last_error = None
        self.sequence = 0

    def due(self):
        return self.last_write is None or self.clock() - self.last_write >= self.interval

    def _write(self, value):
        now = self.clock()
        value = dict(value, sequence=self.sequence + 1,
                     monotonicNs=str(int(now * 1_000_000_000)),
                     emittedUtc=datetime.now(timezone.utc).isoformat())
        raw = (json.dumps(_json_safe(value), ensure_ascii=False, allow_nan=False,
                          separators=(',', ':')) + '\n').encode('utf-8')
        if len(raw) > MAX_BYTES:
            raise ValueError('telemetry JSON exceeds 64 KiB; raw request/proof data is not telemetry')
        temporary = self.path.with_name(self.path.name + '.tmp')
        try:
            self.path.parent.mkdir(parents=True, exist_ok=True)
            temporary.write_bytes(raw)
            os.replace(temporary, self.path)
        except OSError as exc:
            self.last_error = f'{type(exc).__name__}: {exc}'
            # A failed optional monitor write must not enter the computation
            # exception path. The caller receives the actual failure explicitly.
            self.last_write = now
            return PublishResult(False, self.last_error)
        self.sequence += 1
        self.last_write = now
        self.last_error = None
        return PublishResult(True)


def sample_workers(services):
    """Inspect at most two existing Service objects; never call their drain().

    metrics() is the existing local transport counter snapshot. process.poll()
    observes the worker process, not game memory. Counters can advance between
    these fields; this is monitoring, not a transaction or validation proof.
    """
    services = tuple(services)
    if len(services) > 2:
        raise ValueError('each lane supports at most two worker services')
    processes = []
    configured = live = pending = 0
    for service in services:
        ready = service.ready_value or {}
        actual = ready.get('actual_threads')
        _integer(actual, 'worker actual_threads', positive=True)
        metrics = service.metrics()
        batches = _integer(metrics['pending_batches'], 'worker pending_batches')
        code = service.process.poll()
        configured += actual
        live += actual if code is None else 0
        pending += batches
        processes.append(dict(pid=service.process.pid, actualThreads=actual,
                              alive=code is None, exitCode=code,
                              sentBatches=metrics['sent_batches'],
                              completedBatches=metrics['completed_batches'],
                              pendingBatches=batches,
                              quitAcknowledged=metrics['quit_acknowledged']))
    if configured > 2:
        raise ValueError('actual worker thread total exceeds the lane cap of two')
    return dict(configuredThreads=configured, liveThreads=live,
                pendingBatches=pending, processes=processes, observation='service-poll')


class LaneTelemetry(_Writer):
    """One lane writer. Its stage cannot change the supervisor session state."""
    def __init__(self, directory, *, pid, creation_ticks, nonce, lane,
                 clock=time.monotonic, interval_seconds=1.0,source_kind='reference-live'):
        if lane not in LANES:
            raise ValueError('lane must be local or cluster')
        super().__init__(Path(directory) / (lane + '.json'), clock=clock,
                         interval_seconds=interval_seconds)
        self.identity = _identity(pid, creation_ticks, nonce)
        if source_kind not in ('reference-live','product-live'):raise ValueError('live source kind')
        self.source_kind=source_kind
        self.lane = lane
        self.previous_counts = {}

    def emit_due(self, factory, *, force=False):
        if not force and not self.due():
            return PublishResult(False)
        supplied = factory()
        allowed = {'counters', 'workers', 'rejections', 'missedRingEvents',
                   'cleanupConfirmed', 'transport', 'timingUs', 'advanceTiming', 'updaterTiming', 'controllerStages', 'lastProgressAgeSeconds'}
        if set(supplied) - allowed:
            raise ValueError('unknown live lane fields: ' + ','.join(sorted(set(supplied) - allowed)))
        counts = {name: supplied.get('counters', {}).get(name) for name in COUNTERS}
        workers = supplied.get('workers')
        if counts['workerPendingBatches'] is None and workers is not None:
            counts['workerPendingBatches'] = workers['pendingBatches']
        for name, value in counts.items():
            if value is not None:
                _integer(value, name)
                if name in CUMULATIVE and value < self.previous_counts.get(name, 0):
                    raise ValueError('same-session cumulative counter regressed: ' + name)
        rejections = supplied.get('rejections', {})
        for value in rejections.values():
            _integer(value, 'rejection count')
        missed = supplied.get('missedRingEvents')
        if missed is not None:
            _integer(missed, 'missedRingEvents')
        result = self._write(dict(schemaVersion=2, sourceKind=self.source_kind,
            **self.identity, lane=self.lane, counters=counts, workers=workers,
            rejections=rejections, missedRingEvents=missed,
            cleanupConfirmed=supplied.get('cleanupConfirmed'),
            timingUs=supplied.get('timingUs', {}), transport=supplied.get('transport', {}),
            advanceTiming=supplied.get('advanceTiming'),
            updaterTiming=supplied.get('updaterTiming'),
            controllerStages=supplied.get('controllerStages'),
            lastProgressAgeSeconds=supplied.get('lastProgressAgeSeconds')))
        if result.written:
            self.previous_counts.update({k: v for k, v in counts.items() if v is not None})
        return result


class SessionTelemetry(_Writer):
    """Supervisor-owned state plus two bounded local JSON snapshots.

    Only transition() or finalize() changes session state. Missing, stale, or
    foreign lane files remain unknown; they never produce invented zero counts.
    """
    def __init__(self, directory, *, pid, creation_ticks, nonce, configured_threads=4,
                 validation_mode='qualified-full', source_kind='reference-live', clock=time.monotonic,
                 interval_seconds=1.0, stale_seconds=2.5):
        super().__init__(Path(directory) / 'AI_TELEMETRY.json', clock=clock,
                         interval_seconds=interval_seconds)
        _integer(configured_threads, 'configured_threads')
        if configured_threads > 4:
            raise ValueError('joint compute worker thread cap is four')
        if stale_seconds < interval_seconds * 2 or not math.isfinite(stale_seconds):
            raise ValueError('stale threshold must cover at least two sample intervals')
        if validation_mode not in ('qualified-full','debug-full','normal-compact'):raise ValueError('unknown validation mode')
        if source_kind not in ('reference-live','product-live'):raise ValueError('live source kind')
        self.source_kind=source_kind
        self.identity = _identity(pid, creation_ticks, nonce)
        self.directory = Path(directory)
        self.configured_threads = configured_threads
        self.validation_mode = validation_mode
        self.stale_seconds = float(stale_seconds)
        self.state = 'preparing'
        self.reason = 'session_created'
        self.error = None
        self.worker_exit = {}
        self.cleanup_confirmed = {}
        self.finalized = False
        self.started = self.clock()
        self.history = []
        self._remember()

    def _remember(self):
        event = dict(monotonicNs=str(int(self.clock() * 1_000_000_000)),
                     state=self.state, reason=self.reason)
        if self.history and all(self.history[-1][k] == event[k] for k in ('state', 'reason')):
            return
        self.history.append(event)
        del self.history[:-32]

    def transition(self, state, *, reason):
        if state == 'stopped' and not self.finalized:
            raise ValueError('stopped requires finalize() with actual worker/cleanup receipts')
        if state not in TRANSITIONS[self.state]:
            raise ValueError(f'illegal telemetry session transition {self.state} -> {state}')
        self.state, self.reason = state, str(reason)
        if state == 'error':
            self.error = self.reason
        self._remember()
        return self.emit_due(force=True)

    def _lane(self, lane):
        path = self.directory / (lane + '.json')
        try:
            with path.open('rb') as stream:
                raw = stream.read(MAX_BYTES + 1)
            if len(raw) > MAX_BYTES:
                return None, 'oversize', None
            value = json.loads(raw)
            if (value.get('schemaVersion') != 2 or value.get('sourceKind') != self.source_kind
                    or value.get('sessionId') != self.identity['sessionId']
                    or value.get('process') != self.identity['process'] or value.get('lane') != lane):
                return None, 'identity_mismatch', None
            if not isinstance(value.get('sequence'), int) or value['sequence'] < 1:
                return None, 'invalid_sequence', None
            age = self.clock() - int(value['monotonicNs']) / 1_000_000_000
            if not math.isfinite(age) or age < -0.001:
                return None, 'invalid_time', None
            if age > self.stale_seconds:
                # Final real worker/cleanup receipts do not expire simply
                # because a completed session no longer has active writers.
                if not self.finalized:
                    return None, 'stale', age
            if not isinstance(value.get('counters'), dict):
                return None, 'invalid_counters', age
            return value, 'ok', max(0, age)
        except FileNotFoundError:
            return None, 'missing', None
        except (OSError, ValueError, TypeError, KeyError, AttributeError):
            return None, 'unreadable', None

    @staticmethod
    def _exited(receipt):
        if not isinstance(receipt, dict):
            return False
        codes, pids = receipt.get('exit_codes'), receipt.get('pids')
        return (isinstance(codes, list) and isinstance(pids, list) and len(codes) == len(pids)
                and all(isinstance(v, int) and not isinstance(v, bool) for v in codes))

    def emit_due(self, *, force=False):
        if not force and not self.due():
            return PublishResult(False)
        lanes, transport, live_threads = {}, {}, []
        complete = True
        for lane in LANES:
            value, status, age = self._lane(lane)
            complete &= status == 'ok'
            if value is None:
                detail = dict(counters={name: None for name in COUNTERS}, rejections={},
                              missedRingEvents=None, workers=None, timingUs={}, advanceTiming=None, updaterTiming=None, controllerStages=None, cleanupConfirmed=None)
                live = None
            else:
                detail = {key: value.get(key) for key in ('counters', 'rejections',
                    'missedRingEvents', 'workers', 'timingUs', 'advanceTiming', 'updaterTiming', 'controllerStages', 'cleanupConfirmed', 'lastProgressAgeSeconds')}
                transport[lane] = value.get('transport', {})
                workers = value.get('workers')
                live = workers.get('liveThreads') if isinstance(workers, dict) else None
                if live is not None and (isinstance(live, bool) or not isinstance(live, int) or not 0 <= live <= 2):
                    live, status, complete = None, 'invalid_worker_count', False
            if self.finalized:
                # No final live=0 inferred from age, missing files, or a slot.
                receipt = self.worker_exit.get(lane)
                live = 0 if self._exited(receipt) else None
                detail['workerExitCodes'] = receipt.get('exit_codes') if isinstance(receipt, dict) else None
                detail['cleanupConfirmed'] = self.cleanup_confirmed.get(lane)
            detail.update(sampleStatus=status, sampleAgeSeconds=age)
            lanes[lane] = detail
            live_threads.append(live)
        live = sum(live_threads) if all(v is not None for v in live_threads) else None
        if live is not None and live > 4:
            live, complete = None, False
        return self._write(dict(schemaVersion=2, sourceKind=self.source_kind, **self.identity,
            state=self.state, reason=self.reason, error=self.error,
            validationMode=self.validation_mode, snapshotComplete=bool(complete),
            telemetryHealth='complete' if complete else 'incomplete',
            workerThreads=dict(configured=self.configured_threads, live=live),
            sessionAgeSeconds=max(0, self.clock() - self.started),
            stateHistory=list(self.history), lanes=lanes, transport=transport))

    def finalize(self, *, error=None, reason, worker_exit, cleanup_confirmed):
        if self.finalized:
            raise ValueError('session telemetry already finalized')
        if self.state not in ('preparing', 'running', 'stopping', 'error'):
            raise ValueError('session cannot be finalized from ' + self.state)
        self.worker_exit = dict(worker_exit)
        self.cleanup_confirmed = dict(cleanup_confirmed)
        failures = []
        for lane in LANES:
            receipt = self.worker_exit.get(lane)
            if not self._exited(receipt):
                failures.append(lane + ' worker exit unconfirmed')
            elif any(receipt['exit_codes']) or receipt.get('errors'):
                failures.append(lane + ' worker exit failed')
            if self.cleanup_confirmed.get(lane) is not True:
                failures.append(lane + ' cleanup unconfirmed')
        messages = [str(error)] if error else ([self.error] if self.error else [])
        self.error = '; '.join(messages + failures) or None
        self.finalized = True
        self.state = 'error' if self.error or self.state == 'error' else 'stopped'
        self.reason = str(reason)
        self._remember()
        return self.emit_due(force=True)
