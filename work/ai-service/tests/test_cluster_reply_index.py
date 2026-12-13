"""Production reply dispatch/refresh fixtures; no process, worker or game I/O."""
import ast
from collections import Counter, deque
from pathlib import Path
import struct
import sys
import time
from types import SimpleNamespace
import unittest

SERVICE=Path(__file__).resolve().parents[1]
JOINT=SERVICE/'source/candidates/ai-joint-cancel-race-20261024'
sys.path.insert(0,str(JOINT))
import retention
from runtime_telemetry import TimingSamples


def runtime(path=JOINT/'cluster_runtime.py'):
    tree=ast.parse(Path(path).read_text(encoding='utf-8-sig'))
    tracker=next(n for n in tree.body if isinstance(n,ast.ClassDef) and n.name=='Tracker')
    phase=next(n for n in tree.body if isinstance(n,ast.FunctionDef) and n.name=='phase')
    branch=next(n for n in ast.walk(phase) if isinstance(n,ast.If)
        and ast.unparse(n.test)=='maps and abort_reason is None')
    ns=dict(Counter=Counter,deque=deque,retention=retention,TimingSamples=TimingSamples,
        time=time,struct=struct,drain_services=lambda services:services['envelopes'],
        overlay=SimpleNamespace(read=lambda reader,allocation,r:dict(input_revision=r['input_revision']+1,
            enabled_overlay=[0,1],identity={})))
    exec(compile(ast.Module(body=[tracker],type_ignores=[]),str(path),'exec'),ns)
    return SimpleNamespace(Tracker=ns['Tracker'],globals=ns,
        publish=compile(ast.Module(body=[branch],type_ignores=[]),str(path),'exec'))


def request(rid,**fields):
    row=dict(request_id=rid,generation=rid,resource=0x10000+rid*16,owner=13,graph=7,selector=0,
        input_revision=1,batch=rid,async_held=True,start=0,goal=1,enabled_overlay=[1,1])
    row.update(fields)
    return row


def answer(rid,revision=1,status='found'):
    return dict(request_id=rid,input_revision=revision,status=status,nodes=[{},{}])


def publication_state(tracker,pack=None,capacity=2):
    def default_pack(r,a,*args):return struct.pack('<II',r['request_id'],a['input_revision'])+bytes(65528)
    calls=[]
    return dict(tracker=tracker,maps={(7,0):{}},abort_reason=None,pending={},nextcookie=1,
        mailbox=SimpleNamespace(pack=pack or default_pack,native_return=SimpleNamespace(eligible=lambda a:False)),
        payload=SimpleNamespace(SLOT_COUNT=capacity,MAX_NODES=201),reader=None,base=0,
        connection=SimpleNamespace(call=lambda *args:calls.append(args),
            call_many=lambda ops,**kw:[dict(ok=True) for _ in ops]),
        VALIDATION_DEBUG=False,published=[],publish_rejections=[],
        online=SimpleNamespace(published=lambda slot:None),time=time,calls=calls)


