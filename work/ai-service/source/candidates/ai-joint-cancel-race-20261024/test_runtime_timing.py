from collections import Counter
from pathlib import Path
import sys
import unittest

HERE=Path(__file__).resolve().parent
ROOT=HERE.parent
for path in (ROOT/'ai-cluster-pending-20261023',HERE):
    if str(path) not in sys.path:sys.path.insert(0,str(path))

from runtime_telemetry import TimingSamples
import cluster_runtime


class Service:
    def __init__(self,envelope):self.envelope=envelope
    def drain(self):
        value=self.envelope
        self.envelope=None
        return [value] if value is not None else []


class TimingTests(unittest.TestCase):
    def test_timing_summary_is_bounded_and_ignores_invalid_samples(self):
        stats=TimingSamples(window=3)
        for value in (1,2,3,4):self.assertTrue(stats.add('workerBatchWall',value))
        for value in (-1,float('nan'),float('inf'),True):
            self.assertFalse(stats.add('workerBatchWall',value))
        result=stats.snapshot()['workerBatchWall']
        self.assertEqual(result['count'],4)
        self.assertEqual(result['windowCount'],3)
        self.assertEqual(result['meanUs'],2.5)
        self.assertEqual(result['maxUs'],4)
        self.assertEqual(result['windowMedianUs'],3)
        self.assertEqual(result['windowMaxUs'],4)

    def test_cluster_tracker_records_worker_wall_and_host_roundtrip(self):
        key=(10,20);rid=7;batch=3;revision=5
        envelope=dict(result=dict(batch_id=batch,graph_generation=9,host_wall_ms=2.5,
            results=[dict(request_id=rid,input_revision=revision,status='found')]),
            received=dict(host_ns=5000))
        tracker=cluster_runtime.Tracker.__new__(cluster_runtime.Tracker)
        tracker.services={key:Service(envelope)}
        tracker.maps={key:dict(generation=9)}
        tracker.reply_ids=set()
        tracker.attempts={batch:(rid,revision)}
        tracker.submitted_ns={batch:1000}
        tracker.timing=TimingSamples()
        tracker.requests={rid:dict(request_id=rid,batch=batch,input_revision=revision)}
        tracker.counts=Counter()

        tracker.drain()

        self.assertEqual(tracker.reply_ids,{rid})
        self.assertEqual(tracker.requests[rid]['reply']['status'],'found')
        timings=tracker.timing.snapshot()
        self.assertEqual(timings['workerBatchWall']['meanUs'],2500)
        self.assertEqual(timings['hostSubmitToReply']['meanUs'],4)
        self.assertEqual(tracker.submitted_ns,{})


if __name__=='__main__':unittest.main(verbosity=2)
