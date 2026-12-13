"""Persistent preparation: production Python with synthetic ring/owner I/O only."""
import ast
from contextlib import nullcontext
import importlib.util
import json
import os
from pathlib import Path
import struct
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

SERVICE=Path(__file__).resolve().parents[1]
JOINT=SERVICE/'source/candidates/ai-joint-cancel-race-20261024'
sys.path.insert(0,str(JOINT))
import bridge_support
import product_preparation as preparation
from ail2_command_pipe import LaneRetirementJournal, _native_cleanup
from product_preparation import snapshot_specs, capture_only_record

TEMP_ROOT=Path(os.environ['BF2OE_TEST_TEMP']).resolve()
TEMP_ROOT.mkdir(parents=True,exist_ok=True)


def save(path,value):
    temporary=Path(path).with_suffix('.tmp')
    temporary.write_text(json.dumps(value),encoding='utf-8')
    os.replace(temporary,path)


def function(file,name,namespace):
    tree=ast.parse((JOINT/file).read_text(encoding='utf-8-sig'))
    node=next(n for n in ast.walk(tree) if isinstance(n,ast.FunctionDef) and n.name==name)
    exec(compile(ast.Module(body=[node],type_ignores=[]),str(JOINT/file),'exec'),namespace)
    return namespace[name]


class Clock:
    def __init__(self):self.now=0;self.on_sleep=lambda:None
    def monotonic(self):return self.now
    def sleep(self,_):self.now+=1;self.on_sleep()


class Child:
    returncode=None
    def poll(self):return self.returncode
    def communicate(self,timeout=None):
        if self.returncode is None:raise AssertionError('owner still running')
        return 'synthetic owner returned',''


