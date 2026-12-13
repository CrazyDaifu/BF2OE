"""Exercise the actual publisher failure catch; no process/game access."""
import hashlib
import json
from pathlib import Path
from types import SimpleNamespace
import tempfile
import unittest
from unittest.mock import patch
import publisher


class FailureTests(unittest.TestCase):
    def test_real_offer_stages_and_bounded_retention(self):
        with tempfile.TemporaryDirectory() as folder:
            def plan(request,*args):
                if request['request_id']!=2 and request['request_id']!=3:
                    raise ValueError('plan detail '+str(request['request_id']))
                return dict(node_count=2)
            def packet(plan,request,*args):
                if request['request_id']==2:raise OSError('native generation/cost read detail')
                return bytes(65536)
            def prepare(*args):raise RuntimeError('snapshot input detail')
            mailbox=SimpleNamespace(SLOT_COUNT=8,MAX_NODES=512,NODES=0x100,
                slot_address=lambda *args:0x10000,pack_plan=packet,prepare=prepare)
            pub=publisher.Publisher(None,dict(allocation_base=0x10000),{(1,2):object()},
                folder,None,lambda p,d:None,mailbox)
            pub.connection=object()
            pub.connect=lambda:None
            pub.harvest=lambda:None
            requests={i:dict(request_id=i,resource=i,tree=1,cost_object=2,map_generation=1,
                reply=dict(status='found',polygon_path=[1,2])) for i in range(1,44)}
            tracker=SimpleNamespace(requests=requests,active={i:r for i,r in requests.items()},
                replies=[dict(request_id=i) for i in requests])
            try:
                with patch.object(publisher,'plan_module',SimpleNamespace(build_plan=plan)), \
                     patch('product_numeric_audit.check',lambda plan:True):
                    # First three distinct stages must retain their own text.
                    tracker.replies=tracker.replies[:3]
                    pub.offer(tracker)
                    first=pub.pack_failures.snapshot()
                    self.assertEqual([x['stage'] for x in first['recent']],
                        ['worker_plan','success_packet','snapshot_expected'])
                    self.assertEqual([x['errorType'] for x in first['recent']],
                        ['ValueError','OSError','RuntimeError'])
                    self.assertEqual(first['recent'][1]['error'],'native generation/cost read detail')
                    tracker.replies=[dict(request_id=i) for i in requests]
                    pub.offer(tracker)
                result=pub.pack_failures.snapshot()
                self.assertEqual(pub.counters['plan_rejected'],43)
                self.assertEqual((result['total'],result['retained'],result['droppedDetails']),(43,32,11))
                self.assertEqual(sum(result['counts'].values()),43)
                self.assertEqual(result['recent'][-1]['requestId'],43)
                self.assertTrue(all(int(x['monotonicNs'])>0 for x in result['recent']))
            finally:
                pub.packet_file.close();pub.proof_file.close();pub._close_history()


if __name__=='__main__':
    suite=unittest.defaultTestLoader.loadTestsFromTestCase(FailureTests)
    result=unittest.TextTestRunner(verbosity=2).run(suite)
    here=Path(__file__).resolve().parent
    receipt=dict(passed=result.wasSuccessful(),testsRun=result.testsRun,
        identity={name:hashlib.sha256((here/name).read_bytes()).hexdigest()
            for name in ('pack_evidence.py','publisher.py','test_pack_failures.py')},
        scope='Actual Publisher.offer failure catch with injected planner/native pack errors; no engine access.')
    (here/'PACK_FAILURE_VALIDATION.json').write_text(json.dumps(receipt,indent=2),encoding='utf-8')
    raise SystemExit(0 if result.wasSuccessful() else 1)
