"""The diagnostic entry stays isolated from formal worker startup."""
import ast
import json
from pathlib import Path
import sys
import tempfile
import types
import unittest
from unittest.mock import patch

JOINT=Path(__file__).resolve().parents[1]/"source/candidates/ai-joint-cancel-race-20261024"
sys.path.insert(0,str(JOINT))
import run

class CaptureOnlyEntryTests(unittest.TestCase):
    def test_command_targets_only_capture_lane_and_forwards_flag(self):
        command=run.capture_only_lane_command("local",Path("fixture-session"))
        self.assertEqual(command[-3:], ["--session", "fixture-session", "--capture-only"])
        self.assertEqual(command[command.index("--session")-1], "local")
        self.assertNotIn("--start",command)
        self.assertNotIn("worker.exe", " ".join(command).lower())

    def test_capture_receipt_is_bound_and_has_no_functional_work(self):
        good=dict(schema="BF2OE_AI_CAPTURE_ONLY_V1",status="captured",pid=123,creation_ticks=456,
            sample_count=2,sample_limit=2,snapshot_completed=True,threads_resumed=True,workers_started=0,publish_calls=0,adopted_results=0)
        self.assertIs(run.validate_capture_only_record(good,123,456),good)
        for change in (dict(pid=124),dict(creation_ticks=457),dict(workers_started=1),
                       dict(publish_calls=1),dict(adopted_results=1),dict(threads_resumed=False),
                       dict(status="functional-pass"),dict(sample_count=2,sample_limit=1)):
            with self.subTest(change=change):
                with self.assertRaises(ValueError):
                    run.validate_capture_only_record(dict(good,**change),123,456)

    def test_run_entry_executes_only_bounded_capture_lanes(self):
        class FakeLease:
            def __init__(self,*args): self.closed=False
            def close(self): self.closed=True
        class FakeTelemetry:
            def __init__(self,*args,**kwargs):
                self.state='preparing';self.last_error=None;self.monitor_error=None
            def transition(self,state,**kwargs): self.state=state
            def emit_due(self): pass
            def finalize(self,**kwargs): self.state='finalized'
        class FakeHost:
            def identity(self): return {'pid':42,'creation_ticks':4242}
            def alive(self): return True
        class FakeAdapter:
            mode_guard=None
            def reconcile_previous(self,config): pass
            def check_live(self,config,admission=False): return {'debug':False}
            def check_runtime_liveness(self,config): return {'stopRequested':False}
            def confirm_native_retired(self,config,lifecycle): pass
        class FakeLifecycle:
            preflight_open=True
            pipe_name='synthetic'
            session=(1,2,3,4)
            lease=(5,6)
            stop_token=(7,8)
            owners={'local':(11,111),'cluster':(22,222)}
            transport=types.SimpleNamespace(target_exited=lambda:False)
            released=False
            target_exit_confirmed=False
            def lane_environment(self,lane): return None
            def claim_lane(self,lane,process): pass
            def end_preflight(self): pass
            def request_stop(self,**kwargs): pass
            def retire_lane(self,lane,receipt):
                if receipt!='synthetic-retirement-proof':raise AssertionError('formal proof expected')
            def release(self): self.released=True
        out_root=Path(__import__('os').environ['BF2OE_TEST_TEMP'])
        with tempfile.TemporaryDirectory(prefix='entry-',dir=str(out_root)) as temporary:
            out=Path(temporary)/'session'
            popen_calls=[]
            class FakePopen:
                next_pid=700
                def __init__(self,command,**kwargs):
                    self.command=list(command);self.returncode=0;self.pid=FakePopen.next_pid
                    FakePopen.next_pid+=1;popen_calls.append(self.command)
                    lane=self.command[self.command.index('--session')-1]
                    session=Path(self.command[self.command.index('--session')+1])
                    row=dict(schema='BF2OE_AI_CAPTURE_ONLY_V1',status='no_ready_contexts',lane=lane,
                        pid=123,creation_ticks=456,sample_count=0,sample_limit=2,max_wait_seconds=30,
                        stop_reason='deadline',snapshot_completed=False,threads_resumed=None,
                        workers_started=0,publish_calls=0,adopted_results=0)
                    (session/lane/'CAPTURE_ONLY.json').write_text(json.dumps(row),encoding='utf-8')
                    (session/lane/'WORKER_EXIT.json').write_text(json.dumps(
                        dict(pids=[],exit_codes=[],errors=[],transport=[])),encoding='utf-8')
                    capture_dir=session/lane/('capture' if lane=='local' else 'formal')
                    capture_dir.mkdir(parents=True,exist_ok=True)
                    (capture_dir/'CAPTURE.json').write_text(json.dumps(dict(pid=123,creation_ticks=456,
                        restored=True,freed=True,static_dispatch_inactive=True,mapping_unmapped=True,
                        error='',cleanup_error='')),encoding='utf-8')
                def poll(self): return self.returncode
            fake_pipe=types.ModuleType('ail2_command_pipe')
            fake_pipe.verified_unstarted=lambda *args:'synthetic-unstarted-proof'
            fake_pipe.verified_phase_retirement=lambda *args,**kwargs:'synthetic-retirement-proof'
            lifecycle=FakeLifecycle();debt_before=list(run.SERVICE_RECOVERY_DEBT)
            config=dict(pid=123,creation_ticks=456,service_mode=True,fixture=False,resident=True,seconds=0,
                host_identity={'pid':42,'creation_ticks':4242},native_lifecycle={'session':[1,2,3,4],'lease':[5,6]},
                validation_mode='normal-compact')
            with patch.dict(sys.modules,{'ail2_command_pipe':fake_pipe}), \
                 patch.object(run,'SessionLease',FakeLease), \
                 patch.object(run,'SessionTelemetry',FakeTelemetry), \
                 patch.object(run,'current_identity',return_value={'pid':99,'creation_ticks':999}), \
                 patch.object(run.subprocess,'Popen',FakePopen):
                result=run.execute(out,config,product_adapter=FakeAdapter(),host_guard=FakeHost(),
                    native_lifecycle=lifecycle,capture_only=True)
            self.assertTrue(result['diagnostic_completed'],result)
            self.assertEqual(result['functional_acceptance'],'not_run')
            self.assertEqual(result['contexts_captured'],0)
            self.assertEqual((result['workers_started'],result['publish_calls'],result['adopted_results']),(0,0,0))
            self.assertTrue(result['cleanup_confirmed'])
            self.assertTrue(lifecycle.released)
            self.assertEqual(len(popen_calls),2)
            self.assertTrue(all('--capture-only' in command for command in popen_calls))
            self.assertTrue(all('worker.exe' not in ' '.join(command).lower() and '--start' not in command for command in popen_calls))
            self.assertFalse((out/'FORMAL').exists())
            self.assertFalse(any((out/lane/'READY.json').exists() for lane in run.SOURCES))
            self.assertEqual(run.SERVICE_RECOVERY_DEBT,debt_before)

    def test_formal_owner_start_is_guarded_by_non_capture_branch(self):
        source=Path(run.__file__).read_text(encoding="utf-8-sig")
        tree=ast.parse(source)
        execute=next(n for n in tree.body if isinstance(n,ast.FunctionDef) and n.name=="execute")
        guards=[]
        for node in ast.walk(execute):
            if isinstance(node,ast.If) and isinstance(node.test,ast.Name) and node.test.id=="capture_only":
                segment=ast.get_source_segment(source,node) or ""
                if "total = sum(read(out/lane/'READY.json')" in segment and "'--start'" in segment:
                    guards.append(segment)
        self.assertEqual(len(guards),1)
        self.assertIn("workers_started=0",source)

if __name__=="__main__":unittest.main()
