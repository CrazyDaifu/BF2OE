"""Finite request/proof models; no process reader, worker or game."""
from collections import Counter
import hashlib
import json
import os
from pathlib import Path
import tempfile
import time
from types import SimpleNamespace
import unittest

from session_guard import SessionGuard


class CountingDict(dict):
    inspected=0
    def __reversed__(self):
        for key in super().__reversed__():
            self.inspected+=1
            yield key


class CountingList(list):
    inspected=0
    def __getitem__(self,key):
        self.inspected+=1
        return super().__getitem__(key)


class SessionGuardTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory();self.addCleanup(self.temp.cleanup)
        self.path=Path(self.temp.name)
        self.saves=[]

    def save(self,path,value):
        temporary=path.with_suffix('.tmp')
        temporary.write_text(json.dumps(value),encoding='utf-8')
        os.replace(temporary,path)
        self.saves.append((path,value))

    def guard(self,lane='local',limits=None):
        folder=self.path/str(len(list(self.path.iterdir())))
        folder.mkdir()
        maps={(10,100):{}} if lane=='local' else {(20,0):{}}
        return SessionGuard(lane,maps,folder,folder,self.save,limits)

    @staticmethod
    def tracker():
        return SimpleNamespace(requests=CountingDict(),events=[],replies=[],
                               counters=Counter())

    @staticmethod
    def request(rid,**values):
        return dict(request_id=rid,resource=4096+rid,tree=10,cost_object=100,
                    graph=20,selector=0,**values)

    def test_steady_and_legitimate_cost_selector_changes_do_not_stop(self):
        for lane in ('local','cluster'):
            guard=self.guard(lane);t=self.tracker()
            t.requests[1]=self.request(1)
            self.assertIsNone(guard.check(t))
            r=self.request(2);r.update(cost_object=999,selector=65537)
            t.requests[2]=r
            self.assertIsNone(guard.check(t))
            self.assertFalse((guard.session/'STOP').exists())
        self.assertEqual(self.saves,[])

    def test_all_caps_record_actual_overshoot_and_trigger_only_once(self):
        for name in ('max_requests','max_events','max_replies','max_publications'):
            with self.subTest(name=name):
                guard=self.guard(limits={name:1});t=self.tracker()
                t.requests[1]=self.request(1)
                publisher=SimpleNamespace(counters=Counter(),proofs=[])
                if name=='max_requests':t.requests[2]=self.request(2)
                elif name=='max_events':t.events=[{},{}]
                elif name=='max_replies':t.counters['replies']=2
                else:publisher.counters['published']=2
                record=guard.check(t,publisher=publisher)
                self.assertEqual(record['reason'],name+'_exceeded')
                self.assertEqual(record['caps'][name],1)
                field={'max_requests':'requests','max_events':'events','max_replies':'replies','max_publications':'publications'}[name]
                self.assertEqual(record['actual'][field],2)
                self.assertTrue((guard.session/'STOP').exists())
                old=len(self.saves)
                self.assertIs(guard.check(t,publisher=publisher),record)
                self.assertEqual(len(self.saves),old)

    def test_new_tree_or_graph_stops_but_other_key_member_does_not(self):
        for lane,field in (('local','tree'),('cluster','graph')):
            guard=self.guard(lane);t=self.tracker()
            t.requests[1]=self.request(1)
            self.assertIsNone(guard.check(t))
            r=self.request(2);r[field]+=1;t.requests[2]=r
            result=guard.check(t)
            self.assertEqual(result['reason'],'unowned_'+field)
            self.assertEqual(result['request']['request_id'],2)
            self.assertEqual(result['ownedContextField'],field)

    def test_four_invalid_owner_snapshots_stop_and_preserve_request_binding(self):
        for status in ('word_mismatch','guarded_read_fault','unsafe_range','descriptor_mismatch'):
            guard=self.guard();t=self.tracker();t.requests[7]=self.request(7)
            proofs=[dict(request_id=7,slot=1,cookie=33,adopted=True,
                         owner_snapshot=dict(status=status,fault_code=0))]
            result=guard.check(t,proofs=proofs)
            self.assertEqual(result['reason'],'owner_snapshot_invalid')
            self.assertEqual(result['request']['request_id'],7)
            self.assertEqual(result['proof']['owner_snapshot']['status'],status)

    def test_normal_nonadopted_and_retired_results_are_not_map_changes(self):
        guard=self.guard();t=self.tracker();t.requests[1]=self.request(1)
        proofs=[]
        for index,reason in enumerate(('stale_generation','retired_unused','stopping')):
            proofs.append(dict(request_id=1,adopted=False,reject_reason=reason,
                owner_snapshot=dict(status='not_adopted')))
            self.assertIsNone(guard.check(t,proofs=proofs))
        self.assertFalse(guard.triggered)

    def test_cost_fault_mismatch_and_bounds_stop_with_separate_evidence(self):
        for status in ('mismatch','guarded_read_fault','bounds'):
            guard=self.guard();t=self.tracker();t.requests[7]=self.request(7)
            proofs=[dict(request_id=7,slot=1,cookie=33,adopted=False,
                owner_snapshot=dict(status='incomplete',fault_code=0,cost_status=status,
                    cost_fault_code=0xC0000005 if status=='guarded_read_fault' else 0,
                    cost_phase=2,cost_bad_index=3))]
            result=guard.check(t,proofs=proofs)
            self.assertEqual(result['reason'],'owner_cost_snapshot_invalid')
            witness=result['proof']['owner_snapshot']
            self.assertEqual(witness['cost_status'],status)
            self.assertEqual(witness['fault_code'],0)
            self.assertEqual(witness['cost_bad_index'],3)
            self.assertTrue((guard.session/'STOP').exists())

    def test_cost_not_attempted_or_complete_is_not_a_change(self):
        guard=self.guard();t=self.tracker();t.requests[1]=self.request(1)
        proofs=[]
        for status in ('not_attempted','incomplete','complete'):
            proofs.append(dict(request_id=1,owner_snapshot=dict(status='incomplete',cost_status=status)))
            self.assertIsNone(guard.check(t,proofs=proofs))

    def test_incremental_suffix_and_proof_cursor_do_not_scan_old_history(self):
        guard=self.guard();t=self.tracker()
        t.requests.update((n,self.request(n)) for n in range(1000))
        proofs=CountingList(dict(request_id=n,owner_snapshot=dict(status='verified')) for n in range(1000))
        self.assertIsNone(guard.check(t,proofs=proofs))
        t.requests.inspected=0;proofs.inspected=0
        for _ in range(10):self.assertIsNone(guard.check(t,proofs=proofs))
        self.assertEqual(t.requests.inspected,10)
        self.assertEqual(proofs.inspected,0)
        t.requests[1001]=self.request(1001)
        proofs.append(dict(request_id=1001,owner_snapshot=dict(status='verified')))
        t.requests.inspected=0
        self.assertIsNone(guard.check(t,proofs=proofs))
        self.assertEqual(t.requests.inspected,2)
        self.assertEqual(proofs.inspected,1)

    def test_cluster_counts_publication_list_and_stream_count_cap(self):
        guard=self.guard('cluster',limits=dict(max_publications=1));t=self.tracker()
        del t.counters;t.counts=Counter(replies=1)
        result=guard.check(t,published=[{},{}],proofs=[])
        self.assertEqual(result['actual']['publications'],2)
        self.assertEqual(result['actual']['replies'],1)
        guard=self.guard(limits=dict(max_events=1));t=self.tracker()
        result=guard.check(t,stream_count=3)
        self.assertEqual(result['actual']['events'],3)
        self.assertEqual(result['actual']['tracker_events'],0)

    def test_save_failure_is_not_swallowed_and_still_requests_stop(self):
        guard=self.guard(limits=dict(max_requests=0));t=self.tracker()
        t.requests[1]=self.request(1)
        def fail(path,value):raise OSError('synthetic disk failure')
        guard.save=fail
        with self.assertRaisesRegex(OSError,'synthetic disk failure'):
            guard.check(t)
        self.assertTrue((guard.session/'STOP').exists())
        self.assertTrue(guard.triggered)


if __name__=='__main__':
    suite=unittest.defaultTestLoader.loadTestsFromTestCase(SessionGuardTests)
    began=time.perf_counter()
    result=unittest.TextTestRunner(verbosity=2).run(suite)
    here=Path(__file__).resolve().parent
    identity={name:hashlib.sha256((here/name).read_bytes()).hexdigest()
              for name in ('session_guard.py','test_session_guard.py')}
    receipt=dict(passed=result.wasSuccessful(),testsRun=result.testsRun,
        failures=len(result.failures),errors=len(result.errors),elapsedSeconds=time.perf_counter()-began,
        identity=identity,scope='Finite local models; cooperative poll stop only, no game/watchdog/epoch acceptance.')
    (here/'SESSION_GUARD_VALIDATION.json').write_text(json.dumps(receipt,indent=2)+'\n',encoding='utf-8')
    raise SystemExit(0 if result.wasSuccessful() else 1)
