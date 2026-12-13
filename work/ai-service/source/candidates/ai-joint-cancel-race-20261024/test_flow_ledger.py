"""Real Publisher control/journal APIs with owned artificial mailbox responses."""
from collections import deque
import hashlib
import json
from pathlib import Path
import struct
import tempfile
import time
from types import SimpleNamespace
import unittest
from unittest.mock import patch

import publisher
from flow_ledger import FlowLedger
import migration_review

HERE=Path(__file__).resolve().parent
BASE=0x10000000


def save(path,value):Path(path).write_text(json.dumps(value,indent=2),encoding='utf-8')

def request(rid,*,held=True,status='found',retired=False,resource=None):
    r=dict(request_id=rid,generation=rid,resource=resource or rid+1000,async_held=held,
        tree=123,cost_object=456,map_generation=1,input_event=dict(w1=11,w2=22),
        start=0,goal=1,received=dict(host_ns=time.perf_counter_ns()),batch_id=rid,ready_event={})
    if retired:r['retired']={'sequence':rid+2}
    r['reply']=dict(status=status,polygon_path=[0,1] if status=='found' else [])
    return r


class Reader:
    def __init__(self):self.slots={};self.stop=False;self.reads=[]
    def slot_headers(self,base):
        if base!=BASE:raise AssertionError(('unexpected allocation',base))
        self.reads.append((base,64))
        return tuple(self.slots.get(i,(0,0)) for i in range(8))
    def read(self,address,size):
        self.reads.append((address,size))
        if address==BASE+0x4c:return struct.pack('<I',self.stop)
        if address==BASE:
            b=bytearray(0x54);b[:8]=b'BF2HSP01';struct.pack_into('<I',b,12,not self.stop)
            struct.pack_into('<4I',b,0x44,2,1,self.stop,1 if self.stop else 0)
            return bytes(b[:size])
        if BASE+0x410000<=address<BASE+0x490000 and size==8:
            return struct.pack('<2I',*self.slots.get((address-BASE-0x410000)//65536,(0,0)))
        raise AssertionError(('unexpected engine read',address,size))


class Mailbox:
    SLOT_COUNT=8;MAX_NODES=201;NODES=0x8000
    def __init__(self):
        self.requests={};self.rejected=set();self.fail_verify=None
        self.reject_reasons={};self.decode_overrides={}
    @staticmethod
    def slot_address(base,index):return base+0x410000+65536*index
    def pack_plan(self,plan,r,reader,base,index):
        self.requests[r['request_id']]=r
        b=bytearray(65536);struct.pack_into('<2I',b,0,1,r['request_id']);return bytes(b)
    def prepare(self,plan,r,packet):return dict(cookie=r['request_id'])
    def proof(self,cookie):
        b=bytearray(65536);struct.pack_into('<2I',b,0,5 if cookie in self.rejected else 4,cookie);return bytes(b)
    def decode(self,proof):
        _,cookie=struct.unpack_from('<2I',proof);r=self.requests[cookie]
        adopted=cookie not in self.rejected
        reason=self.reject_reasons.get(cookie,10)
        return dict(adopt_committed=int(adopted),state=4 if adopted else 5,skip_count=int(adopted),
            adoption_attempts=int(adopted),
            release_count=int(adopted),release_owner=11,proof_error=0,result_after_release=0,
            scratch_begin_after_release=0,scratch_end_after_release=0,consume_post_count=int(adopted),
            output_rows=[dict(polygon_id=0,previous_polygon_id=0xffffffff,xyz_bits=[0,0,0]),
                         dict(polygon_id=1,previous_polygon_id=0,xyz_bits=[0,0,0])],output_cost_bits=0,
            reject_reason=0 if adopted else reason,reject_name='none' if adopted else
                'retired_unused' if reason==10 else 'specific_native_error')|self.decode_overrides.get(cookie,{})
    def verify_snapshot(self,proof,expected):
        if self.fail_verify:self.fail_verify(proof)
        return dict(verified=True,word_count=1,fault_code=0,cost_verified=True,cost_count=2,cost_fault_code=0)
    def metrics(self):return {}
    def close(self,reader):pass


class Connection:
    def __init__(self,reader,mailbox):self.reader=reader;self.mailbox=mailbox;self.calls=[];self.publish_hook=None;self.harvest_hook=None
    def call_many(self,ops,raise_on_error=False):
        self.calls.append(ops)
        if ops[0]['op']==1:
            if self.publish_hook:return self.publish_hook(ops)
            for op in ops:self.reader.slots[op['slot']]=(2,op['cookie'])
            return [dict(ok=True) for _ in ops]
        if self.harvest_hook:return self.harvest_hook(ops)
        return [dict(ok=True,proof=self.mailbox.proof(op['cookie'])) for op in ops]
    def finish(self):return True


def plan(r,answer,geometry,base,generation,*,compact=False):
    return dict(node_count=2,request_echo=dict(owner=11),nodes=[dict(polygon=i,xyz_bits=[0,0,0],f_bits=0) for i in (0,1)])


class PublisherFlowTests(unittest.TestCase):
    def setUp(self):
        self.directory=tempfile.TemporaryDirectory();self.addCleanup(self.directory.cleanup)
        self.patches=[patch.object(publisher,'plan_module',SimpleNamespace(build_plan=plan,metrics=lambda:{},close=lambda x:None)),
            patch('product_numeric_audit.check',lambda plan:True)]
        for p in self.patches:p.start();self.addCleanup(p.stop)
        self.publishers=[];self.addCleanup(self.close_files)

    def close_files(self):
        for p in self.publishers:
            for f in (p.packet_file,p.proof_file):
                if not f.closed:f.close()
            p._close_history()

    def make(self,rows):
        folder=Path(self.directory.name)/str(len(self.publishers));folder.mkdir()
        reader=Reader();mailbox=Mailbox()
        p=publisher.Publisher(reader,dict(allocation_base=BASE),{(123,456):{}},folder,None,save,mailbox)
        p.connection=Connection(reader,mailbox);self.publishers.append(p)
        tracker=SimpleNamespace(requests={r['request_id']:r for r in rows},
            active={r['resource']:r for r in rows if not r.get('retired')},
            replies=[dict(request_id=r['request_id']) for r in rows])
        return p,tracker,reader,mailbox

    def test_held_unsupported_aborts_without_publishing_prepared_prefix(self):
        p,t,_,_=self.make([request(1),request(2,status='worker_error')]);p.offer(t)
        self.assertIn('unsupported worker result worker_error',p.pending_abort)
        self.assertEqual(p.connection.calls,[]);self.assertEqual(p.packet_file.tell(),0)
        self.assertEqual(p.flow.rows[1]['state'],'stopped_prepared')
        self.assertEqual(p.flow.rows[2]['state'],'unsupported_result')
        self.assertEqual(t.requests[2]['pending_host_failure']['stage'],'publisher')

    def test_opportunistic_unsupported_does_not_abort(self):
        p,t,_,_=self.make([request(1,held=False,status='disconnected')]);p.offer(t)
        self.assertIsNone(p.pending_abort);self.assertEqual(p.flow.rows[1]['state'],'unsupported_result')

    def test_retired_held_reply_is_discarded_explicitly(self):
        p,t,_,_=self.make([request(1,retired=True,status='disconnected')]);p.offer(t)
        self.assertIsNone(p.pending_abort);self.assertEqual(p.flow.rows[1]['state'],'inactive_before_publish')

    def test_pack_failure_aborts_only_active_held(self):
        for held in (False,True):
            p,t,_,_=self.make([request(1,held=held)])
            with patch.object(publisher.plan_module,'build_plan',side_effect=ValueError('specific preparation error')):p.offer(t)
            self.assertEqual(bool(p.pending_abort),held)
            self.assertEqual(p.flow.rows[1]['state'],'pack_rejected')
            self.assertEqual(p.pack_failures.snapshot()['total'],1)

    def defer_generation_changed(self,status):
        p,t,reader,mailbox=self.make([request(1,status=status)])
        r=t.requests[1];r['owner']=11
        changed=publisher.terminal_mailbox.GenerationChanged((1,2,11,22),(1,3,11,22))
        with patch.object(publisher,'terminal_request',return_value=r), \
             patch.object(publisher.terminal_mailbox,'pack_terminal',side_effect=changed), \
             patch.object(mailbox,'pack_plan',side_effect=changed):
            p.offer(t)
        self.assertIsNone(p.pending_abort);self.assertFalse(p.stopping)
        self.assertEqual(p.flow.rows[1]['state'],'awaiting_publication_retirement')
        self.assertEqual(p.flow.snapshot()['unclosed'],1)
        self.assertEqual(list(p.pending),[1]);self.assertFalse(p.slots)
        self.assertEqual(p.connection.calls,[]);self.assertEqual(p.packet_file.tell(),0)
        self.assertEqual(p.counters['adopted']+p.counters['terminal_adopted'],0)
        return p,t,reader,mailbox,r

    def test_generation_changed_waits_for_exact_native_retirement_without_repacking(self):
        for status in ('found','negative_goal'):
            with self.subTest(status=status):
                p,t,_,mailbox,r=self.defer_generation_changed(status)
                with patch.object(mailbox,'pack_plan',side_effect=AssertionError('stale work repacked')), \
                     patch.object(publisher.terminal_mailbox,'pack_terminal',side_effect=AssertionError('stale terminal repacked')):
                    p.offer(t)
                    r['retired']=dict(kind=7,w0=r['resource'],w10=12,sequence_extended=2)
                    p.offer(t)
                    self.assertEqual(p.flow.rows[1]['state'],'awaiting_publication_retirement')
                    self.assertIn('publication_retirement_wait',r)
                    r['retired']['w10']=r['owner']
                    p.offer(t)
                self.assertNotIn('publication_retirement_wait',r)
                self.assertFalse(p.pending);self.assertEqual(p.connection.calls,[])
                self.assertEqual(p.flow.rows[1]['state'],'inactive_before_publish')
                self.assertEqual(p.flow.snapshot()['unclosed'],0)
                self.assertEqual(p.counters['publication_retirement_confirmed'],1)
                self.assertEqual(p.counters['adopted']+p.counters['terminal_adopted'],0)

    def test_generation_changed_timeout_remains_unresolved_without_publication(self):
        p,t,_,_,r=self.defer_generation_changed('negative_goal')
        deadline=r['publication_retirement_wait']['started_ns']+publisher.RETURN_WAIT_NS
        with patch.object(publisher.time,'monotonic_ns',return_value=deadline), \
             self.assertRaisesRegex(RuntimeError,'without matching retirement'):
            p.offer(t)
        self.assertEqual(p.flow.snapshot()['unclosed'],1)
        self.assertIn('publication_retirement_wait',r)
        self.assertEqual(p.connection.calls,[]);self.assertEqual(p.packet_file.tell(),0)

    def test_publisher_closure_preserves_unconfirmed_publication_retirement_debt(self):
        p,t,reader,_,r=self.defer_generation_changed('negative_goal')
        p.flow.stop_observed();p.done=True
        before=len(reader.reads);flow=p.finalize(t)
        self.assertEqual(len(reader.reads),before)
        self.assertEqual(flow['counts'],dict(awaiting_publication_retirement=1))
        self.assertEqual(flow['unclosed'],1)
        self.assertEqual(r['publication_outcome']['state'],'awaiting_publication_retirement')
        summary=dict(requests_seen=1,counters=dict(dispatched=1,replies=1),
            adoption=dict(published=0,adopted=0,output_verified=0,terminal_adopted=0,
                terminal_consumed=0,terminal_released=0))
        report=migration_review._analyze('local',[r],[dict(kind=1)],[],[],summary)
        self.assertEqual(report['actual']['successAdopted']+report['actual']['terminalAdopted'],0)
        self.assertEqual(report['notAdoptedRequests'],1)
        self.assertEqual(report['publisherFlow']['counts'],flow['counts'])

    def test_resource_occupied_requeues_held_without_duplicate_dispatch(self):
        p,t,reader,_=self.make([request(1)]);p.slots[7]=dict(cookie=99,resource=t.requests[1]['resource'])
        reader.slots[7]=(2,99);p.offer(t)
        self.assertEqual(list(p.pending),[1]);self.assertEqual(p.connection.calls,[])
        p.offer(t);self.assertEqual(list(p.pending),[1]);self.assertEqual(p.reply_cursor,1)
        del p.slots[7];p.offer(t)
        self.assertEqual(len(p.publications),1);self.assertFalse(p.pending)
        self.assertEqual(p.flow.rows[1]['state'],'published_awaiting_proof')

    def test_opportunistic_resource_busy_retains_old_skip_policy(self):
        p,t,reader,_=self.make([request(1,held=False)]);p.slots[7]=dict(cookie=99,resource=t.requests[1]['resource'])
        reader.slots[7]=(2,99);p.offer(t)
        self.assertFalse(p.pending);self.assertEqual(p.flow.rows[1]['state'],'resource_busy_skipped')

    def test_pool_full_and_post_stop_replies_finalize_without_reads(self):
        p,t,reader,_=self.make([request(1)])
        p.slots={i:dict(cookie=90+i,resource=3000+i) for i in range(8)}
        reader.slots={i:(2,90+i) for i in range(8)};p.offer(t)
        self.assertEqual(list(p.pending),[1]);p.flow.stop_observed();p.done=True
        r=request(2);r['received']['host_ns']=p.flow.stop_observed_ns+1;t.requests[2]=r;t.replies.append(dict(request_id=2))
        before=len(reader.reads);result=p.finalize(t)
        self.assertEqual(len(reader.reads),before);self.assertEqual(result['requests'],2)
        self.assertEqual(t.requests[1]['publication_outcome']['state'],'stopped_queued')
        self.assertEqual(t.requests[2]['publication_outcome']['state'],'reply_unoffered_at_owner_stop')
        self.assertTrue(t.requests[2]['publication_outcome']['received_after_stop'])

    def test_publish_partial_error_preserves_acknowledged_prefix_and_journal(self):
        p,t,_,_=self.make([request(1),request(2)])
        def partial(ops):
            exc=RuntimeError('uncertain publisher stream');exc.responses=[dict(ok=True)];raise exc
        p.connection.publish_hook=partial
        with self.assertRaisesRegex(RuntimeError,'uncertain publisher stream'):p.offer(t)
        self.assertEqual(len(p.publications),1);self.assertEqual(p.packet_file.tell(),2*(16+65536))
        self.assertEqual(p.flow.rows[1]['state'],'published_awaiting_proof')
        self.assertEqual(p.flow.rows[2]['state'],'transport_uncertain')

    def test_confirmed_stop_rejection_is_explicit_without_held_fault(self):
        p,t,reader,_=self.make([request(1)])
        def stopped(ops):
            reader.stop=True
            return [dict(ok=False,state_changed=False,state_before=0,state_after=0,
                error='publishing is disabled/stopping or publisher lifetime is not pinned')]
        p.connection.publish_hook=stopped;p.offer(t)
        self.assertIsNone(p.pending_abort);self.assertTrue(p.stopping)
        self.assertEqual(p.flow.rows[1]['state'],'publisher_rejected')
        self.assertEqual(p.packet_file.tell(),0)

    def test_unexpected_publish_rejection_notifies_held_policy(self):
        p,t,_,_=self.make([request(1)])
        p.connection.publish_hook=lambda ops:[dict(ok=False,error='specific rejected request')]
        with self.assertRaisesRegex(RuntimeError,'without confirmed pinned stop'):p.offer(t)
        self.assertIn('specific rejected request',p.pending_abort)
        self.assertEqual(t.requests[1]['pending_host_failure']['stage'],'publisher')

    def test_true_verified_rejection_aborts_active_held_only(self):
        for retired in (False,True):
            p,t,reader,mailbox=self.make([request(1)]);p.offer(t)
            if retired:t.requests[1]['retired']={'sequence':3};t.active.clear()
            mailbox.rejected.add(1);mailbox.reject_reasons[1]=5;reader.slots[0]=(5,1);p.harvest()
            self.assertEqual(bool(p.pending_abort),not retired)
            self.assertEqual(p.flow.rows[1]['state'],'owner_rejected')

    def test_matched_unused_retirement_before_cancel_log_does_not_abort(self):
        for status in ('found','negative_goal'):
            p,t,reader,mailbox=self.make([request(1,status=status)])
            def pack_terminal(bound,answer,rd,base,slot):
                mailbox.requests[bound['request_id']]=bound
                b=bytearray(65536);struct.pack_into('<2I',b,0,1,bound['request_id']);return bytes(b)
            def terminal_proof(blob,answer):return mailbox.decode(blob)|dict(terminal_consumed=0)
            with patch.object(publisher.terminal_mailbox,'pack_terminal',side_effect=pack_terminal),\
                 patch.object(publisher.terminal_mailbox,'verify_terminal',side_effect=terminal_proof):
                p.offer(t);mailbox.rejected.add(1);reader.slots[0]=(5,1);p.harvest()
            self.assertIsNone(p.pending_abort);self.assertFalse(p.stopping)
            self.assertEqual(p.flow.rows[1]['state'],'native_retired_unused')
            self.assertEqual(p.counters['native_retired_unused'],1)
            self.assertEqual(p.rejections['retired_unused'],1)
            self.assertTrue(p.proofs[0]['native_retired_unused'])
            self.assertEqual(p.counters['adopted']+p.counters['terminal_adopted'],0)
            self.assertNotIn('retired',t.requests[1]);self.assertNotIn('canceled',t.requests[1])
            self.assertIs(t.active[t.requests[1]['resource']],t.requests[1])
            # A new normal reply is processed before the old cancel log arrives.
            r2=request(2);t.requests[2]=r2;t.active[r2['resource']]=r2;t.replies.append(dict(request_id=2))
            p.offer(t);reader.slots[0]=(4,2);p.harvest()
            self.assertIsNone(p.pending_abort);self.assertEqual(p.counters['adopted'],1)
            self.assertEqual(p.flow.rows[2]['state'],'adopted_success')

    def test_only_exact_unused_shape_is_nonfatal(self):
        for overrides in (dict(adoption_attempts=1),dict(proof_error=1),dict(release_count=1),dict(consume_post_count=1)):
            p,t,reader,mailbox=self.make([request(1)])
            p.offer(t);mailbox.rejected.add(1);mailbox.decode_overrides[1]=overrides
            reader.slots[0]=(5,1);p.harvest()
            self.assertIsNotNone(p.pending_abort,overrides)
            self.assertFalse(p.proofs[0]['native_retired_unused'])
            self.assertEqual(p.flow.rows[1]['state'],'owner_rejected')
        for reason in (5,9):
            p,t,reader,mailbox=self.make([request(1)])
            p.offer(t);mailbox.rejected.add(1);mailbox.reject_reasons[1]=reason
            reader.slots[0]=(5,1);p.harvest()
            self.assertIsNotNone(p.pending_abort)
            self.assertFalse(p.proofs[0]['native_retired_unused'])

    def test_unused_classifier_uses_proof_attempts_if_decoder_omits_alias(self):
        proof=bytearray(65536);d=dict(state=5,reject_reason=10,adopt_committed=0,skip_count=0,
            consume_post_count=0,release_count=0,proof_error=0)
        self.assertTrue(publisher._is_retired_unused(d,proof))
        struct.pack_into('<I',proof,0xA0,1)
        self.assertFalse(publisher._is_retired_unused(d,proof))

    def test_success_proof_and_finalized_ledger_binding(self):
        p,t,reader,_=self.make([request(1)]);p.offer(t);reader.slots[0]=(4,1);p.harvest()
        self.assertEqual(p.flow.rows[1]['state'],'adopted_success')
        reader.stop=True;self.assertTrue(p.check_stop());p.finish();result=p.finalize(t)
        self.assertEqual(result['counts'],dict(adopted_success=1));self.assertEqual(result['unclosed'],0)
        self.assertEqual(p.proof_file.closed,True)

    def test_terminal_proof_records_distinct_verified_outcome(self):
        p,t,reader,mailbox=self.make([request(1,status='negative_goal')])
        def pack_terminal(bound,answer,rd,base,slot):
            mailbox.requests[bound['request_id']]=bound
            b=bytearray(65536);struct.pack_into('<2I',b,0,1,bound['request_id']);return bytes(b)
        def terminal_proof(blob,answer):
            return mailbox.decode(blob)|dict(consume_post_count=0,terminal_consumed=1)
        with patch.object(publisher.terminal_mailbox,'pack_terminal',side_effect=pack_terminal),\
             patch.object(publisher.terminal_mailbox,'verify_terminal',side_effect=terminal_proof):
            p.offer(t);reader.slots[0]=(4,1);p.harvest()
        self.assertEqual(p.flow.rows[1]['state'],'adopted_terminal')
        self.assertEqual(p.counters['terminal_adopted'],1)
        self.assertEqual(p.counters['terminal_consumed'],p.counters['terminal_released'])

    def test_bad_first_proof_still_journals_full_acknowledged_batch(self):
        p,t,reader,mailbox=self.make([request(1),request(2)]);p.offer(t)
        reader.slots={0:(4,1),1:(4,2)}
        mailbox.fail_verify=lambda proof: (_ for _ in ()).throw(ValueError('specific invalid witness'))
        with self.assertRaisesRegex(ValueError,'specific invalid witness'):p.harvest()
        self.assertEqual(p.proof_file.tell(),2*(16+65536))
        self.assertEqual(p.flow.rows[1]['state'],'proof_invalid')
        self.assertEqual(p.flow.rows[2]['state'],'published_awaiting_proof')

    def test_ledger_requires_closed_publisher_and_records_no_dispatch(self):
        flow=FlowLedger();r=dict(request_id=1,generation=1,resource=1001)
        t=SimpleNamespace(requests={1:r})
        with self.assertRaises(RuntimeError):flow.finalize(t,publisher_done=False)
        result=flow.finalize(t,publisher_done=True)
        self.assertEqual(result['counts'],dict(not_dispatched=1))
        with self.assertRaises(RuntimeError):flow.finalize(t,publisher_done=True)

    def test_migration_uses_explicit_tail_decision_and_rejects_partial_flow(self):
        r=request(1);r['publication_outcome']=dict(request_id=1,generation=1,resource=r['resource'],
            state='reply_unoffered_at_owner_stop',reason='not_observed_by_publisher_before_closure')
        summary=dict(requests_seen=1,counters=dict(dispatched=1,replies=1),adoption=dict(published=0,
            adopted=0,output_verified=0,terminal_adopted=0,terminal_consumed=0,terminal_released=0))
        value=migration_review._analyze('local',[r],[dict(kind=1)],[],[],summary)
        self.assertEqual(value['unclosedAttribution'],{})
        self.assertEqual(value['publisherFlow']['recordedRequests'],1)
        r2=request(2);bad=dict(summary,requests_seen=2)
        with self.assertRaisesRegex(ValueError,'partial'):
            migration_review._analyze('local',[r,r2],[dict(kind=1),dict(kind=1)],[],[],bad)


if __name__=='__main__':
    suite=unittest.defaultTestLoader.loadTestsFromTestCase(PublisherFlowTests)
    result=unittest.TextTestRunner(verbosity=2).run(suite)
    files=('publisher.py','flow_ledger.py','migration_review.py','test_flow_ledger.py')
    marker=dict(passed=result.wasSuccessful(),testsRun=result.testsRun,failures=len(result.failures),
        errors=len(result.errors),identity={n:hashlib.sha256((HERE/n).read_bytes()).hexdigest() for n in files},
        scope='Actual Publisher/journal/control APIs over explicit owned fake mailbox responses; not native or game acceptance.')
    (HERE/'FLOW_LEDGER_VALIDATION.json').write_text(json.dumps(marker,indent=2),encoding='utf-8')
    if not marker['passed']:raise SystemExit(1)
