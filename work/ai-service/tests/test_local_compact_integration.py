"""Offline Publisher mode selection and real compact-receipt boundary checks."""
from contextlib import ExitStack
import copy
from pathlib import Path
import struct
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import Mock, patch

SERVICE=Path(__file__).resolve().parents[1]
JOINT=SERVICE/'source/candidates/ai-joint-cancel-race-20261024'
sys.path.insert(0,str(JOINT))
import publisher
import test_flow_ledger as flow
import test_compact_receipts as receipt_fixture

TEMP=SERVICE.parents[1]/'temp/ai-r28-integration-review-20261031/test-local-compact'


class LocalCompactIntegration(unittest.TestCase):
    def setUp(self):
        TEMP.mkdir(parents=True,exist_ok=True)
        self.directory=tempfile.TemporaryDirectory(dir=TEMP)
        self.addCleanup(self.directory.cleanup)
        self.publishers=[]
        self.addCleanup(self.close_owned_files)

    def close_owned_files(self):
        for instance in self.publishers:
            instance.evidence.close()
            for name in ('packet_file','proof_file','receipt_file'):
                file=getattr(instance,name,None)
                if file is not None:file.close()
            instance._close_history()

    def make(self,rows):
        folder=Path(self.directory.name)/str(len(self.publishers));folder.mkdir()
        reader=flow.Reader();mailbox=flow.Mailbox()
        instance=publisher.Publisher(reader,dict(allocation_base=flow.BASE),{(123,456):{}},folder,None,flow.save,mailbox)
        instance.connection=flow.Connection(reader,mailbox);self.publishers.append(instance)
        tracker=SimpleNamespace(requests={r['request_id']:r for r in rows},
            active={r['resource']:r for r in rows if not r.get('retired')},
            replies=[dict(request_id=r['request_id']) for r in rows])
        return instance,tracker,reader,mailbox

    @staticmethod
    def build_plan(*args,**keywords):
        value=flow.plan(*args)
        if keywords.get('compact'):
            value['nodes']=[dict(f_bits=value['nodes'][-1]['f_bits'])]
        return value

    def mode(self,stack,debug,build=None):
        stack.enter_context(patch.object(publisher,'DEBUG_ENABLED',debug))
        build=Mock(side_effect=build or self.build_plan)
        stack.enter_context(patch.object(publisher,'plan_module',SimpleNamespace(
            build_plan=build,metrics=lambda:{},close=lambda _:None)))
        audit=stack.enter_context(patch('product_numeric_audit.check'))
        prepare=stack.enter_context(patch.object(publisher.product_receipts,'prepare_local',return_value=dict(compact=True)))
        return build,audit,prepare

    def test_normal_requests_compact_and_debug_keeps_rich_original_api(self):
        for debug in (False,True):
            with self.subTest(debug=debug),ExitStack() as stack:
                build,audit,prepare=self.mode(stack,debug)
                instance,tracker,_,mailbox=self.make([flow.request(1)])
                rich_prepare=stack.enter_context(patch.object(mailbox,'prepare',wraps=mailbox.prepare))
                instance.offer(tracker)
                self.assertEqual(build.call_count,1)
                self.assertEqual(len(build.call_args.args),5)
                self.assertEqual(build.call_args.kwargs,{} if debug else dict(compact=True))
                self.assertEqual(instance.counters['published'],1)
                used=instance.slots[0]['plan']
                if debug:
                    self.assertEqual(len(used['nodes']),used['node_count'])
                    self.assertIn('polygon',used['nodes'][0])
                    audit.assert_called_once_with(used)
                    rich_prepare.assert_called_once();prepare.assert_not_called()
                else:
                    self.assertEqual(used['nodes'],[dict(f_bits=0)])
                    self.assertEqual(used['node_count'],2)
                    audit.assert_not_called();rich_prepare.assert_not_called()
                    prepare.assert_called_once()
                    self.assertIs(prepare.call_args.args[0],used)

    def test_normal_preparation_failure_stops_entire_unpublished_prefix(self):
        def second_fails(*args,**keywords):
            if args[0]['request_id']==2:raise ValueError('compact representation rejected')
            return self.build_plan(*args,**keywords)
        with ExitStack() as stack:
            build,audit,prepare=self.mode(stack,False,second_fails)
            instance,tracker,_,_=self.make([flow.request(1),flow.request(2)])
            instance.offer(tracker)
            self.assertIn('compact representation rejected',instance.pending_abort)
            self.assertTrue(instance.stopping)
            self.assertEqual(build.call_count,2)
            self.assertEqual(prepare.call_count,1)
            self.assertEqual(instance.connection.calls,[])
            self.assertEqual(instance.slots,{})
            self.assertEqual(instance.counters['published'],0)
            self.assertEqual(instance.flow.rows[1]['state'],'stopped_prepared')
            self.assertEqual(instance.flow.rows[2]['state'],'pack_rejected')
            audit.assert_not_called()

    def test_normal_does_not_prepare_inactive_or_stopped_work_and_keeps_stop_race(self):
        with ExitStack() as stack:
            build,_,prepare=self.mode(stack,False)
            for state in ('retired','stopping','done'):
                with self.subTest(state=state):
                    instance,tracker,_,_=self.make([flow.request(1,retired=state=='retired')])
                    if state!='retired':setattr(instance,state,True)
                    instance.offer(tracker)
                    self.assertEqual(instance.connection.calls,[])
                    self.assertEqual(instance.slots,{})
            build.assert_not_called();prepare.assert_not_called()
            instance,tracker,reader,_=self.make([flow.request(1)])
            def stopped(ops):
                reader.stop=True
                return [dict(ok=False,state_changed=False,state_before=0,state_after=0,
                    error='publishing is disabled/stopping or publisher lifetime is not pinned')]
            instance.connection.publish_hook=stopped
            instance.offer(tracker)
            self.assertTrue(instance.stopping)
            self.assertIsNone(instance.pending_abort)
            self.assertEqual(instance.counters['publication_raced_stop'],1)
            self.assertEqual(instance.counters['published'],0)
            self.assertEqual(instance.slots,{})
            self.assertEqual(instance.flow.rows[1]['state'],'publisher_rejected')

    def compact_binding(self):
        fixture=receipt_fixture.Compact()
        raw,entry=fixture.local_packet()
        mailbox=receipt_fixture.local_mailbox
        plan=copy.deepcopy(entry['plan'])
        plan['nodes']=[dict(f_bits=0x41200000)]
        plan['request_echo'].update(request_id=88,resource=0x100000,manager=0x300000,tree=0x400000)
        plan['map_descriptor']=dict(counts=dict(polygons=2,vertices=3,vertex_indices=2,neighbors=2),
            pointers=dict(polygons=0x710000,vertices=0x720000,vertex_indices=0x730000,neighbors=0x740000))
        packet=bytearray(65536);packet[:256]=raw[32:288];packet[0x80:256]=bytes(128)
        for name,value in dict(state=1,cost_count=1,cost_begin=0x600000,cost_end=0x600004).items():
            struct.pack_into('<I',packet,mailbox.FIELDS[name],value)
        descriptor=mailbox._map_descriptor(plan)
        packet[0xD040:0xD060]=descriptor
        request=dict(ready_event=dict(tid=7,sequence=9))
        prepared=publisher.product_receipts.prepare_local(plan,request,bytes(packet),mailbox)
        raw[36:160]=packet[4:0x80];raw[352:384]=descriptor
        entry.update(plan=plan,snapshot=prepared,stable_header=bytes(packet[4:0x80]))
        return fixture,raw,entry

    def test_real_prepare_and_native_receipt_accept_tail_only_compact_plan(self):
        fixture,raw,entry=self.compact_binding()
        self.assertEqual(entry['plan']['nodes'],[dict(f_bits=0x41200000)])
        self.assertEqual(entry['plan']['node_count'],2)
        decoded,snapshot=publisher.product_receipts.local(fixture.parse_local(raw),entry,
            receipt_fixture.local_mailbox,receipt_fixture.terminal_mailbox)
        self.assertTrue(decoded['adopt_committed'])
        self.assertEqual(decoded['output_row_count'],2)
        self.assertTrue(snapshot['verified']);self.assertTrue(snapshot['cost_verified'])
        self.assertFalse(snapshot['full_content_audit'])
        self.assertNotIn('words',entry['snapshot'])
        self.assertNotIn('cost_pairs',entry['snapshot'])

    def test_sparse_plan_does_not_relax_tail_cost_or_owner_freshness_witnesses(self):
        for kind in ('tail_cost','owner','geometry_complete','cost_complete'):
            with self.subTest(kind=kind):
                fixture,raw,entry=self.compact_binding()
                if kind=='tail_cost':entry['plan']['nodes'][-1]['f_bits']^=1
                elif kind=='owner':struct.pack_into('<I',raw,32+receipt_fixture.local_mailbox.FIELDS['release_owner'],0)
                elif kind=='geometry_complete':struct.pack_into('<I',raw,288+3*4,0)
                else:struct.pack_into('<I',raw,416+3*4,0)
                with self.assertRaises(ValueError):
                    publisher.product_receipts.local(fixture.parse_local(raw),entry,
                        receipt_fixture.local_mailbox,receipt_fixture.terminal_mailbox)


if __name__=='__main__':unittest.main(verbosity=2)