class ClusterReplyIndexTests(unittest.TestCase):
    def setUp(self):
        self.runtime=runtime()
        self.services={'envelopes':[]}
        self.tracker=self.runtime.Tracker(None,{(7,0):dict(generation=1)},self.services,0)

    def add(self,rid,**fields):
        r=request(rid,**fields);self.tracker.requests[rid]=r
        self.tracker.active[r['resource']]=r;return r

    def deliver(self,rid,revision=1,batch=None):
        batch=rid if batch is None else batch
        self.tracker.attempts[batch]=(rid,revision)
        self.services['envelopes'][:]=[((7,0),dict(result=dict(graph_generation=1,
            batch_id=batch,results=[answer(rid,revision)]),received={}))]
        self.tracker.drain();self.services['envelopes'].clear()

    def assert_index(self):
        expected={rid for rid,r in self.tracker.requests.items() if 'reply' in r and not r.get('handled')}
        self.assertEqual(self.tracker.reply_ids,expected)
        self.assertEqual(self.tracker.pending_reply_count(),len(expected))

    def test_reverse_replies_preserve_request_order_and_backpressure(self):
        for rid in range(1,7):self.add(rid)
        for rid in (6,3,5,2,4,1):self.deliver(rid)
        state=publication_state(self.tracker)
        for expected in ([1,2],[3,4],[5,6]):
            exec(self.runtime.publish,state)
            self.assertEqual([entry['rid'] for entry in state['pending'].values()],expected)
            self.assert_index();state['pending'].clear()
        self.assertEqual([r['request_id'] for r in state['published']],list(range(1,7)))

    def test_zero_capacity_keeps_every_reply_until_slot_is_free(self):
        self.add(1);self.deliver(1)
        class NoIteration(set):
            def __iter__(self):raise AssertionError('backpressure must not sort waiting replies')
        self.tracker.reply_ids=NoIteration(self.tracker.reply_ids)
        state=publication_state(self.tracker,capacity=0)
        exec(self.runtime.publish,state)
        self.assertFalse(self.tracker.requests[1].get('handled'));self.assert_index()

    def test_retired_replaced_and_nonheld_replies_do_not_take_slots(self):
        self.add(1,retired=True);self.add(2);self.add(3,async_held=False);self.add(4)
        self.tracker.active[self.tracker.requests[2]['resource']]={}
        for rid in range(1,5):self.deliver(rid)
        state=publication_state(self.tracker,capacity=1);exec(self.runtime.publish,state)
        self.assertEqual([e['rid'] for e in state['pending'].values()],[4])
        self.assertEqual(self.tracker.counts['late_reply'],2)
        self.assertEqual(self.tracker.counts['not_held_reply'],1);self.assert_index()

    def test_retry_discards_old_reply_and_only_fresh_attempt_reenters(self):
        r=self.add(1);self.deliver(1)
        self.services[(7,0)]=SimpleNamespace(submit=lambda *args:True)
        self.tracker.batch=1
        self.tracker.refresh(r,dict(reject_reason=20,cookie=2))
        self.assertNotIn('reply',r);self.assert_index()
        self.deliver(1,1,batch=1)
        self.assertEqual(self.tracker.counts['stale_reply'],1);self.assert_index()
        self.deliver(1,2,batch=2);self.assert_index()
        self.assertEqual(self.tracker.reply_ids,{1})

    def test_full_worker_queue_keeps_original_refresh_failure(self):
        r=self.add(1);self.deliver(1)
        self.services[(7,0)]=SimpleNamespace(submit=lambda *args:False)
        with self.assertRaisesRegex(RuntimeError,'worker queue full'):
            self.tracker.refresh(r,dict(reject_reason=20,cookie=2))
        self.assertEqual(r['not_dispatched'],'worker_queue_full');self.assert_index()

    def test_invalid_generation_and_attempt_never_enter_index(self):
        self.add(1)
        for result in (dict(graph_generation=2,batch_id=1,results=[answer(1)]),
                       dict(graph_generation=1,batch_id=1,results=[answer(1)])):
            self.services['envelopes'][:]=[((7,0),dict(result=result,received={}))]
            with self.assertRaises(ValueError):self.tracker.drain()
            self.assert_index()

    def test_unsupported_and_pack_abort_leave_later_replies_waiting(self):
        for fail_pack in (False,True):
            with self.subTest(fail_pack=fail_pack):
                self.setUp()
                for rid in (1,2,3):self.add(rid);self.deliver(rid)
                if not fail_pack:self.tracker.requests[2]['reply'].update(status='unknown',nodes=[])
                def pack(r,a,*args):
                    if r['request_id']==2:raise ValueError('pack sentinel')
                    return bytes(65536)
                state=publication_state(self.tracker,pack=pack,capacity=3)
                exec(self.runtime.publish,state)
                self.assertIsNotNone(state['abort_reason'])
                self.assertEqual(state['pending'],{});self.assertEqual(state['calls'],[(4,)])
                self.assertEqual(self.tracker.reply_ids,{3});self.assert_index()

    def test_handled_reply_cannot_reenter_without_a_submit(self):
        r=self.add(1,handled=True);self.deliver(1);self.assert_index()

    def test_retirement_waits_for_reply_handling_and_mailbox_ack(self):
        r=self.add(1);self.deliver(1)
        r.update(retired=True,retirement_evidence=dict(kind=7,request_id=1,generation=1,
            resource=r['resource'],owner=r['owner'],sequence=99))
        self.tracker.active.clear();self.tracker.retired_candidates.append(1)
        self.tracker.retired_candidate_ids.add(1)
        archived=[];self.tracker.history=SimpleNamespace(append=lambda *args:archived.append(args))
        self.assertEqual(self.tracker.compact({}),0);self.assert_index()
        # A late retired reply is handled without publication. The ordinary
        # retirement gate still controls when its request record can disappear.
        state=publication_state(self.tracker);exec(self.runtime.publish,state)
        self.assertEqual(self.tracker.compact({0:dict(rid=1)}),0);self.assert_index()
        self.assertEqual(self.tracker.compact({}),1);self.assert_index()
        self.assertEqual(archived[0][0],'requests')
        self.assertTrue(self.tracker.tombstones.contains(1))


if __name__=='__main__':unittest.main(verbosity=2)
