"""Host-only polling boundaries; no workers, native owners or target process."""
import ast
import importlib.util
from pathlib import Path
import queue
import sys
from collections import Counter
from types import MethodType
from types import SimpleNamespace
import unittest

SERVICE=Path(__file__).resolve().parents[1]
JOINT=SERVICE/'source/candidates/ai-joint-cancel-race-20261024'
sys.path.insert(0,str(JOINT))
spec=importlib.util.spec_from_file_location('product_idle_poll',JOINT/'idle_poll.py')
idle=importlib.util.module_from_spec(spec);spec.loader.exec_module(idle)


def tracker():
    return SimpleNamespace(active={},requests={},batches={},attempts={},new_replies=[],
        new_request_ids=[],retired_ids=[],retired_candidates=[])


def service():
    return SimpleNamespace(sent=0,completed=0,inputs=queue.Queue(),
        outputs=queue.Queue(),errors=queue.Queue())


def publisher():
    return SimpleNamespace(pending=[],slots={},return_waits={},new_proofs=[])


class IdlePollTests(unittest.TestCase):
    def setUp(self):
        self.tracker=tracker();self.publisher=publisher();self.service=service()
        self.services={'map':self.service}
        self.state={'next_seq':1,'counter_extended':0}

    def busy(self,**kw):
        return idle.has_work(self.tracker,self.services,publisher=self.publisher,
            state=self.state,**kw)

    def test_empty_backoff_and_activity_reset(self):
        poll=idle.IdlePoll()
        self.assertEqual([poll.delay() for _ in range(5)],[.001,.002,.004,.004,.004])
        self.assertEqual(poll.delay(active=True),.001)
        self.assertEqual(poll.delay(),.001)
        self.assertEqual(poll.delay(),.002)

    def test_stop_always_preserves_old_poll(self):
        poll=idle.IdlePoll();poll.delay();poll.delay();poll.delay()
        self.assertEqual(poll.delay(stopping=True),.001)
        self.assertEqual(poll.delay(),.001)

    def test_truly_idle(self):
        self.assertFalse(self.busy())

    def test_request_until_native_retirement(self):
        request={'async_held':True}
        self.tracker.requests[1]=request
        self.tracker.active[1]=request
        for fields in ({},{'reply':{}},{'handled':True},{'adopted':True}):
            request.update(fields)
            self.assertTrue(self.busy(),fields)
        request['retired']=True
        self.assertFalse(self.busy())

    def test_canceled_request_with_worker_still_busy(self):
        self.tracker.requests[1]={'canceled':True}
        self.tracker.batches[1]={'requests':[1]}
        self.assertTrue(self.busy())
        self.tracker.batches.clear()
        self.assertFalse(self.busy())

    def test_canceled_held_request_waits_for_native_retirement(self):
        self.tracker.requests[1]={'canceled':True,'async_held':True}
        self.tracker.active[1]=self.tracker.requests[1]
        self.assertTrue(self.busy())
        self.tracker.requests[1]['retired']=True
        self.assertFalse(self.busy())

    def test_both_lanes_worker_attempts_and_queued_receipts(self):
        for field in ('batches','attempts','new_replies','new_request_ids'):
            with self.subTest(field=field):
                self.tracker=tracker()
                setattr(self.tracker,field,[1])
                self.assertTrue(self.busy())

    def test_publish_and_harvest_and_native_return_waits(self):
        for field in ('pending','slots','return_waits','new_proofs'):
            with self.subTest(field=field):
                self.publisher=publisher()
                setattr(self.publisher,field,[1])
                self.assertTrue(self.busy())

    def test_cluster_pending_slot(self):
        self.assertTrue(self.busy(pending={0:{'rid':1}}))

    def test_inflight_worker(self):
        self.service.sent=1
        self.assertTrue(self.busy())
        self.service.completed=1
        self.assertFalse(self.busy())

    def test_decoded_reply_and_errors_and_write_queue(self):
        for field in ('inputs','outputs','errors'):
            with self.subTest(field=field):
                self.service=service();self.services={'map':self.service}
                getattr(self.service,field).put(1)
                self.assertTrue(self.busy())

    def test_partial_ring_commit_and_closed_header(self):
        for state in ({'next_seq':1,'counter_extended':2},
                      {'next_seq':3,'counter_extended':2,'closed':True},
                      {'next_seq':1,'counter_extended':0,'waiting_header':True}):
            self.state=state
            self.assertTrue(self.busy())

    def test_unknown_shapes_retain_fast_poll(self):
        self.state={}
        self.assertTrue(self.busy())
        self.state={'next_seq':1,'counter_extended':0}
        self.tracker.active=None
        self.assertTrue(self.busy())
        self.tracker=tracker();self.publisher=SimpleNamespace()
        self.assertTrue(self.busy())
        self.publisher=publisher();self.services={'unknown':object()}
        self.assertTrue(self.busy())

    def test_continuous_held_activity_keeps_1000hz_nominal(self):
        poll=idle.IdlePoll();self.tracker.active[1]={'async_held':True}
        self.assertTrue(all(poll.delay(active=self.busy())==.001 for _ in range(1000)))

    def test_native_scope_ready_does_not_keep_host_poll_busy(self):
        self.tracker.active[1]={'ready_event':{},'async_held':False,
                              'not_dispatched':'unprepared_graph'}
        self.assertFalse(self.busy())
        self.tracker.active[1].pop('async_held')
        self.assertTrue(self.busy())

    def test_history_is_not_scanned_and_superseded_external_work_stays_busy(self):
        class History(dict):
            def values(self):raise AssertionError('history must not be scanned')
        self.tracker.requests=History({1:{'async_held':True}})
        self.tracker.retired_candidates=[1]
        self.assertFalse(self.busy())
        self.tracker.batches[1]={'requests':[1]}
        self.assertTrue(self.busy())
        self.tracker.batches.clear();self.publisher.pending=[1]
        self.assertTrue(self.busy())

    def test_actual_local_tracker_same_poll_supersession_filters_old_job(self):
        # Execute the selected material Tracker's real process() and its
        # same-poll dispatch filter. Numerical/owned-memory admission is stubbed
        # here; this fixture does not establish native GEN/HELD retirement.
        path=SERVICE/'source/candidates/ai-local-material-20261024/controller.py'
        source=ast.parse(path.read_text(encoding='utf-8'))
        definition=next(n for n in source.body if isinstance(n,ast.ClassDef) and n.name=='Tracker')
        scope={'Counter':Counter}
        exec(compile(ast.Module(body=[definition],type_ignores=[]),str(path),'exec'),scope)
        self.tracker=scope['Tracker']({(0,0):{'generation':1}},0)
        def admission(tracker,request,event,map_data):
            request['async_held']=bool(event['w13'])
            request.update(alternate_goals=[],allowed_regions=[],material_overrides=[])
            return None if request['async_held'] else 'native_scope'
        self.tracker._compatible=MethodType(admission,self.tracker)
        def event(kind,sequence,held=False):
            value={f'w{i}':0 for i in range(16)}
            value.update(kind=kind,sequence=sequence,sequence_extended=sequence,tid=1,w0=123)
            if kind==2:value['w13']=int(held)
            return value
        sent=[]
        self.tracker.process([event(1,1),event(2,3,True),event(1,5)],
            lambda *args:sent.append(args) or True,lambda:{})
        self.assertFalse(sent)
        self.assertTrue(self.tracker.requests[1]['async_held'])
        self.assertIs(self.tracker.active[123],self.tracker.requests[5])
        self.assertTrue(self.busy()) # new current input has not reached ready
        self.tracker.process([event(2,7,False)],lambda *args:True,lambda:{})
        self.assertFalse(self.busy()) # old historical ticket is not an owner
        self.publisher.return_waits[1]=('publication',0)
        self.assertTrue(self.busy()) # independent old external return remains

    def test_idle_one_second_reduces_wakeups_without_unbounded_delay(self):
        poll=idle.IdlePoll();elapsed=0;wakes=0
        while elapsed<1:
            delay=poll.delay(active=self.busy())
            self.assertLessEqual(delay,.004)
            elapsed+=delay;wakes+=1
        self.assertLessEqual(wakes,253)
        self.assertLessEqual(.004-.001,.003)

    def test_runtime_calls_are_host_loop_only(self):
        for name in ('local_runtime.py','cluster_runtime.py'):
            tree=ast.parse((JOINT/name).read_text(encoding='utf-8'))
            calls=[n for n in ast.walk(tree) if isinstance(n,ast.Call)
                and isinstance(n.func,ast.Attribute) and n.func.attr=='delay'
                and isinstance(n.func.value,ast.Name) and n.func.value.id=='idle_poll']
            self.assertEqual(len(calls),1,name)
            self.assertEqual({kw.arg for kw in calls[0].keywords},{'active','stopping'})
        lane=(JOINT/'lane.py').read_text(encoding='utf-8')
        self.assertIn('finished.wait(.02)',lane)


if __name__=='__main__':unittest.main()
