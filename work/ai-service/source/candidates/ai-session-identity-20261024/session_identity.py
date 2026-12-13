"""Unique supervisor-created identity and pure live snapshot rate consumption.

No filesystem, process reader, worker, engine access, or global import-path
changes. A lane calls session_nonce(SESSION) and never creates an identity.
"""
from collections import OrderedDict
import math
import time
import uuid


LANES = ('local', 'cluster')
COUNTERS = ('requestsObserved', 'dispatched', 'replies', 'published',
    'successAdopted', 'successOutput', 'successReleased', 'nativeRetiredUnused', 'terminalAdopted',
    'terminalConsumed', 'terminalReleased', 'successfulNodes', 'slotReuses')
TRANSPORT_COUNTERS = ('engineRemoteReadCalls', 'engineRemoteRequestedBytes',
    'controllerSharedReadCalls', 'controllerSharedReadBytes',
    'publisherRemoteReadCalls', 'publisherRemoteWriteCalls',
    'publisherSharedReadBytes', 'publisherSharedWriteBytes',
    'publisherCompactReceiptBytes','publisherFullProofBytes')
UINT64_MAX = 2**64 - 1


def _uint(value, name, *, positive=False, maximum=UINT64_MAX):
    if isinstance(value, str) and value.isascii() and value.isdecimal():
        if str(int(value)) != value:
            raise ValueError(name + ' must use canonical decimal notation')
        value = int(value)
    if (isinstance(value, bool) or not isinstance(value, int)
            or value < int(positive) or value > maximum):
        raise ValueError(name + ' is outside its unsigned integer range')
    return value


def _uuid_hex(value, name):
    if (not isinstance(value, str) or len(value) != 32
            or any(c not in '0123456789abcdef' for c in value)):
        raise ValueError(name + ' must be a canonical lowercase UUID hex string')
    return value


def new_run_id():
    """Supervisor only: one new identifier for an independent outer run."""
    return uuid.uuid4().hex


def create_session_identity(pid, creation_ticks, *, run_id=None):
    """Supervisor only: call once before writing each new SESSION.json.

    A restart round can share run_id but always receives a new session UUID.
    The directory/round display name has no identity role.
    """
    pid = _uint(pid, 'pid', positive=True, maximum=2**32-1)
    ticks = _uint(creation_ticks, 'creation_ticks', positive=True)
    run_id = new_run_id() if run_id is None else _uuid_hex(run_id, 'run_id')
    nonce = run_id + '-' + uuid.uuid4().hex
    return dict(run_id=run_id, session_nonce=nonce, session_id=f'{pid}-{ticks}-{nonce}')


def session_nonce(config):
    """Validate and consume the exact supervisor identity from parsed SESSION.

    No generation/fallback is provided: a missing or stale old round-only
    identity is a visible integration error.
    """
    pid = _uint(config['pid'], 'pid', positive=True, maximum=2**32-1)
    ticks = _uint(config['creation_ticks'], 'creation_ticks', positive=True)
    run_id = _uuid_hex(config['run_id'], 'run_id')
    nonce = config['session_nonce']
    if not isinstance(nonce, str) or len(nonce) != 65 or nonce[:33] != run_id + '-':
        raise ValueError('session_nonce does not bind the supervisor run_id')
    _uuid_hex(nonce[33:], 'session UUID')
    if config['session_id'] != f'{pid}-{ticks}-{nonce}':
        raise ValueError('session_id does not bind PID, creation and nonce')
    return nonce


def _binding(snapshot):
    process = snapshot['process']
    pid = _uint(process['pid'], 'pid', positive=True, maximum=2**32-1)
    ticks = _uint(process['creationTicks'], 'creationTicks', positive=True)
    sid = snapshot['sessionId']
    prefix = f'{pid}-{ticks}-'
    if not isinstance(sid, str) or not sid.startswith(prefix):
        raise ValueError('snapshot sessionId does not bind its process identity')
    nonce = sid[len(prefix):]
    session_nonce(dict(pid=pid, creation_ticks=ticks, run_id=nonce[:32],
                       session_nonce=nonce, session_id=sid))
    return sid, pid, ticks


def _counts(snapshot):
    lanes = snapshot['lanes']
    transport = snapshot.get('transport', {})
    result = {}
    for lane in LANES:
        values = lanes.get(lane, {}).get('counters', {})
        io = transport.get(lane, {})
        if not isinstance(values, dict) or not isinstance(io, dict):
            raise ValueError('lane counters/transport must be mappings')
        for section, mapping, names in (('lanes', values, COUNTERS),
                                         ('transport', io, TRANSPORT_COUNTERS)):
            for name in names:
                value = mapping.get(name)
                result[section, lane, name] = None if value is None else _uint(value, lane + '.' + name)
    return result


def _rates(previous, current, interval):
    lane_rates = {lane: {} for lane in LANES}
    io_rates = {lane: {} for lane in LANES}
    for (section, lane, name), value in current.items():
        before = previous.get((section, lane, name)) if previous is not None else None
        rate = None if value is None or before is None or interval is None else (value-before)/interval
        (lane_rates if section == 'lanes' else io_rates)[lane][name] = rate
    return lane_rates, io_rates


