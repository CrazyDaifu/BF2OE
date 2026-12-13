import json
from collections import deque
from pathlib import Path
import sys
import tempfile
import unittest

JOINT=Path(__file__).resolve().parent
ROOT=JOINT.parent
sys.path.insert(0,str(JOINT))
import local_runtime
from flow_ledger import FlowLedger
from session_guard import SessionGuard
import retention


def event(seq,kind,resource,owner=77,tree=101,cost_object=202):
    row=dict(index=(seq-1)//2,sequence=seq&0xffffffff,sequence_extended=seq,
        kind=kind,tid=1,tsc=seq,aux=0,rva=0,raw=bytes(128))
    row.update((f'w{i}',0) for i in range(16))
    row.update(w0=resource,w1=owner if kind==1 else 2,w10=owner if kind==7 else 0,w3=tree,w4=3,w5=9,w12=cost_object)
    return row


class PublisherStub:
    def __init__(self):
        self.flow=FlowLedger();self.pending=deque();self.slots={}
        self.publications=deque(maxlen=retention.OUTPUT_WINDOW)
        self.proofs=deque(maxlen=retention.OUTPUT_WINDOW);self.new_proofs=deque()


class LocalRollingRetentionTests(unittest.TestCase):
    def make(self,root,maps=None,limits=None):
        root=Path(root);root.mkdir(parents=True,exist_ok=True)
        (root/'session').mkdir(exist_ok=True)
        class OwnedReader:
            def read(self,address,size):return bytes(size)
        tracker=local_runtime.LocalRollingTracker(maps or {(101,202):{}},0x12340000,OwnedReader(),root).bind(0x10000)
        self.addCleanup(tracker.history.close)
        publisher=PublisherStub()
        guard=SessionGuard('local',maps or {(101,202):{}},root/'session',root,
            lambda p,v:p.write_text(json.dumps(v),encoding='utf-8'),limits)
        return tracker,publisher,guard

    def test_long_sequence_rolls_past_8192_with_bounded_live_state(self):
        ctx=tempfile.TemporaryDirectory(prefix='local-retention-long-');self.addCleanup(ctx.cleanup)
        td=ctx.name
        tracker,publisher,guard=self.make(Path(td)/'out')
        try:
            total=17000
            for i in range(total):
                seq=i*4+1;resource=0x100000+i
                tracker.process([event(seq,1,resource),event(seq+2,7,resource)],lambda *args:False,lambda:seq)
                self.assertIsNone(guard.check(tracker,publisher=publisher,published=publisher.publications,
                    proofs=publisher.proofs,enforce_limits=False))
                tracker.compact(publisher)
                self.assertIsNone(guard.check(tracker,publisher=publisher,published=publisher.publications,
                    proofs=publisher.proofs))
            self.assertEqual(tracker.total_requests,total)
            self.assertEqual(len(tracker.requests),0)
            self.assertEqual(len(tracker.events),retention.EVENT_WINDOW)
            self.assertEqual(len(tracker.tombstones.rows),retention.TOMBSTONE_LIMIT)
            self.assertEqual(tracker.history.counts['requests'],total)
            tracker.restore_history(publisher.flow)
            self.assertEqual(len(tracker.requests),total)
            self.assertEqual(len(tracker.events),total*2)
            result=publisher.flow.finalize(tracker,publisher_done=True)
            self.assertEqual(result['requests'],total)
            self.assertEqual(result['unclosed'],0)
        finally:
            tracker.history.close()

    def test_late_and_duplicate_worker_reply_cannot_cross_archive_boundary(self):
        ctx=tempfile.TemporaryDirectory(prefix='local-retention-reply-');self.addCleanup(ctx.cleanup)
        td=ctx.name
        tracker,publisher,guard=self.make(Path(td)/'out',maps={(101,202):{'generation':1,'rows':[(0,0,0,0)]*10,'cost_bits':[0]}})
        try:
            rid=1;resource=0x200000
            tracker.process([event(rid,1,resource)],lambda *args:False,lambda:1)
            r=tracker.requests[rid]
            r.update(alternate_goals=[],allowed_regions=[],material_overrides=[],map_generation=1,batch_id=9)
            batch=dict(key=[101,202],requests=[rid],submitted={'host_ns':1})
            tracker.batches[9]=batch;tracker.history.append('batches',dict(batch_id=9,**batch));tracker.total_batches=1
            tracker.process([event(3,7,resource)],lambda *args:False,lambda:3)
            self.assertEqual(tracker.compact(publisher),0)
            self.assertIn(rid,tracker.requests)
            answer={key:r[key] for key in ('request_id','generation','start','goal','xyz_bits','config2c',
                'config30','flag34','slope_mode','alternate_goals','allowed_regions','material_overrides')}
            answer.update(status='found',polygon_path=[3,9],cost=2.0)
            envelope=dict(result=dict(batch_id=9,graph_generation=1,results=[answer]),received={'host_ns':2})
            key=(101,202)
            tracker.receive(key,envelope)
            self.assertIn(rid,tracker.requests)
            self.assertEqual(tracker.compact(publisher),0)
            tracker.take_new_replies();publisher.pending.append(rid);publisher.flow.mark(r,'queued')
            self.assertEqual(tracker.compact(publisher),0)
            publisher.pending.clear();publisher.slots[0]=dict(request_id=rid,cookie=99)
            publisher.flow.mark(r,'published_awaiting_proof',slot=0,cookie=99)
            self.assertEqual(tracker.compact(publisher),0)
            publisher.slots.clear();publisher.flow.mark(r,'native_retired_unused')
            self.assertEqual(tracker.compact(publisher),1)
            self.assertNotIn(rid,tracker.requests)
            self.assertTrue(tracker.tombstones.contains(rid))
            with self.assertRaisesRegex(ValueError,'unknown response batch'):
                tracker.receive(key,envelope)
        finally:
            tracker.history.close()

    def test_compact_keeps_every_request_in_a_multi_request_batch(self):
        ctx=tempfile.TemporaryDirectory(prefix='local-retention-multi-attempt-');self.addCleanup(ctx.cleanup)
        tracker,publisher,_=self.make(Path(ctx.name)/'out')
        try:
            first_resource=0x240000;last_resource=0x250000
            tracker.process([event(1,1,first_resource),event(3,1,last_resource)],
                lambda *args:False,lambda:1)
            batch=dict(key=[101,202],requests=[1,3],submitted={'host_ns':1})
            tracker.batches[9]=batch
            tracker.process([event(5,7,first_resource),event(7,7,last_resource)],
                lambda *args:False,lambda:5)

            self.assertEqual(tracker.compact(publisher),0)
            self.assertEqual(set(tracker.requests),{1,3})
            self.assertFalse(tracker.tombstones.contains(1))
            self.assertFalse(tracker.tombstones.contains(3))
        finally:
            tracker.history.close()

    def test_reply_for_removed_request_still_referenced_by_batch_fails_closed(self):
        ctx=tempfile.TemporaryDirectory(prefix='local-retention-invariant-reply-');self.addCleanup(ctx.cleanup)
        tracker,publisher,_=self.make(Path(ctx.name)/'out',
            maps={(101,202):{'generation':1,'rows':[(0,0,0,0)]*10,'cost_bits':[0]}})
        try:
            rid=1;resource=0x260000;retired_event=event(3,7,resource)
            retired=dict(request_id=rid,generation=rid,resource=resource,owner=77,ready_sequence=2,
                retired=retired_event,retirement_evidence=dict(kind=7,request_id=rid,generation=rid,
                    resource=resource,owner=77,sequence=3))
            tracker.tombstones.remember(retired)
            key=(101,202)
            tracker.batches[10]=dict(key=list(key),requests=[rid],submitted={'host_ns':1})
            envelope=dict(result=dict(batch_id=10,graph_generation=1,
                results=[dict(request_id=rid,generation=rid,status='found')]),received={'host_ns':2})

            with self.assertRaisesRegex(RuntimeError,'in-flight worker batch references request records already removed'):
                tracker.receive(key,envelope)
            self.assertIn(10,tracker.batches)
            self.assertEqual(tracker.counters['replies'],0)
            self.assertFalse(tracker.new_replies)
        finally:
            tracker.history.close()

    def test_multi_request_reply_validates_all_rows_and_releases_batch_once(self):
        ctx=tempfile.TemporaryDirectory(prefix='local-retention-multi-reply-');self.addCleanup(ctx.cleanup)
        tracker,publisher,_=self.make(Path(ctx.name)/'out',
            maps={(101,202):{'generation':1,'rows':[(0,0,0,0)]*10,'cost_bits':[0]}})
        try:
            key=(101,202);requests=[]
            for rid,resource in ((1,0x270000),(3,0x280000)):
                request=dict(request_id=rid,generation=rid,resource=resource,owner=77,
                    start=3,goal=9,xyz_bits=[0]*6,config2c=0,config30=0,flag34=0,slope_mode=1,
                    alternate_goals=[],allowed_regions=[],material_overrides=[])
                tracker.requests[rid]=request;tracker.active[resource]=request;requests.append(request)
            tracker.batches[11]=dict(key=list(key),requests=[1,3],submitted={'host_ns':100000})
            answers=[dict(request,status='found') for request in requests]
            envelope=dict(result=dict(batch_id=11,graph_generation=1,host_wall_ms=1.25,results=answers),
                received={'host_ns':105000})

            tracker.receive(key,envelope)
            self.assertNotIn(11,tracker.batches)
            self.assertEqual(tracker.counters['replies'],2)
            self.assertEqual([row['request_id'] for row in tracker.new_replies],[1,3])
            timing=tracker.timing.snapshot()
            self.assertEqual(timing['workerBatchWall']['count'],1)
            self.assertEqual(timing['workerBatchWall']['meanUs'],1250)
            self.assertEqual(timing['hostSubmitToReply']['count'],1)
            self.assertEqual(timing['hostSubmitToReply']['meanUs'],5)
            completed=[row for row in tracker.history.rows('batches') if row.get('worker_host_wall_ms') is not None]
            self.assertEqual(len(completed),1)
            self.assertEqual(completed[0]['host_submit_to_reply_us'],5)
            with self.assertRaisesRegex(ValueError,'unknown response batch'):
                tracker.receive(key,envelope)
            self.assertEqual(tracker.counters['replies'],2)
        finally:
            tracker.history.close()

    def test_untracked_reply_without_tombstone_fails_closed(self):
        ctx=tempfile.TemporaryDirectory(prefix='local-retention-unknown-reply-');self.addCleanup(ctx.cleanup)
        tracker,publisher,_=self.make(Path(ctx.name)/'out',
            maps={(101,202):{'generation':1,'rows':[(0,0,0,0)]*10,'cost_bits':[0]}})
        try:
            key=(101,202);rid=99
            tracker.batches[10]=dict(key=list(key),requests=[rid],submitted={'host_ns':1})
            envelope=dict(result=dict(batch_id=10,graph_generation=1,
                results=[dict(request_id=rid,generation=rid,status='found')]),received={'host_ns':2})
            with self.assertRaisesRegex(RuntimeError,'in-flight worker batch references request records already removed'):
                tracker.receive(key,envelope)
            self.assertIn(10,tracker.batches)
        finally:
            tracker.history.close()

    def test_stop_with_active_request_keeps_record_and_does_not_tombstone(self):
        ctx=tempfile.TemporaryDirectory(prefix='local-retention-stop-');self.addCleanup(ctx.cleanup)
        root=Path(ctx.name)/'out';tracker,publisher,guard=self.make(root,limits={'max_requests':0})
        try:
            tracker.process([event(1,1,0x300000)],lambda *args:False,lambda:1)
            result=guard.check(tracker,publisher=publisher,published=publisher.publications,
                proofs=publisher.proofs,enforce_limits=False)
            self.assertIsNone(result)
            result=guard.check(tracker,publisher=publisher,published=publisher.publications,
                proofs=publisher.proofs)
            self.assertEqual(result['reason'],'max_requests_exceeded')
            self.assertTrue((root/'session'/'STOP').exists())
            self.assertEqual(tracker.compact(publisher),0)
            self.assertIn(1,tracker.requests)
            self.assertIs(tracker.active[0x300000],tracker.requests[1])
            self.assertFalse(tracker.tombstones.contains(1))
        finally:
            tracker.history.close()


if __name__=='__main__':
    suite=unittest.defaultTestLoader.loadTestsFromTestCase(LocalRollingRetentionTests)
    result=unittest.TextTestRunner(verbosity=2).run(suite)
    raise SystemExit(not result.wasSuccessful())
