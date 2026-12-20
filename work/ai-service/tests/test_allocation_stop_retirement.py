"""PID22788 failure layout: prepare returned, workers BYE0, formal STOP race.

All process/native receipts here are private fixtures, not recovered runtime proof.
The observed error/log layout is retained; only new authoritative outcomes are
injected to exercise the producer, lane journal, parent verifier and release.
"""
import copy
import json
import os
from pathlib import Path
import sys
import tempfile
import threading
from types import SimpleNamespace
import unittest

JOINT = Path(__file__).resolve().parents[1]/'source/candidates/ai-joint-cancel-race-20261024'
sys.path.insert(0, str(JOINT))
import bridge_support
from ail2_command_pipe import (LaneRetirementJournal, LifecycleClient, RELEASE,
    RETIRE_LANE, _native_cleanup, verified_phase_retirement)

TEMP = Path(os.environ['BF2OE_TEST_TEMP']).resolve()
TEMP.mkdir(parents=True, exist_ok=True)


def save(path, value):
    Path(path).write_text(json.dumps(value), encoding='utf-8')


class AllocationStopRetirementTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(dir=TEMP)
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.pid, self.ticks, self.module = 22788, 134376511590384707, 759431168
        self.config = dict(pid=self.pid, creation_ticks=self.ticks,
            native_lifecycle=dict(session=[1, 0, 1, 0], lease=[1, 0]))
        self.owners = {'local': (42168, 134376512423878145),
                       'cluster': (42544, 134376512423911591)}

    def cancellation(self, lane='local'):
        owner = self.owners[lane]
        return dict(scope='NATIVE_AIDLL_ALLOCATION_CANCELLED', schemaVersion=1,
            state='stopped_before_create', pid=self.pid, creation_ticks=self.ticks,
            module_base=self.module, allocation_base=0, variant=26 if lane=='local' else 30,
            lane=1 if lane=='local' else 2, owner_pid=owner[0], owner_creation_ticks=owner[1],
            session=[1, 0, 1, 0], lease=[1, 0], stop_request=[1, 0], phase=5, stopping=True,
            create_mapping_invoked=False, reservation_write_attempted=False,
            allocation_created=False, static_dispatch_inactive=True,
            future_allocation_blocked=True, error='AIL2 map stopped/not ready')

    def lane(self, lane):
        out = self.root/lane
        prepared = out/'preparation'
        formal = out/('capture' if lane=='local' else 'formal')
        prepared.mkdir(parents=True); formal.mkdir()
        base = 2135035904 if lane=='local' else 2005274624
        allocation = dict(pid=self.pid, creation_ticks=self.ticks, allocation_base=base,
            module_base=self.module)
        save(prepared/'ALLOCATED.json', allocation)
        save(prepared/'CAPTURE.json', dict(allocation, restored=True, freed=True,
            static_dispatch_inactive=True, mapping_unmapped=True, error='', cleanup_error=''))
        save(formal/'CLOCK.json', dict(fixture=True))
        save(formal/'EXPECTATION.json', dict(identity=dict(aidll_base=self.module)))
        save(formal/'OWNER_READ_POLICY.json', dict(fixture=True))
        owner = dict(zip(('pid','creation_ticks'), self.owners[lane]))
        journal = LaneRetirementJournal(self.root, lane, self.config, owner)
        with journal.native_call(prepared):pass
        journal.before_worker()
        save(out/'WORKER_EXIT.json',dict(pids=[39844 if lane=='local' else 10740],
            exit_codes=[0], errors=[], transport=[dict(lane=lane, quit_acknowledged=True,
            sent_batches=0,completed_batches=0,pending_batches=0)]))
        save(out/'ERROR.json',dict(error='joint stage cancelled by STOP',passed=False))
        return journal, formal, allocation

    def returned(self, journal, folder):
        with self.assertRaisesRegex(RuntimeError, 'STOP'):
            with journal.native_call(folder, formal=True):
                error=RuntimeError('joint stage cancelled by STOP')
                error.native_process_returned=True
                raise error

    def verify(self, journal):
        owner=self.owners[journal.lane]
        return verified_phase_retirement(self.root,journal.lane,
            SimpleNamespace(pid=owner[0],poll=lambda:1),owner,self.pid,self.ticks,(1,0,1,0),(1,0))

    def cleanup(self, journal):
        return _native_cleanup(journal.root,journal.attempts,self.pid,self.ticks,
            lane=journal.lane,owner=self.owners[journal.lane],session_token=(1,0,1,0),lease_token=(1,0))

    def test_both_returned_workers_with_no_dispatch_retire_and_release_target_alive(self):
        local, folder, _ = self.lane('local')
        native=SimpleNamespace(invoke=lambda *args:self.cancellation())
        with self.assertRaisesRegex(RuntimeError,'before CREATE_MAPPING'):
            with local.native_call(folder,formal=True):
                bridge_support.allocate_with_receipt(native,self.pid,self.ticks,10944512,
                    self.module,folder,save)
        self.assertFalse((folder/'ALLOCATED.json').exists())
        local.finish(watcher_joined=True,cleanup_errors=[])
        self.assertFalse(self.verify(local).target_exited)

        cluster, folder, allocation=self.lane('cluster')
        save(folder/'ALLOCATED.json',allocation)
        self.returned(cluster,folder)
        native=SimpleNamespace(invoke=lambda *args:dict(freed=True,static_dispatch_inactive=True,
            mapping_unmapped=True,remote_io=dict(read_calls=4),shared_io=dict(read_calls=0)))
        bridge_support.release_uninstalled_reservation(native,self.pid,self.ticks,
            allocation['allocation_base'],SimpleNamespace(poll=lambda:1,returncode=1),folder,save)
        cluster.finish(watcher_joined=True,cleanup_errors=[])

        client=object.__new__(LifecycleClient)
        client.pid,self_ticks=self.pid,self.ticks
        client.creation_ticks=self_ticks
        client.session=(1,0,1,0);client.lease=(1,0);client.stop_token=(1,0)
        client.owners=self.owners.copy();client.retired=set();client.released=False
        client.release_event=threading.Event()
        client.transport=SimpleNamespace(target_exited=lambda:False)
        calls=[]
        def call(op,**kwargs):
            calls.append((op,kwargs))
            return SimpleNamespace(phase=7,words=[0]*24)
        client._call=call
        for journal in (local,cluster):client.retire_lane(journal.lane,self.verify(journal))
        client.release()
        self.assertEqual([op for op,_ in calls],[RETIRE_LANE,RETIRE_LANE,RELEASE])
        self.assertTrue(client.released)
        for journal in (local,cluster):
            self.assertFalse((journal.root/'TARGET_EXITED.json').exists())
            self.assertFalse(json.loads((journal.root/'ERROR.json').read_text())['passed'])

    def test_preparation_failure_before_create_no_workers(self):
        lane='cluster'
        owner=dict(zip(('pid','creation_ticks'),self.owners[lane]))
        journal=LaneRetirementJournal(self.root,lane,self.config,owner)
        folder=journal.root/'preparation'
        folder.mkdir(parents=True)
        native=SimpleNamespace(invoke=lambda *args:dict(self.cancellation(lane),error='config ABI'))
        with self.assertRaisesRegex(RuntimeError,'before CREATE_MAPPING'):
            with journal.native_call(folder):
                bridge_support.allocate_with_receipt(native,self.pid,self.ticks,10944512,self.module,folder,save)
        save(journal.root/'WORKER_EXIT.json',dict(pids=[],exit_codes=[],errors=[],transport=[]))
        journal.finish(watcher_joined=True,cleanup_errors=[])
        self.assertEqual(self.verify(journal).flags,359)
        self.assertFalse((journal.root/'TARGET_EXITED.json').exists())

    def test_missing_allocation_still_requires_native_cancellation(self):
        journal,folder,_=self.lane('local');self.returned(journal,folder)
        with self.assertRaises(FileNotFoundError):self.cleanup(journal)
        self.assertFalse((journal.root/'RETIREMENT.json').exists())

    def test_wrong_identity_or_unproven_allocation_is_rejected(self):
        journal,folder,_=self.lane('local');self.returned(journal,folder)
        changes=[dict(pid=self.pid+1),dict(creation_ticks=self.ticks+1),dict(module_base=0),
            dict(owner_pid=1),dict(owner_creation_ticks=1),dict(session=[1,0,2,0]),
            dict(lease=[2,0]),dict(lane=2),dict(variant=30),dict(phase=4),dict(stopping=False),
            dict(stop_request=[0,0]),dict(stop_request=[True,0]),dict(create_mapping_invoked=True),
            dict(reservation_write_attempted=True),dict(allocation_created=True),
            dict(static_dispatch_inactive=False),dict(future_allocation_blocked=False),
            dict(allocation_base=123)]
        for change in changes:
            with self.subTest(change=change):
                value=self.cancellation();value.update(change);save(folder/'UNALLOCATED_STOP.json',value)
                with self.assertRaisesRegex(RuntimeError,'STOP proof mismatch'):self.cleanup(journal)

    def test_receipt_cannot_replace_returned_helper_or_hide_a_resource(self):
        journal,folder,allocation=self.lane('local')
        save(folder/'UNALLOCATED_STOP.json',self.cancellation())
        with self.assertRaises(TimeoutError):
            with journal.native_call(folder,formal=True):raise TimeoutError('unknown native call')
        with self.assertRaisesRegex(RuntimeError,'has not returned'):self.cleanup(journal)
        journal.attempts[-1]['returned']=True
        for name,value in [('ALLOCATED.json',allocation),('CAPTURE.json',allocation),
                ('RECOVERY_RESULT.json',allocation),('UNINSTALLED_RESERVATION_RELEASED.json',dict(freed=True))]:
            with self.subTest(name=name):
                save(folder/name,value)
                with self.assertRaisesRegex(RuntimeError,'conflicts'):self.cleanup(journal)
                (folder/name).unlink()

    def test_incomplete_free_or_live_child_cannot_create_cleanup_receipts(self):
        _,folder,allocation=self.lane('cluster')
        calls=[]
        native=SimpleNamespace(invoke=lambda *args:calls.append(args) or dict(freed=True))
        with self.assertRaisesRegex(RuntimeError,'child has not returned'):
            bridge_support.release_uninstalled_reservation(native,self.pid,self.ticks,
                allocation['allocation_base'],SimpleNamespace(poll=lambda:None),folder,save)
        self.assertFalse(calls)
        with self.assertRaisesRegex(ValueError,'receipt incomplete'):
            bridge_support.release_uninstalled_reservation(native,self.pid,self.ticks,
                allocation['allocation_base'],None,folder,save)
        self.assertFalse((folder/'PREPARATION_CLEANUP.json').exists())
        self.assertFalse((folder/'UNINSTALLED_RESERVATION_RELEASED.json').exists())


if __name__=='__main__':unittest.main(verbosity=2)