class RateConsumer:
    """Pure receiver for small aggregate live snapshots on this same host.

    Rejections never advance a baseline. Accepting a different session/process
    starts a fresh baseline. Recently retired bindings are remembered boundedly
    so a late reply from the previous session cannot switch the UI back.
    """
    def __init__(self, *, stale_seconds=2.5, clock_ns=time.monotonic_ns,
                 future_tolerance_seconds=0.001, retired_capacity=64):
        if not math.isfinite(stale_seconds) or stale_seconds <= 0:
            raise ValueError('stale_seconds must be finite and positive')
        if not math.isfinite(future_tolerance_seconds) or future_tolerance_seconds < 0:
            raise ValueError('future tolerance must be finite and nonnegative')
        if isinstance(retired_capacity, bool) or not isinstance(retired_capacity, int) or not 1 <= retired_capacity <= 256:
            raise ValueError('retired_capacity must be 1..256')
        self.clock_ns = clock_ns
        self.stale_ns = int(stale_seconds * 1e9)
        self.future_ns = int(future_tolerance_seconds * 1e9)
        self.capacity = retired_capacity
        self._key = None
        self._sequence = None
        self._sample_ns = None
        self._baseline = None
        self._baseline_ns = None
        self._high_water = {}
        self._retired = OrderedDict()

    @property
    def retired_session_count(self):
        return len(self._retired)

    @staticmethod
    def _reject(reason, error=None):
        return dict(accepted=False, reason=reason, error=error, baselineReset=False,
                    resetReason=None, intervalSeconds=None,
                    ratesPerSecond=None, transportRatesPerSecond=None)

    def accept(self, snapshot):
        """Return accepted/rates metadata; never mutate the supplied snapshot.

        Gauges publishedAwaitingProof/workerPendingBatches are deliberately not
        rates. Unknown cumulative fields yield null, never an invented zero.
        reference-postrun is rejected rather than relabelled as live.
        """
        try:
            if snapshot.get('schemaVersion') != 2:
                return self._reject('unsupported_schema')
            if snapshot.get('sourceKind') not in ('reference-live', 'product-live'):
                return self._reject('not_live_source')
            key = _binding(snapshot)
            seq = _uint(snapshot['sequence'], 'sequence', positive=True)
            sample_ns = _uint(snapshot['monotonicNs'], 'monotonicNs')
            now = _uint(self.clock_ns(), 'receiver monotonic clock')
            age_ns = now - sample_ns
            if age_ns > self.stale_ns:
                return self._reject('stale')
            if age_ns < -self.future_ns:
                return self._reject('future_sample')
            if key in self._retired:
                return self._reject('retired_session')
            changed = self._key is not None and key != self._key
            if key == self._key and seq <= self._sequence:
                return self._reject('out_of_order_sequence')
            if self._sample_ns is not None and sample_ns < self._sample_ns:
                return self._reject('nonmonotonic_sample_time')
            same_tick = key == self._key and sample_ns == self._sample_ns
            complete = snapshot['snapshotComplete']
            if not isinstance(complete, bool):
                raise ValueError('snapshotComplete must be a boolean')
            values = _counts(snapshot)
            high_water = {} if changed else self._high_water
            for path, value in values.items():
                if value is not None and value < high_water.get(path, 0):
                    return self._reject('counter_regression', '.'.join(path))
        except (KeyError, TypeError, ValueError, AttributeError, OverflowError) as exc:
            return self._reject('invalid_snapshot', str(exc))

        # Forced stage changes can legitimately share a monotonic clock tick.
        # The higher sequence remains a real update, but has no time interval
        # from which to calculate a finite rate.
        reset = self._key is None or changed or same_tick or self._baseline is None or not complete
        reset_reason = ('first_sample' if self._key is None else 'identity_changed' if changed
                        else 'incomplete_snapshot' if not complete else
                        'same_timestamp' if same_tick else
                        'after_incomplete_snapshot' if self._baseline is None else None)
        interval = None if reset else (sample_ns-self._baseline_ns)/1e9
        rates, io_rates = _rates(None if reset else self._baseline, values, interval)
        if changed:
            self._retired[self._key] = True
            while len(self._retired) > self.capacity:
                self._retired.popitem(last=False)
        self._key, self._sequence, self._sample_ns = key, seq, sample_ns
        self._high_water = dict(high_water)
        self._high_water.update({path: value for path, value in values.items() if value is not None})
        self._baseline = values if complete else None
        self._baseline_ns = sample_ns if complete else None
        return dict(accepted=True, reason='accepted', error=None,
            sessionId=key[0], process=dict(pid=key[1], creationTicks=str(key[2])),
            sequence=seq, sampleAgeSeconds=max(0, age_ns/1e9),
            baselineReset=reset, resetReason=reset_reason, intervalSeconds=interval,
            ratesPerSecond=rates, transportRatesPerSecond=io_rates)