class PreparationWaitTests(unittest.TestCase):
    def setUp(self):
        self.temporary=tempfile.TemporaryDirectory(dir=TEMP_ROOT)
        self.addCleanup(self.temporary.cleanup)
        self.root=Path(self.temporary.name);self.clock=Clock()
        self.config=dict(pid=17368,creation_ticks=12345,resident=True,controller=dict(pid=10,creation_ticks=20),
            native_lifecycle=dict(session=[1,2,3,4],lease=[5,6]))
        self.publisher=dict(pid=30,creation_ticks=40)
        self.base=0x3000000;self.calls=[];self.cap_updates={}
        self.child=Child();self.sent=False;self.events_at=140;self.cancel_at=None;self.fail_ring=False
        self.saves=0

    def pair(self,lane,resource=1):
        first=dict(kind=1,**{f'w{i}':0 for i in range(16)})
        ready=dict(kind=2,**{f'w{i}':0 for i in range(16)})
        delta=(resource-1)*0x100
        first.update(w0=resource,w3=0x1100+delta,w4=0,w5=1,w12=0x2200+delta,w14=3)
        ready.update(w0=resource,w1=0x1100+delta,w2=2,w3=0x3300,w4=0x4400,w5=0,w6=1,w13=0x2200+delta,w10=3)
        if lane=='cluster':ready['w5']=0x5500
        first['sequence_extended']=2*resource-1;ready['sequence_extended']=2*resource
        return first,ready

    def encoded(self,lane):
        records=[]
        for index,event in enumerate(self.pair(lane)):
            seq=2*index+1;meta=[seq,event['kind'],0,0,7,0,0,0]
            values=[event[f'w{i}'] for i in range(16)]
            records.append(struct.pack('<32I',*(meta+values[:8]+[seq+1]+meta[1:]+values[8:])))
        return b''.join(records)

    def setup_lane(self,lane='local',capture_only=False,max_wait_seconds=30,sample_limit=2):
        self.lane=lane;self.out=self.root/lane;self.out.mkdir()
        self.folder=self.out/'preparation'
        relative=('ai-path-expanded-20261023' if lane=='local' else 'ai-cluster-goal-terminal-20261024')
        self.decoder=bridge_support.load('_discovery_test_'+lane,JOINT.parent/relative/'realtime_reader.py')
        self.discovery=preparation.Discovery(lane,self.root,self.out,self.config,self.publisher,self.decoder,
            self.save,8,4,capture_only=capture_only,max_wait_seconds=max_wait_seconds,sample_limit=sample_limit)
        self.journal=LaneRetirementJournal(self.root,lane,self.config,self.publisher)
        self.native=SimpleNamespace(NATIVE=Path('synthetic-owner-not-executed.exe'),invoke=self.invoke,
            helper=SimpleNamespace(probe_clock=lambda:{}))
        self.payload=SimpleNamespace(SIZE=128,ENTRY_RVA=1,EXIT_RVA_ARGUMENT='2',ENTRY_ORIGINAL=b'abcde',
            EXIT_HEX_ARGUMENT='abcde',SITES={},build=lambda *args:b'payload')
        self.reader=SimpleNamespace(creation_ticks=self.config['creation_ticks'])

    def save(self,path,value):self.saves+=1;save(path,value)

    def run_cleanup(self,command,**kwargs):
        value=self.invoke(command[1],*command[2:])
        return SimpleNamespace(returncode=0,stdout=json.dumps(value),stderr='')

    def invoke(self,command,*args):
        self.calls.append(command)
        if command=='--allocate':return dict(pid=self.config['pid'],creation_ticks=self.config['creation_ticks'],allocation_base=self.base)
        if command=='--request-stop':self.sent=True;return dict(stop_requested=True)
        if command=='--publisher-done':
            if not self.sent:raise AssertionError('DONE before STOP')
            value=dict(pid=self.config['pid'],creation_ticks=self.config['creation_ticks'],restored=True,freed=True,
                static_dispatch_inactive=True,mapping_unmapped=True,error='',cleanup_error='')
            value.update(self.cap_updates);save(self.folder/'CAPTURE.json',value)
            self.child.returncode=0
            return dict(publisher_done=True)
        raise AssertionError('unexpected command '+command)

    def read(self,address,size):
        if self.cancel_at is not None and self.clock.now>=self.cancel_at:(self.root/'STOP').touch()
        memory=bytearray(0x10200);memory[:8]=b'BF2HSP01'
        struct.pack_into('<I',memory,20,self.decoder.CAPACITY)
        struct.pack_into('<I',memory,28,1)
        struct.pack_into('<I',memory,32,26 if self.lane=='local' else 30)
        struct.pack_into('<I',memory,0x44,2)
        if self.sent:struct.pack_into('<I',memory,0x50,1)
        if self.fail_ring and address==self.base+0x10000:raise RuntimeError('synthetic ring read failure')
        if self.events_at is not None and self.clock.now>=self.events_at:
            struct.pack_into('<I',memory,16,4);memory[0x10000:0x10100]=self.encoded(self.lane)
        offset=address-self.base
        return bytes(memory[offset:offset+size])

    def capture(self):
        with patch.object(bridge_support.subprocess,'CREATE_NO_WINDOW',0,create=True), \
             patch.object(bridge_support.subprocess,'Popen',return_value=self.child) as popen, \
             patch.object(bridge_support.subprocess,'run',side_effect=self.run_cleanup), \
             patch.object(bridge_support,'shared_reader',return_value=nullcontext(SimpleNamespace(read=self.read))):
            with self.journal.native_call(self.folder):
                result=bridge_support.prepare_local(self.native,self.payload,dict(pid=self.config['pid'],aidll_base=0x10000000),
                    self.reader,8,self.folder,self.save,discovery=self.discovery)
            self.assertEqual(popen.call_args.args[0][1],'--capture-resident')
            return result

    def test_empty_past_old_deadlines_then_real_pairs_complete_same_allocation(self):
        with patch.object(preparation,'time',self.clock),patch.object(bridge_support,'time',self.clock):
            self.setup_lane();self.capture()
        self.assertGreaterEqual(self.clock.now,140)
        self.assertEqual(self.calls,['--allocate','--request-stop','--publisher-done'])
        self.assertEqual(self.journal.attempts,[dict(folder='preparation',returned=True)])
        self.assertEqual(len(list(self.out.rglob('ALLOCATED.json'))),1)
        self.assertEqual(len(self.discovery.requests),1)
        self.assertEqual(self.discovery.inputs_seen,1);self.assertEqual(self.discovery.ready_pairs,1)
        self.assertEqual(self.discovery.event_kinds,{'1':1,'2':1,'7':0,'8':0,'other':0})
        value=json.loads((self.out/'PREPARATION_WAIT.json').read_text())
        self.assertEqual(value['phase'],'discovered');self.assertFalse(value['observer_running'])
        self.assertEqual(value['observer_counter'],4)
        self.assertEqual(value['event_kinds'],self.discovery.event_kinds)
        self.assertLess(self.saves,160)
        _native_cleanup(self.out,self.journal.attempts,self.config['pid'],self.config['creation_ticks'])
        specs=function('local_runtime.py','specs_from',dict(read=lambda p:json.loads(p.read_text())))(self.folder)
        self.assertEqual(specs,[(0x1100,2,0x3300,0x4400,0x2200)])

    def test_empty_wait_retains_current_header_without_extra_reads_or_health_inference(self):
        with patch.object(preparation,'time',self.clock):
            self.setup_lane()
            header=bytearray(self.read(self.base,0x54))
            struct.pack_into('<I',header,0x48,1)
            def no_read(*_):raise AssertionError('diagnostic must reuse the supplied header')
            with patch.object(self.decoder,'drain',return_value=[]):
                reader=SimpleNamespace(read=no_read)
                self.clock.now=1
                self.assertFalse(self.discovery.observe(reader,self.base,header))
                value=json.loads((self.out/'PREPARATION_WAIT.json').read_text())
                self.assertEqual(value['native_observer'],dict(log_active=0,raw_counter=0,
                    owner_state=1,installation_state=2,publisher_pin=1,stop_requested=0,logger_quiescent=0))
                self.assertEqual(value['phase'],'waiting-for-requests')
                struct.pack_into('<I',header,0x0c,1)
                self.clock.now=2
                self.assertFalse(self.discovery.observe(reader,self.base,header))
                value=json.loads((self.out/'PREPARATION_WAIT.json').read_text())
                self.assertEqual(value['native_observer']['log_active'],1)
                self.assertEqual(value['ready_pairs'],0)

    def test_cluster_late_pair_uses_same_resident_preparation(self):
        with patch.object(preparation,'time',self.clock),patch.object(bridge_support,'time',self.clock):
            self.setup_lane('cluster');self.capture()
        request=next(iter(self.discovery.requests.values()))
        self.assertEqual((request['graph'],request['selector']), (0x1100,3))
        self.assertEqual(request['ready_event']['w5'],0x5500)
        _native_cleanup(self.out,self.journal.attempts,self.config['pid'],self.config['creation_ticks'])

    def test_stop_while_empty_retires_observer_without_ready_or_workers(self):
        self.events_at=None;self.cancel_at=120
        with patch.object(preparation,'time',self.clock),patch.object(bridge_support,'time',self.clock):
            self.setup_lane();self.capture()
        self.assertEqual(self.discovery.phase,'cancelled');self.assertFalse(self.discovery.requests)
        self.assertFalse((self.out/'READY.json').exists());self.assertEqual(self.journal.worker_launches,0)
        self.assertEqual(self.calls,['--allocate','--request-stop','--publisher-done'])
        _native_cleanup(self.out,self.journal.attempts,self.config['pid'],self.config['creation_ticks'])

    def test_cleanup_failure_preserves_debt_and_does_not_retry_or_report_success(self):
        self.events_at=None;self.cancel_at=120
        self.cap_updates=dict(freed=False,mapping_unmapped=False,cleanup_error='retained mapping')
        with patch.object(preparation,'time',self.clock),patch.object(bridge_support,'time',self.clock):
            self.setup_lane()
            with self.assertRaisesRegex(RuntimeError,'cleanup failed') as caught:self.capture()
        self.assertFalse(caught.exception.preparation_cleanup_result['cleanup_confirmed'])
        self.assertEqual(self.discovery.phase,'failed');self.assertEqual(self.calls.count('--allocate'),1)
        with self.assertRaisesRegex(RuntimeError,'retains resources'):
            _native_cleanup(self.out,self.journal.attempts,self.config['pid'],self.config['creation_ticks'])
        self.assertFalse((self.out/'RETIREMENT.json').exists())

    def test_capture_only_no_event_deadline_stops_and_retires_without_free(self):
        self.events_at=None
        with patch.object(preparation,'time',self.clock),patch.object(bridge_support,'time',self.clock):
            self.setup_lane(capture_only=True,max_wait_seconds=12);self.capture()
        self.assertGreaterEqual(self.clock.now,12)
        self.assertEqual(self.discovery.stop_reason,'deadline')
        self.assertFalse(self.discovery.samples)
        self.assertEqual(self.calls,['--allocate','--request-stop','--publisher-done'])
        self.assertTrue(json.loads((self.folder/'CAPTURE.json').read_text())['freed'])
        self.assertNotIn('--free',self.calls)
        record=capture_only_record(self.discovery,self.config['pid'],self.config['creation_ticks'])
        self.assertEqual(record['status'],'no_ready_contexts')
        self.assertEqual(record['workers_started'],0)

    def test_capture_only_success_stops_at_cap_and_snapshot_specs_are_exact(self):
        self.events_at=2
        with patch.object(preparation,'time',self.clock),patch.object(bridge_support,'time',self.clock):
            self.setup_lane(capture_only=True,max_wait_seconds=12,sample_limit=1);self.capture()
        self.assertEqual(self.discovery.stop_reason,'sample_limit')
        samples=list(self.discovery.samples.values())
        self.assertEqual(len(samples),1)
        specs=snapshot_specs('local',samples,self.config['pid'],self.config['creation_ticks'],limit=1)
        self.assertEqual(specs,[(0x1100,2,0x3300,0x4400,0x2200)])
        self.assertEqual(self.calls,['--allocate','--request-stop','--publisher-done'])
        self.assertNotIn('--free',self.calls)
        record=capture_only_record(self.discovery,self.config['pid'],self.config['creation_ticks'],
            dict(pid=self.config['pid'],creation_ticks=self.config['creation_ticks'],threads_resumed=True,
                 maps=[dict(tree=0x1100,cost_object=0x2200)]))
        self.assertEqual(record['status'],'captured')
        self.assertEqual((record['workers_started'],record['publish_calls'],record['adopted_results']),(0,0,0))

    def test_capture_only_exception_uses_stop_restore_cleanup(self):
        self.fail_ring=True
        self.events_at=0
        with patch.object(preparation,'time',self.clock),patch.object(bridge_support,'time',self.clock):
            self.setup_lane(capture_only=True,max_wait_seconds=12)
            with self.assertRaisesRegex(RuntimeError,'synthetic ring read failure'):
                self.capture()
        cleanup=json.loads((self.folder/'PREPARATION_CLEANUP.json').read_text())
        self.assertTrue(cleanup['cleanup_confirmed'])
        self.assertEqual(self.calls,['--allocate','--request-stop','--publisher-done'])
        self.assertNotIn('--free',self.calls)

    def test_capture_only_cluster_samples_use_matched_tree_graph_ready_fields(self):
        with patch.object(preparation,'time',self.clock):
            self.setup_lane('cluster',capture_only=True,max_wait_seconds=30,sample_limit=2)
            events=[]
            for resource in (1,2):events.extend(self.pair('cluster',resource))
            self.discovery.process(events)
            header=self.read(self.base,0x54)
            should_stop=self.discovery.observe(SimpleNamespace(read=self.read),self.base,header)
        self.assertTrue(should_stop)
        self.assertEqual(self.discovery.stop_reason,'sample_limit')
        samples=list(self.discovery.samples.values())
        specs=snapshot_specs('cluster',samples,self.config['pid'],self.config['creation_ticks'])
        self.assertEqual(specs,[(0x2200,0x1100,3,2,0x3300,0x4400,0x5500,0),
                                (0x2300,0x1200,3,2,0x3300,0x4400,0x5500,0)])
    def test_wait_identity_freshness_and_phase_are_required(self):
        with patch.object(preparation,'time',self.clock):
            self.setup_lane();self.discovery.observe(SimpleNamespace(read=self.read),self.base,self.read(self.base,0x54))
            self.clock.now=1;self.discovery.publish(force=True)
            valid=json.loads((self.out/'PREPARATION_WAIT.json').read_text())
            self.assertIsNotNone(preparation.waiting_progress(self.root,'local',self.config))
            for changes in (dict(pid=99),dict(creation_ticks=99),dict(native_lifecycle={}),
                            dict(phase='starting-observer'),dict(observer_running=False),dict(heartbeat_monotonic=-6),
                            dict(heartbeat_monotonic=3)):
                with self.subTest(changes=changes):
                    save(self.out/'PREPARATION_WAIT.json',dict(valid,**changes))
                    self.assertIsNone(preparation.waiting_progress(self.root,'local',self.config))
            save(self.out/'PREPARATION_WAIT.json',valid)
            self.clock.now=7
            self.assertIsNone(preparation.waiting_progress(self.root,'local',self.config))

    def test_status_write_retries_transient_errors_and_remembers_persistent_errors(self):
        with patch.object(preparation.time,'sleep',return_value=None):
            self.setup_lane()
            attempts=[]
            def transient(path,value):
                attempts.append(dict(value))
                if len(attempts)<3:raise PermissionError('transient status denial')
                save(path,value)
            self.discovery.save=transient
            self.discovery.phase='waiting-for-requests'
            self.discovery.publish(force=True)
            self.assertEqual(len(attempts),3)
            self.assertEqual(self.discovery.status_write_failures,2)
            self.assertEqual(self.discovery.status_write_retries,2)
            self.assertIsNone(self.discovery.status_write_error)
            recovered=json.loads((self.out/'PREPARATION_WAIT.json').read_text())
            self.assertEqual(recovered['status_write_failures'],2)
            self.assertEqual(recovered['status_write_retries'],2)
            self.assertIn('PermissionError: transient status denial',recovered['status_write_error'])
            self.assertFalse(recovered['status_write_error_active'])

            attempts.clear()
            def denied(_path,_value):
                attempts.append(True)
                raise PermissionError('persistent status denial')
            self.discovery.save=denied
            self.discovery.last_write=None
            self.discovery.next_retry_at=0
            self.events_at=0
            header=self.read(self.base,0x54)
            self.discovery.observe(SimpleNamespace(read=self.read),self.base,header)
            self.assertEqual(len(attempts),preparation.STATUS_WRITE_ATTEMPTS)
            self.assertEqual(self.discovery.status_write_failures,5)
            self.assertIn('persistent status denial',self.discovery.status_write_error)
            self.assertEqual(self.discovery.inputs_seen,1)
            self.assertEqual(self.discovery.ready_pairs,1)
            self.assertEqual(len(self.discovery.requests),1)
            with patch('builtins.print') as report:
                self.discovery.finish(clean=True)
            self.assertEqual(report.call_count,1)
            self.assertIn('persistent status denial',report.call_args.args[0])
            self.assertIn('failed writes',report.call_args.args[0])

    def test_cancel_only_events_are_counted_without_fabricating_input_pairs(self):
        with patch.object(preparation.time,'sleep',return_value=None):
            self.setup_lane()
            self.discovery.process([dict(kind=8,w0=0x50000)])
            self.discovery.phase='waiting-for-requests'
            self.discovery.publish(force=True)
        value=json.loads((self.out/'PREPARATION_WAIT.json').read_text())
        self.assertEqual(value['inputs_seen'],0)
        self.assertEqual(value['ready_pairs'],0)
        self.assertEqual(value['matched_maps'],0)
        self.assertEqual(value['event_kinds'],{'1':0,'2':0,'7':0,'8':1,'other':0})
        self.assertEqual(value['observed_events'],1)

    def test_ready_wait_extends_only_live_discovery_and_stale_still_times_out(self):
        with patch.object(preparation,'time',self.clock):
            self.setup_lane();self.discovery.phase='waiting-for-requests'
            self.discovery.publish(force=True)
            ready=self.out/'READY.json'
            def progress():
                self.discovery.publish(force=True)
                if self.clock.now==140:ready.touch()
            self.clock.on_sleep=progress
            until=function('run.py','until',dict(time=self.clock,check=lambda:None,out=self.root,config=self.config,
                waiting_progress=preparation.waiting_progress))
            until([ready],65,discovery_lane='local')
            self.assertEqual(self.clock.now,140)
            self.clock.on_sleep=lambda:None
            with self.assertRaises(TimeoutError):until([self.out/'NEVER'],65,discovery_lane='local')
            self.assertLessEqual(self.clock.now,211)
            (self.root/'STOP').touch()
            with self.assertRaisesRegex(RuntimeError,'STOP'):until([self.out/'NEVER'],65,discovery_lane='local')

    def test_other_lane_wait_past_90_remains_stop_cancellable(self):
        wait=function('lane.py','wait',dict(time=self.clock))
        def progress():
            if self.clock.now==120:(self.root/'STOP').touch()
        self.clock.on_sleep=progress
        with self.assertRaisesRegex(RuntimeError,'stopped'):
            wait(self.root/'PREPARE_CLUSTER',self.root,timeout=None)
        self.assertEqual(self.clock.now,120)

    def test_discovery_storage_bounded_and_activity_reports_waiting_not_success(self):
        with patch.object(preparation,'time',self.clock):
            self.setup_lane();self.discovery.limit=3
            events=[]
            for i in range(20):
                first,ready=self.pair('local',i);first['w3']+=i;ready['w1']+=i
                events.extend((first,ready))
            self.discovery.process(events)
            self.assertEqual(len(self.discovery.active),3);self.assertEqual(len(self.discovery.requests),4)
            self.assertEqual(self.discovery.evicted_inputs,17)
            self.discovery.phase='waiting-for-requests';self.discovery.publish(force=True)
            save(self.root/'SESSION.json',self.config)
            controller_namespace=dict(Path=Path,json=json,waiting_progress=preparation.waiting_progress)
            function('product_controller.py','_activity_stage',controller_namespace)
            activity=function('product_controller.py','_activity_snapshot',controller_namespace)(self.root)
            self.assertEqual(activity['state'],'waiting-for-requests')
            self.assertEqual(activity['stage'],'waiting-for-input')
            status=activity['lanes']['local']['preparation']
            self.assertEqual(status['inputs_seen'],20);self.assertEqual(status['ready_pairs'],20)
            self.assertIn('seam has not fired',status['reason'])


if __name__=='__main__':unittest.main()
