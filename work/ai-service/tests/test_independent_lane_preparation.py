"""Product lane admission with one idle observer and a later ready peer."""
import ast
import json
import os
from pathlib import Path
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

JOINT=Path(__file__).resolve().parents[1]/'source/candidates/ai-joint-cancel-race-20261024'
sys.path.insert(0,str(JOINT))
import run


class IndependentPreparationTests(unittest.TestCase):
    def setUp(self):
        self.temporary=tempfile.TemporaryDirectory(dir=os.environ['BF2OE_TEST_TEMP'])
        self.addCleanup(self.temporary.cleanup)
        self.root=Path(self.temporary.name)
        self.now=0
        self.config=dict(pid=123,creation_ticks=456)
        self.stages={lane:dict(phase='preparing',deadline=65) for lane in run.SOURCES}
        self.commands=[];self.admissions=[]
        for lane in run.SOURCES:
            (self.root/lane).mkdir()
            run.capture_path(self.root,lane).mkdir()
        self.patches=[patch.object(run.time,'monotonic',side_effect=lambda:self.now),
            patch.object(run,'waiting_progress',side_effect=lambda out,lane,config:dict(active=True)),
            patch.object(run,'qpc',side_effect=lambda:int(self.now*1000)),
            patch.object(run,'frequency',return_value=1000),
            patch.object(run.subprocess,'run',side_effect=self.start)]
        for item in self.patches:item.start();self.addCleanup(item.stop)

    def start(self,command,**kwargs):
        self.commands.append(command)
        return SimpleNamespace(returncode=0,stderr='')

    def ready(self,lane,threads=2):
        run.save(self.root/lane/'READY.json',dict(self.config,worker_threads=threads))
        folder=run.capture_path(self.root,lane)
        run.save(folder/'ALLOCATED.json',dict(allocation_base=100 if lane=='local' else 200))
        (folder/'JOINT_ARMED.json').touch()

    def advance(self):
        run.advance_service_lanes(self.root,self.config,self.stages,
            lambda:self.admissions.append(self.now))

    def first_then_late(self,first,late):
        self.ready(first);self.advance()
        self.assertEqual(self.stages[first]['phase'],'starting')
        self.assertEqual(self.stages[late]['phase'],'preparing')
        self.assertTrue((self.root/first/'FORMAL_START').exists())
        self.assertFalse((self.root/late/'FORMAL_START').exists())
        self.assertFalse((self.root/'FORMAL').exists())
        (run.capture_path(self.root,first)/'JOINT_START.json').touch()
        for second in range(1,141):
            self.now=second;self.advance()
        self.assertEqual(self.stages[first]['phase'],'running')
        self.assertEqual(len(self.commands),1)
        self.ready(late);self.advance()
        (run.capture_path(self.root,late)/'JOINT_START.json').touch();self.advance()
        self.assertEqual({row['phase'] for row in self.stages.values()},{'running'})
        self.assertEqual([command[4] for command in self.commands],
            ['100','200'] if first=='local' else ['200','100'])
        self.assertEqual([command[5] for command in self.commands],['1000','141000'])
        self.assertEqual(len(self.admissions),2)
        self.assertEqual(sum(run.read(self.root/lane/'READY.json')['worker_threads']
            for lane in run.SOURCES),4)

    def test_local_starts_while_cluster_waits_then_late_peer_starts(self):
        self.first_then_late('local','cluster')

    def test_cluster_starts_while_local_waits_then_late_peer_starts(self):
        self.first_then_late('cluster','local')

    def test_invalid_worker_cap_or_identity_cannot_publish_formal(self):
        for value in (dict(self.config,worker_threads=3),dict(pid=124,creation_ticks=456,worker_threads=2)):
            run.save(self.root/'local/READY.json',value)
            with self.assertRaisesRegex(ValueError,'READY identity or worker thread cap'):
                self.advance()
            self.assertFalse((self.root/'local/FORMAL_START').exists())
        self.assertFalse(self.commands)

    def test_unresponsive_arming_lane_times_out_without_starting_idle_peer(self):
        run.save(self.root/'local/READY.json',dict(self.config,worker_threads=2));self.advance()
        self.now=21
        with self.assertRaisesRegex(TimeoutError,'local product lane stage timeout: arming'):
            self.advance()
        self.assertFalse(self.commands)

    def test_stop_with_one_formal_lane_and_one_observer_keeps_cooperative_retirement(self):
        self.exercise_stop(wait_for_native=False)

    def test_rejected_allocation_gets_native_stop_before_lane_exit(self):
        self.exercise_stop(wait_for_native=True)

    def exercise_stop(self,wait_for_native):
        import ail2_command_pipe
        events=[]
        owner=self
        class Child:
            next_pid=700
            def __init__(self,command,**kwargs):
                self.pid=Child.next_pid;Child.next_pid+=1;self.returncode=None
                self.lane=command[command.index('--session')-1]
            def poll(self):
                if (owner.root/'STOP').exists() and self.returncode is None:
                    if wait_for_native and not events:
                        return None
                    self.returncode=0
                    folder=(owner.root/self.lane/'preparation' if self.lane=='local' else
                        run.capture_path(owner.root,self.lane))
                    folder.mkdir(exist_ok=True)
                    run.save(folder/'CAPTURE.json',dict(restored=True,freed=True))
                    run.save(owner.root/self.lane/'DONE.json',dict(passed=True,adopted=0))
                    run.save(owner.root/self.lane/'WORKER_EXIT.json',dict(pids=[],exit_codes=[]))
                return self.returncode
        class Telemetry:
            last_error=monitor_error=rate_evidence_error=None
            path=monitor_path=rate_evidence_path='synthetic'
            monitor_writes=valid_rate_intervals=0
            def __init__(self,*args,**kwargs):self.state='preparing'
            def transition(self,state,**kwargs):self.state=state
            def emit_due(self):pass
            def finalize(self,**kwargs):pass
        host=SimpleNamespace(identity=lambda:dict(pid=1,creation_ticks=2),alive=lambda:True)
        adapter=SimpleNamespace(reconcile_previous=lambda *a:None,check_live=lambda *a,**k:dict(debug=False),
            check_runtime_liveness=lambda *a:dict(stopRequested=False),confirm_native_retired=lambda *a:None)
        def request_stop(**kwargs):
            lifecycle.stop_token=(7,8)
            events.append(('stop',kwargs))
        lifecycle=SimpleNamespace(preflight_open=True,owners={'local':1,'cluster':2},released=False,
            target_exit_confirmed=False,session=(1,2,3,4),lease=(5,6),stop_token=None if wait_for_native else (7,8),
            transport=SimpleNamespace(target_exited=lambda:False),lane_environment=lambda lane:None,
            claim_lane=lambda *a:None,end_preflight=lambda:None,
            request_stop=request_stop,
            retire_lane=lambda lane,receipt:events.append(('retire',lane)),
            release=lambda:events.append(('release',None)))
        def sleep(_):
            self.now+=1
            if not all((self.root/('PREPARE_'+lane.upper())).exists() for lane in run.SOURCES):
                raise AssertionError('both lanes must prepare before waiting')
            if not (self.root/'cluster/READY.json').exists():self.ready('cluster')
            elif not (run.capture_path(self.root,'cluster')/'JOINT_START.json').exists():
                (run.capture_path(self.root,'cluster')/'JOINT_START.json').touch()
            else:(self.root/'STOP').touch()
        config=dict(self.config,service_mode=True,resident=True,fixture=False,seconds=0,
            host_identity=host.identity(),validation_mode='normal-compact')
        with patch.object(run.time,'sleep',side_effect=sleep), \
             patch.object(run,'SessionLease',return_value=SimpleNamespace(close=lambda:None)), \
             patch.object(run,'SessionTelemetry',Telemetry), \
             patch.object(run.subprocess,'Popen',Child), \
             patch.object(ail2_command_pipe,'verified_phase_retirement',return_value='exact synthetic receipt'):
            run.execute(self.root,config,product_adapter=adapter,host_guard=host,native_lifecycle=lifecycle)
        if wait_for_native:
            self.assertEqual(events[0][1]['source'],'run.execute.cooperative_stop')
        self.assertEqual([row[0] for row in events],['stop','retire','retire','release'])
        self.assertEqual({row[1] for row in events if row[0]=='retire'},{'local','cluster'})
        self.assertTrue((self.root/'cluster/FORMAL_START').exists())
        self.assertFalse((self.root/'local/FORMAL_START').exists())
        self.assertEqual(len(self.commands),1)
        self.assertEqual(self.commands[0][4],'200')
        self.assertEqual(run.SERVICE_RECOVERY_DEBT,[])

    def test_reference_branch_retains_shared_marker_and_common_target(self):
        source=Path(run.__file__).read_text(encoding='utf-8-sig')
        tree=ast.parse(source)
        branch=next(node for node in ast.walk(tree) if isinstance(node,ast.If) and
            ast.unparse(node.test)=='service_stages is None')
        text=ast.get_source_segment(source,branch)
        self.assertIn("(out/'FORMAL').touch()",text)
        self.assertIn('target = qpc()+frequency()',text)
        self.assertIn("str(a['allocation_base']), str(target)",text)


if __name__=='__main__':unittest.main()
