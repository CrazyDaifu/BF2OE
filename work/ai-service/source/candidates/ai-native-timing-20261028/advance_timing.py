"""Bounded measurements of already-drained typed events; no runtime authority.

TSC spans include hooks and descheduling. They are elapsed ticks, not thread
CPU cycles. Losing structural context closes this collector, never the lane.
"""
from collections import Counter

TAG = 0xA17E0100
PATHS = {1: 'native', 2: 'pending', 3: 'adopt'}


def allocation_identity(allocation, lane):
    return (lane, allocation['pid'], allocation['creation_ticks'],
            allocation['module_base'], allocation['allocation_base'],
            allocation.get('mapping_nonce'))


class AdvanceTiming:
    MAX_THREADS = 128
    MAX_DEPTH = 16

    def __init__(self, identity):
        self.identity = identity
        self.pending = {}
        self.sequence = None
        self.counts = Counter({name: 0 for name in PATHS.values()})
        self.totals = Counter()
        self.maxima = Counter()
        self.invalidated = None
        self.closed = False

    def _discard(self, reason):
        count = sum(map(len, self.pending.values()))
        if count:
            self.counts['rejected_' + reason] += count
        self.pending.clear()

    def _invalidate(self, reason):
        self._discard(reason)
        self.counts['invalidated_' + reason] += 1
        self.invalidated = reason

    def process(self, events, identity):
        if self.closed or self.invalidated:
            return
        if identity != self.identity:
            self._invalidate('session')
            return
        for e in events:
            seq = e['sequence_extended']
            if seq != (1 if self.sequence is None else self.sequence + 2):
                # Clearing and resuming could mistake a nested begin for an
                # outermost call while its lost parent remains on the stack.
                self._invalidate('gap')
                return
            self.sequence = seq
            kind, tid = e['kind'], e['tid']
            if kind == 3:
                if tid not in self.pending and len(self.pending) >= self.MAX_THREADS:
                    self._invalidate('thread_capacity')
                    return
                stack = self.pending.setdefault(tid, [])
                if len(stack) >= self.MAX_DEPTH:
                    self._invalidate('reentry_capacity')
                    return
                if stack:
                    for row in stack:
                        row['invalid'] = 'reentry'
                stack.append(dict(resource=e['w0'], stack=e['w12'],
                    start=e['tsc'], aux=e['aux'], tag=e['w13'],
                    dispatch=e['w14'] | (e['w15'] << 32),
                    invalid='reentry' if stack else None))
            elif kind == 4:
                stack = self.pending.get(tid)
                if not stack:
                    # A missing begin also loses knowledge of nesting depth.
                    self.counts['rejected_unpaired_end'] += 1
                    self._invalidate('unpaired_end')
                    return
                row = stack.pop()
                if not stack:
                    self.pending.pop(tid)
                if (row['resource'], row['stack']) != (e['w0'], e['w12']):
                    self.counts['rejected_identity'] += 1
                    self._invalidate('identity')
                    return
                if row['invalid']:
                    self.counts['rejected_' + row['invalid']] += 1
                    continue
                tag = row['tag']
                path = PATHS.get(tag & 0x7F)
                if tag & ~0xFF != TAG or path is None:
                    self.counts['rejected_schema'] += 1
                    continue
                if tag & 0x80 or row['aux'] != e['aux']:
                    self.counts['rejected_migration'] += 1
                    continue
                start, dispatch, end = row['start'], row['dispatch'], e['tsc']
                if not 0 < start <= dispatch <= end:
                    self.counts['rejected_tsc'] += 1
                    continue
                self.counts[path] += 1
                for suffix, ticks in (('begin', dispatch-start),
                                      ('continuation', end-dispatch),
                                      ('envelope', end-start)):
                    key = path + '_' + suffix
                    self.totals[key] += ticks
                    self.maxima[key] = max(self.maxima[key], ticks)
            elif kind in (1, 2, 6, 7, 8) and self.pending:
                for stack in self.pending.values():
                    for row in stack:
                        if row['resource'] == e['w0'] and not row['invalid']:
                            row['invalid'] = 'resource_changed'

    def close(self):
        if not self.closed:
            self._discard('missing_end')
            self.closed = True

    def snapshot(self):
        return dict(schema='existing-advance-timing-v1',
            observation='elapsed TSC includes injected hooks and descheduling; not thread CPU cycles or FPS',
            nativeContinuation='native CALL plus fixed commit/restore/stolen FSTP/end-entry bridge',
            skipContinuation='pending/adopt skip bridge',
            counts=dict(self.counts), totalTicks=dict(self.totals),
            maxTicks=dict(self.maxima), pending=sum(map(len, self.pending.values())),
            closed=self.closed, invalidated=self.invalidated)
