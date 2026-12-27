"""Measured packet limits and per-request RNT1 recovery over owned fixtures."""
from copy import deepcopy
import ctypes
import struct
import importlib.util
from pathlib import Path
from types import SimpleNamespace
import unittest
from unittest.mock import patch
import publisher
import test_native_return_host as return_tests
import test_flow_ledger as flow_tests

CANDIDATES=Path(__file__).resolve().parent.parent
spec=importlib.util.spec_from_file_location('_capacity_mailbox_fixture',CANDIDATES/'ai-owned-cost-host-20261024/mailbox.py')
mailbox=importlib.util.module_from_spec(spec);spec.loader.exec_module(mailbox)

class PacketFreezeTests(unittest.TestCase):
    def test_descriptor_before_freeze_and_private_lifetime(self):
        keys = ('polygons', 'vertices', 'vertex_indices', 'neighbors')
        plan = dict(map_descriptor=dict(counts=dict(zip(keys, range(4))),
                                        pointers=dict(zip(keys, range(4, 8)))))
        buf = ctypes.create_string_buffer(b'x'*65536, 65536)
        with patch.object(mailbox._backend, 'pack_buffer', return_value=buf):
            result = mailbox.pack_plan(plan, {}, None, 0)
        self.assertIs(type(result), bytes)
        expected = bytearray(b'x'*65536)
        struct.pack_into('<8I', expected, mailbox.SNAPSHOT_DESCRIPTOR, *range(8))
        buf[0] = b'z'
        self.assertEqual(result, expected)

    def test_native_failure_precedes_bad_descriptor(self):
        with patch.object(mailbox._backend, 'pack_buffer', side_effect=ValueError('invalid slot index')):
            with self.assertRaisesRegex(ValueError, 'invalid slot index'):
                mailbox.pack_plan({}, {}, None, 0)


