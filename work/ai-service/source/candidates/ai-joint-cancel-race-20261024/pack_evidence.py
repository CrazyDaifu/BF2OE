"""Bounded failure details at the actual host plan/packet failure site."""
from collections import Counter, deque
import time


class PackEvidence:
    def __init__(self, capacity=32):
        self.capacity = capacity
        self.total = 0
        self.counts = Counter()
        self.recent = deque(maxlen=capacity)

    def record(self, request, kind, stage, error):
        self.total += 1
        name = type(error).__name__
        self.counts[stage+':'+name] += 1
        self.recent.append(dict(requestId=request['request_id'],resource=request['resource'],
            kind=kind,stage=stage,errorType=name,error=str(error)[:512],
            monotonicNs=str(time.monotonic_ns())))

    def snapshot(self):
        return dict(schemaVersion=1,total=self.total,counts=dict(self.counts),
            retained=len(self.recent),capacity=self.capacity,droppedDetails=max(0,self.total-len(self.recent)),
            recent=list(self.recent),scope='Actual caught plan/packet exceptions; no inferred request error text.')
