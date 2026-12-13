"""Host-only RNT1 tests; owned byte arrays, no process access."""
from pathlib import Path
import json
import struct
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
import publisher
import product_receipts
from session_guard import SessionGuard
from test_flow_ledger import Reader,Mailbox,Connection,BASE,request,save


def held(rid=1):
    r=request(rid,status='disconnected')
    r['ready_event']=dict(tid=91,sequence=rid+100)
    g=dict(resource=r['resource'],tid=91,ready_sequence=rid+100,
        owner=11,manager=22,start_pointer=0x10004,goal_pointer=0x10008,eligible=1)
    r['pending_registration']=dict(held=True,status='held',generation=g)
    r['reply']['portal_steps']=[]
    return r


class ReturnHostTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory();self.addCleanup(self.temp.cleanup)
        self.pubs=[];self.addCleanup(self.close)

    def close(self):
        for p in self.pubs:
            for f in (p.packet_file,p.proof_file,p.receipt_file):
                if f is not None:f.close()
            p._close_history()

    def make(self,r=None,debug=True):
        r=held() if r is None else r
        out=Path(self.temp.name)/str(len(self.pubs));out.mkdir()
        reader=Reader();mailbox=Mailbox()
        with patch.object(publisher,'DEBUG_ENABLED',debug):
            p=publisher.Publisher(reader,dict(allocation_base=BASE),{},out,None,save,mailbox)
        p.connection=Connection(reader,mailbox);p.connection.view=SimpleNamespace(nonce=834)
        t=SimpleNamespace(requests={r['request_id']:r},active={r['resource']:r},
            replies=[dict(request_id=r['request_id'])],events=[],counters={})
        self.pubs.append(p)
        return p,t,reader,r

    def proof(self,p,reader,reason=256,debug=True,mutate=None):
        index,entry=next(iter(p.slots.items()))
        proof=bytearray(entry['return_packet'])
        struct.pack_into('<I',proof,0,5);struct.pack_into('<I',proof,0x9c,reason)
        if mutate:mutate(proof)
        reader.slots[index]=(5,entry['cookie'])
        if debug:reply=dict(ok=True,proof=bytes(proof))
        else:
            raw=bytearray(1024)
            struct.pack_into('<6IQ',raw,0,product_receipts.MAGIC,1,1024,26,index,entry['cookie'],834)
            raw[32:288]=proof[:256]
            reply=dict(ok=True,receipt=bytes(raw))
        p.connection.harvest_hook=lambda ops:[reply]
        return proof

    def test_debug_and_normal_return_are_fallback_and_ledger_closed(self):
        for debug in (True,False):
            with self.subTest(debug=debug):
                p,t,reader,r=self.make(debug=debug)
                p.offer(t);self.assertIsNone(p.pending_abort)
                self.assertEqual(p.publications[-1]['kind'],'native_return')
                self.assertEqual(p.publications[-1]['node_count'],0)
                self.proof(p,reader,debug=debug);p.harvest()
                self.assertIsNone(p.pending_abort);self.assertFalse(p.stopping)
                self.assertEqual(p.counters['native_fallback_returned'],1)
                self.assertEqual(p.counters['adopted'],0);self.assertEqual(p.counters['terminal_adopted'],0)
                self.assertFalse(p.rejections);self.assertFalse(p.slots)
                self.assertTrue(r['async_held']);self.assertNotIn('canceled',r);self.assertNotIn('retired',r)
                self.assertEqual(p.proofs[-1]['native_returned'],True)
                self.assertNotIn('owner_snapshot',p.proofs[-1])
                guard=SessionGuard('local',{(123,456):{}},p.out,p.out,save)
                self.assertIsNone(guard.check(t,publisher=p))
                self.assertEqual(guard.summary()['heldNativeReturnAcknowledged'],1)
                p.done=True
                self.assertEqual(p.finalize(t)['counts'],dict(native_fallback_returned=1))

    def stale_terminal_request(self):
        r=held()
        r.update(xyz_bits=[0,0,0,0x41200000,0,0],config2c=0,config30=0,
            flag34=1,slope_mode=1)
        r['reply']=dict(status='negative_goal',terminal_reason='negative_goal',terminal_polygon=1,
            goal_material=0,goal_cost_bits=0xBF800000,cost=-1.0,polygon_path=[],portal_steps=[],
            **{key:r[key] for key in ('request_id','generation','start','goal','xyz_bits',
                'config2c','config30','flag34','slope_mode')})
        return r

    def test_stale_terminal_certificate_returns_to_native_and_is_not_adopted(self):
        r=self.stale_terminal_request();p,t,reader,r=self.make(r)
        stale=publisher.terminal_mailbox.StaleTerminalState('goal_material_reopened_or_changed')
        with patch.object(publisher.terminal_mailbox,'pack_terminal',side_effect=stale):p.offer(t)
        self.assertIsNone(p.pending_abort)
        self.assertEqual(p.publications[-1]['kind'],'native_return')
        self.assertEqual(p.publications[-1]['terminal_stale_native_return'],
            dict(reason='goal_material_reopened_or_changed'))
        self.assertEqual(p.counters['stale_terminal_native_return_prepared'],1)
        self.assertEqual(p.counters['adopted']+p.counters['terminal_adopted'],0)
        self.proof(p,reader,reason=256);p.harvest()
        self.assertIsNone(p.pending_abort)
        self.assertEqual(p.counters['native_fallback_returned'],1)
        self.assertEqual(p.counters['adopted']+p.counters['terminal_adopted'],0)
        self.assertEqual(p.flow.rows[r['request_id']]['state'],'native_fallback_returned')
        self.assertEqual(p.flow.rows[r['request_id']]['terminal_stale_native_return'],
            dict(reason='goal_material_reopened_or_changed'))
        self.assertEqual(p.proofs[-1]['terminal_stale_native_return'],
            dict(reason='goal_material_reopened_or_changed'))
        self.assertEqual(r['native_returned']['reject_reason'],256)

    def test_stale_terminal_return_rejects_path_or_untyped_pack_failures(self):
        r=self.stale_terminal_request();r['reply']['polygon_path']=[0,1]
        p,t,_,r=self.make(r)
        stale=publisher.terminal_mailbox.StaleTerminalState('goal_cost_reopened_or_changed')
        with patch.object(publisher.terminal_mailbox,'pack_terminal',side_effect=stale):p.offer(t)
        self.assertIsNotNone(p.pending_abort)
        self.assertIn('stale_terminal_native_return',p.pending_abort)
        self.assertFalse(p.connection.calls)
        self.assertEqual(p.counters['adopted']+p.counters['terminal_adopted'],0)

        r=self.stale_terminal_request();p,t,_,r=self.make(r)
        with patch.object(publisher.terminal_mailbox,'pack_terminal',side_effect=ValueError('other terminal failure')):
            p.offer(t)
        self.assertIsNotNone(p.pending_abort)
        self.assertIn('terminal_packet: other terminal failure',p.pending_abort)
        self.assertFalse(p.connection.calls)

    def test_duplicate_ack_remains_fallback(self):
        p,t,reader,r=self.make();p.offer(t);self.proof(p,reader,257);p.harvest()
        self.assertEqual(p.counters['native_return_duplicates'],1)
        self.assertEqual(p.counters['adopted'],0)

    def test_returned_generation_cannot_reoffer_or_adopt(self):
        p,t,reader,r=self.make();p.offer(t);self.proof(p,reader);p.harvest()
        r['reply']=dict(status='found',polygon_path=[0,1])
        t.replies.append(dict(request_id=r['request_id']));p.offer(t)
        self.assertEqual(p.counters['published'],1)
        self.assertEqual(p.counters['returned_generation_reoffer_ignored'],1)
        self.assertEqual(p.flow.rows[1]['state'],'native_fallback_returned')

    def test_release_or_reuse_is_retirement_without_return_ack(self):
        for reason in (10,11):
            p,t,reader,r=self.make();p.offer(t);self.proof(p,reader,reason);p.harvest()
            self.assertFalse(p.stopping);self.assertIsNone(p.pending_abort)
            self.assertNotIn('native_returned',r)
            self.assertEqual(p.counters['native_fallback_returned'],0)
            self.assertEqual(p.flow.rows[1]['state'],'native_retired_unused')

    def test_rejected_return_retains_held_abort(self):
        p,t,reader,r=self.make();p.offer(t);self.proof(p,reader,258);p.harvest()
        self.assertIn('native return rejected (258)',p.pending_abort)
        self.assertEqual(p.flow.rows[1]['state'],'owner_rejected')
        self.assertNotIn('native_returned',r)

    def test_timeout_uses_monotonic_and_existing_stop_debt(self):
        p,t,reader,r=self.make()
        with patch.object(publisher.time,'monotonic_ns',return_value=100):p.offer(t)
        with patch.object(publisher.time,'monotonic_ns',return_value=publisher.RETURN_WAIT_NS+100):p.harvest()
        self.assertIn('native return acknowledgement timed out',p.pending_abort)
        self.assertTrue(p.stopping);self.assertEqual(len(p.slots),1)
        self.assertNotIn('native_returned',r)
        self.assertEqual(p.flow.rows[1]['state'],'published_awaiting_proof')

    def test_cancel_before_timeout_does_not_forge_ack_or_abort(self):
        p,t,reader,r=self.make()
        with patch.object(publisher.time,'monotonic_ns',return_value=100):p.offer(t)
        r['canceled']=dict(sequence=200)
        with patch.object(publisher.time,'monotonic_ns',return_value=publisher.RETURN_WAIT_NS+100):p.harvest()
        self.assertIsNone(p.pending_abort);self.assertNotIn('native_returned',r)
        self.assertEqual(len(p.slots),1)

    def test_stopping_ready_slot_retains_debt_without_return_ack(self):
        p,t,reader,r=self.make()
        with patch.object(publisher.time,'monotonic_ns',return_value=100):p.offer(t)
        p.stopping=True;reader.stop=True
        with patch.object(publisher.time,'monotonic_ns',return_value=publisher.RETURN_WAIT_NS+100):p.harvest()
        self.assertIsNone(p.pending_abort);self.assertNotIn('native_returned',r)
        self.assertEqual(len(p.slots),1)
        self.assertEqual(p.flow.rows[1]['state'],'published_awaiting_proof')

    def test_pool_full_return_wait_is_bounded_before_publication(self):
        p,t,reader,r=self.make()
        p.slots={i:dict(cookie=i+90,resource=i+2000) for i in range(8)}
        reader.slots={i:(2,i+90) for i in range(8)}
        with patch.object(publisher.time,'monotonic_ns',return_value=100):p.offer(t)
        self.assertFalse(p.connection.calls);self.assertIsNone(p.pending_abort)
        with patch.object(publisher.time,'monotonic_ns',return_value=publisher.RETURN_WAIT_NS+100):p.offer(t)
        self.assertIn('native return publication timed out',p.pending_abort)
        self.assertTrue(p.stopping);self.assertEqual(len(p.slots),8)
        self.assertNotIn('native_returned',r)

    def test_queue_wait_and_published_wait_share_one_deadline(self):
        p,t,reader,r=self.make()
        with patch.object(publisher.time,'monotonic_ns',return_value=100):p.offer(t)
        self.assertFalse(p.return_waits)
        self.assertEqual(p.slots[0]['return_started_ns'],100)

    def test_migration_audit_preserves_distinct_fallback_and_retirement(self):
        import migration_review
        for reason in (256,257,10,11):
            with self.subTest(reason=reason):
                p,t,reader,r=self.make();p.offer(t);self.proof(p,reader,reason);p.harvest()
                p.done=True;p.finalize(t)
                summary=dict(requests_seen=1,counters=dict(dispatched=1,replies=1),
                    adoption=dict(published=1,adopted=0,output_verified=0,terminal_adopted=0,
                        terminal_consumed=0,terminal_released=0))
                report=migration_review._analyze('local',[r],[dict(kind=1)],
                    list(p.publications),list(p.proofs),summary,publication_counters=dict(p.counters))
                self.assertEqual(report['nativeFallbackReturned'],int(reason in (256,257)))
                self.assertEqual(report['actual']['successAdopted'],0)
                self.assertEqual(report['rejectedProofs'],int(reason in (10,11)))
                self.assertEqual(report['unclosedAttribution'],{})
                if reason==256:
                    self.assertEqual(report['notAdoptedByReason'],dict(native_fallback_returned=1))
                    self.assertEqual(report['pathSizes']['publishedSuccessCandidates']['known'],0)
                    r['native_returned']['cookie']=55
                    with self.assertRaisesRegex(ValueError,'acknowledgement binding'):
                        migration_review._analyze('local',[r],[dict(kind=1)],
                            list(p.publications),list(p.proofs),summary,publication_counters=dict(p.counters))

    def test_missing_registration_is_pack_rejection_and_keeps_held_stop(self):
        r=held();r.pop('pending_registration')
        p,t,reader,r=self.make(r);p.offer(t)
        self.assertIsNotNone(p.pending_abort)
        self.assertEqual(p.flow.rows[1]['state'],'pack_rejected')
        self.assertFalse(p.connection.calls)

    def test_returned_retired_request_archives_with_real_retirement_event(self):
        from test_local_rolling_retention import LocalRollingRetentionTests,event
        factory=LocalRollingRetentionTests()
        t,p,guard=factory.make(Path(self.temp.name)/'retention')
        self.addCleanup(factory.doCleanups)
        t.process([event(1,1,0x200000)],lambda *args:False,lambda:1)
        r=t.requests[1]
        r['reply']=dict(status='disconnected',polygon_path=[])
        r['native_returned']=dict(slot=0,cookie=1,ready_sequence=3,reject_reason=256)
        p.flow.mark(r,'native_fallback_returned')
        self.assertEqual(t.compact(p),0)
        t.process([event(3,7,0x200000)],lambda *args:False,lambda:3)
        self.assertEqual(t.compact(p),1)
        self.assertTrue(t.tombstones.contains(1));self.assertNotIn(1,t.requests)

    def test_invalid_full_or_compact_side_effect_fails(self):
        for debug in (True,False):
            p,t,reader,r=self.make(debug=debug);p.offer(t)
            self.proof(p,reader,debug=debug,mutate=lambda b:struct.pack_into('<I',b,0xa4,1))
            with self.assertRaises(ValueError):p.harvest()
            self.assertEqual(p.flow.rows[1]['state'],'proof_invalid')
            self.assertNotIn('native_returned',r)

    def test_nonempty_disconnected_and_other_errors_still_stop(self):
        for status,path in (('disconnected',[0,1]),('worker_error',[])):
            r=held();r['reply'].update(status=status,polygon_path=path)
            p,t,reader,r=self.make(r);p.offer(t)
            self.assertIn('unsupported worker result',p.pending_abort)
            self.assertFalse(p.connection.calls)

    def test_guard_does_not_accept_unbound_return_claim(self):
        p,t,reader,r=self.make()
        guard=SessionGuard('local',{(123,456):{}},p.out,p.out,save)
        proof=dict(request_id=1,slot=0,cookie=1,kind='native_return',state=5,
            adopted=False,output=False,native_returned=True,reject_reason=256)
        self.assertEqual(guard.check(t,proofs=[proof])['reason'],'native_return_proof_invalid')


if __name__=='__main__':unittest.main(verbosity=2)