class PacketCapacityReturnTests(unittest.TestCase):
    def setUp(self):
        self.fixture=return_tests.ReturnHostTests(methodName='runTest');self.fixture.setUp();self.addCleanup(self.fixture.doCleanups)

    @staticmethod
    def capacity(nodes=2):
        return dict(schema='BF2_PACKET_CAPACITY_V1',field='validation_bytes',actual=16544,limit=16384,
                    validation_words=2710,validation_bytes=16544,validation_ranges=713,path_nodes=nodes)

    def make(self,debug=True):
        r=return_tests.held();r['reply'].update(status='found',polygon_path=[0,1],portal_steps=[0])
        p,t,reader,r=self.fixture.make(r,debug)
        p.geometries={(r['tree'],r['cost_object']):{}}
        p.mailbox.PacketCapacityError=mailbox.PacketCapacityError
        return p,t,reader,r

    def offer(self,p,t,error):
        with patch.object(publisher,'plan_module',SimpleNamespace(build_plan=flow_tests.plan)), \
             patch('product_numeric_audit.check',lambda plan:True), \
             patch.object(p.mailbox,'pack_plan',side_effect=error):p.offer(t)

    def test_capacity_found_reply_is_preserved_and_return_ack_never_counts_as_adopted(self):
        for debug in (True,False):
            with self.subTest(debug=debug):
                p,t,reader,r=self.make(debug);answer=deepcopy(r['reply'])
                self.offer(p,t,mailbox.PacketCapacityError('path validation byte capacity',self.capacity()))
                self.assertIsNone(p.pending_abort);self.assertFalse(p.stopping)
                self.assertEqual(r['reply'],answer)
                self.assertEqual(p.publications[-1]['kind'],'native_return')
                self.assertEqual(p.publications[-1]['native_return_capacity'],self.capacity())
                self.assertEqual(p.pack_failures.snapshot()['total'],1)
                self.fixture.proof(p,reader,debug=debug);p.harvest()
                self.assertEqual(p.counters['native_fallback_returned'],1)
                self.assertEqual(p.counters['capacity_native_returned'],1)
                self.assertEqual(p.counters['adopted'],0)
                self.assertEqual(p.counters['terminal_adopted'],0)
                self.assertEqual(p.flow.rows[1]['state'],'native_fallback_returned')

    def test_plain_error_even_with_capacity_text_still_stops(self):
        p,t,_,r=self.make();self.offer(p,t,ValueError('path validation byte capacity'))
        self.assertIsNotNone(p.pending_abort);self.assertFalse(p.publications)
        self.assertNotIn('native_return_capacity',r)

    def test_capacity_ack_reject_and_timeout_preserve_protection(self):
        for action in ('reject','timeout'):
            with self.subTest(action=action):
                p,t,reader,r=self.make();self.offer(p,t,mailbox.PacketCapacityError('path validation byte capacity',self.capacity()))
                if action=='reject':self.fixture.proof(p,reader,258);p.harvest()
                else:
                    entry=next(iter(p.slots.values()))
                    with patch.object(publisher.time,'monotonic_ns',return_value=entry['return_started_ns']+publisher.RETURN_WAIT_NS):p.harvest()
                self.assertIsNotNone(p.pending_abort);self.assertNotIn('native_returned',r)
                self.assertEqual(p.counters['capacity_native_returned'],0)
                if action=='timeout':self.assertEqual(len(p.slots),1)

    def test_capacity_on_invalid_plan_or_unheld_request_is_not_returned(self):
        p,t,_,r=self.make()
        with patch.object(publisher.plan_module,'build_plan',side_effect=mailbox.PacketCapacityError('path validation byte capacity',self.capacity())):p.offer(t)
        self.assertIsNotNone(p.pending_abort);self.assertFalse(p.publications)
        p,t,_,r=self.make();r['async_held']=False
        self.offer(p,t,mailbox.PacketCapacityError('path validation byte capacity',self.capacity()))
        self.assertIsNone(p.pending_abort);self.assertFalse(p.publications)
        self.assertNotIn('native_return_capacity',r)

    def test_return_capacity_contract_rejects_wrong_or_nonmeasured_evidence(self):
        r=return_tests.held();r['reply'].update(status='found',polygon_path=[0,1])
        for updates in (dict(actual=16384),dict(field='identity'),dict(path_nodes=3),dict(limit=True)):
            evidence=self.capacity();evidence.update(updates)
            with self.subTest(updates=updates),self.assertRaises(ValueError):publisher.return_mailbox.pack(r,r['reply'],capacity=evidence)

    def test_adjacent_encoding_capacity_boundary_is_not_node_count(self):
        # 1365 isolated DWORDs take16380B; one more takes16392B. All values and
        # addresses are valid, with a raw word count far below4096.
        words={0x20000000+i*8:i for i in range(1365)}
        self.assertEqual(len(mailbox.encode_checks(words)),16380)
        words[0x20000000+1365*8]=1365
        with self.assertRaisesRegex(ValueError,'byte capacity'):mailbox.encode_checks(words)

    def test_native_capacity_message_must_match_recomputed_owned_size(self):
        plan=dict(request_echo=dict(start=1,goal=2,xyz_bits=[0]*6),node_count=2)
        r=dict(pending_registration=dict(held=True,generation=dict(start_pointer=0x10000,goal_pointer=0x11000)))
        helper=SimpleNamespace(validation_spans=lambda p:dict(spans=[dict(address=0x20000000,expected_hex='00000000')]))
        with patch.object(mailbox,'_plan_helper',return_value=helper):
            self.assertIsNone(mailbox.measured_capacity(plan,r,'path validation byte capacity'))
            self.assertIsNone(mailbox.measured_capacity(plan,r,'request generation changed before publication'))
        helper.validation_spans=lambda p:dict(spans=[dict(address=0x20000000+i*8,expected_hex='00000000') for i in range(1400)])
        with patch.object(mailbox,'_plan_helper',return_value=helper):
            value=mailbox.measured_capacity(plan,r,'path validation byte capacity')
            self.assertGreater(value['actual'],value['limit'])
            self.assertEqual(value['field'],'validation_bytes')
        helper.validation_spans=lambda p:dict(spans=[dict(address=0x20000001,expected_hex='00000000')])
        with patch.object(mailbox,'_plan_helper',return_value=helper),self.assertRaisesRegex(ValueError,'invalid validation word'):
            mailbox.measured_capacity(plan,r,'path validation byte capacity')

    def long_reply(self,n=202):
        p,t,reader,r=self.make();r['goal']=n-1;r['ready_event']['w2']=1000
        r['reply'].update(request_id=r['request_id'],generation=r['generation'],start=r['start'],goal=r['goal'],
            polygon_path=list(range(n)),portal_steps=[dict(polygon=i,ordinal=0,destination=i+1) for i in range(n-1)])
        p.mailbox.path_capacity=mailbox.path_capacity
        return p,t,reader,r

    def test_node_upper_limit_uses_same_return_without_calling_plan_or_adoption(self):
        p,t,reader,r=self.long_reply();answer=deepcopy(r['reply'])
        self.assertIsNone(mailbox.path_capacity(r,dict(answer,polygon_path=list(range(201)))))
        with patch.object(publisher.plan_module,'build_plan',side_effect=AssertionError('overlong route must not build nodes')):p.offer(t)
        self.assertIsNone(p.pending_abort);self.assertEqual(r['reply'],answer)
        self.assertEqual(r['native_return_capacity']['field'],'path_nodes')
        self.assertEqual((r['native_return_capacity']['actual'],r['native_return_capacity']['limit']),(202,201))
        self.fixture.proof(p,reader);p.harvest()
        self.assertEqual(p.counters['capacity_native_returned'],1);self.assertEqual(p.counters['adopted'],0)

    def test_node_capacity_queue_timeout_starts_even_when_all_slots_occupied(self):
        p,t,reader,r=self.long_reply()
        for index in range(8):
            p.slots[index]=dict(cookie=99,resource=7000+index,kind='found')
            reader.slots[index]=(2,99)
        with patch.object(publisher.time,'monotonic_ns',return_value=100):p.offer(t)
        self.assertIsNone(p.pending_abort);self.assertIn(r['request_id'],p.return_waits)
        with patch.object(publisher.time,'monotonic_ns',return_value=100+publisher.RETURN_WAIT_NS):p.offer(t)
        self.assertIsNotNone(p.pending_abort);self.assertEqual(len(p.slots),8)
        self.assertEqual(p.counters['capacity_native_returned'],0)

    def test_overlong_bad_identity_index_and_shape_are_not_capacity_returns(self):
        for mutation in ('echo','indices','steps','endpoint'):
            with self.subTest(mutation=mutation):
                p,t,_,r=self.long_reply()
                if mutation=='echo':r['reply']['generation']+=1
                elif mutation=='indices':r['reply']['polygon_path'][1]=1001
                elif mutation=='steps':r['reply']['portal_steps'].pop()
                else:r['reply']['polygon_path'][0]=222
                p.offer(t)
                self.assertIsNotNone(p.pending_abort);self.assertNotIn('native_return_capacity',r)
                self.assertFalse(p.publications)

    def test_word_boundary_ranges_and_path_areas_have_no_hidden_smaller_limit(self):
        plan=dict(request_echo=dict(start=1,goal=2,xyz_bits=[0]*6),node_count=2)
        r=dict(pending_registration=dict(held=True,generation=dict(start_pointer=0x10000,goal_pointer=0x11000)))
        helper=SimpleNamespace(validation_spans=lambda p:dict(spans=[dict(address=0x20000000,expected_hex='00000000'*4088)]))
        with patch.object(mailbox,'_plan_helper',return_value=helper):
            self.assertIsNone(mailbox.measured_capacity(plan,r,'path validation word capacity'))
        helper.validation_spans=lambda p:dict(spans=[dict(address=0x20000000,expected_hex='00000000'*4089)])
        with patch.object(mailbox,'_plan_helper',return_value=helper):
            evidence=mailbox.measured_capacity(plan,r,'path validation word capacity')
            self.assertEqual((evidence['actual'],evidence['limit']),(4097,4096))
            self.assertTrue(mailbox.validate_capacity_evidence(evidence,2))
        self.assertEqual(set(mailbox.PACKET_CAPACITIES),{'path_nodes','validation_words','validation_bytes'})
        self.assertLessEqual(mailbox.MAX_NODES*mailbox.NODE_STRIDE,mailbox.OUTPUT_ROWS-mailbox.NODES)
        self.assertLessEqual(mailbox.MAX_NODES*20,mailbox.ALT_KEYS-mailbox.OUTPUT_ROWS)
        # Native allowed-domain RANGE_COUNT12 is not a serialized range-count cap.
        self.assertEqual(len(mailbox.encode_checks({0x30000000+i*8:i for i in range(50)})),600)

if __name__=='__main__':unittest.main()
