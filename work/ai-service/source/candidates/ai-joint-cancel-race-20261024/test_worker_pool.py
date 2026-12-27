"""Owned worker fixtures only; never opens or starts a game process."""
import argparse
import ast
from pathlib import Path
import queue
import struct
import tempfile
import threading
import unittest
from unittest import mock
from collections import Counter
from types import SimpleNamespace

import worker_pool as pool_module
import runtime_telemetry
from idle_poll import has_work

HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[4]
LOCAL_EXE=HERE.parent/'ai-worker-material-20261024/local_worker.exe'
CLUSTER_EXE=HERE.parent/'ai-worker-cluster-cut-20261024/cluster_worker.exe'
OUT=ROOT/'temp/worker-pool-tests'


def local_graph(path,generation):
    scale=1.+generation*.05
    materials=(1,1,1) if generation%2 else (1,1,0)
    polygons=b''.join(struct.pack('<BBHI3f',3,m,10+i,i*3,0.,1.-i*.01,i*.005) for i,m in enumerate(materials))
    vertices=struct.pack('<12f',0,0,0,scale,.1,.7,2*scale,0,1,3*scale,.2,1.4)
    indices=struct.pack('<9I',0,1,2,1,2,3,1,2,3)
    neighbors=struct.pack('<9I',1,0xffffffff,0xffffffff,2,0xffffffff,0xffffffff,0xffffffff,0xffffffff,0xffffffff)
    costs=struct.pack('<3f',-1.,scale,1.25)
    path.write_bytes(struct.pack('<8s6IQ',b'PASTAR01',3,4,9,9,3,0,generation)+polygons+vertices+indices+neighbors+costs)


def cluster_graph(path,generation):
    data=bytearray(struct.pack('<8s4IQ',b'CASTAR01',3,4,1,0,generation))
    for first,degree in ((0,1),(1,2),(3,1)):
        data+=struct.pack('<IIHHHBB',0xcdcdcdcd,0xcccccccc,first,degree,0,0,0xcd)
    for x,dst,poly in ((0,1,10),(0,0,10),(10,2,20),(10,1,20)):
        data+=struct.pack('<3fHHI',x,0,0,dst,0xcdcd,poly)
    path.write_bytes(data+struct.pack('<f',10.+generation))


def job(lane,index):
    value=dict(request_id=index,generation=index+100,start=0,goal=2,
        xyz_bits=list(struct.unpack('<6I',struct.pack('<6f',0,0,0,2.8,.3,1))))
    if lane=='local':
        value.update(config2c=0,config30=0,flag34=0,slope_mode=1,
            alternate_goals=[],allowed_regions=[],material_overrides=[])
    else:
        value.update(selector=0,max_iterations=0,max_depth=0xffffffff,input_revision=index,
            enabled_overlay=[1,int(index%3!=0),int(index%5!=0)])
    return value


def stable(answer):
    return {k:v for k,v in answer.items() if k not in ('finished_tsc','finished_aux')}


class DrainWorker:
    def __init__(self):
        self.outputs=queue.Queue()
        self.drain_calls=0
        self.failure=None

    def drain(self):
        self.drain_calls+=1
        if self.failure is not None:raise self.failure
        replies=[]
        while True:
            try:replies.append(self.outputs.get_nowait())
            except queue.Empty:return replies


def drain_fixture(generations):
    """Use the real pool routing and endpoint queues without starting workers."""
    pool=pool_module.SharedPool.__new__(pool_module.SharedPool)
    pool._lock=threading.RLock()
    pool.workers=[DrainWorker(),DrainWorker()]
    pool.inflight={}
    pool.split={}
    pool.contexts={}
    pool.endpoints={}
    for generation in generations:
        endpoint=pool_module.Endpoint.__new__(pool_module.Endpoint)
        endpoint.pool=pool
        endpoint.outputs=queue.Queue()
        endpoint.sent=endpoint.completed=0
        pool.contexts[generation]=endpoint
        pool.endpoints[generation]=endpoint
    return pool


def queue_reply(pool,worker,batch,generation):
    envelope=dict(result=dict(batch_id=batch,graph_generation=generation),received={})
    pool.inflight[batch]=generation
    pool.contexts[generation].sent+=1
    pool.workers[worker].outputs.put(envelope)
    return envelope


class ClusterEncodingTests(unittest.TestCase):
    def test_frame_and_pending_copy_share_one_validated_input(self):
        first,second=job('cluster',1),job('cluster',2)
        expected=pool_module.CLUSTER.encode(9,4,[first,second],3)
        copies,frame=pool_module.CLUSTER.encode_batch(9,4,[first,second],3)
        self.assertEqual(frame,expected)
        first['enabled_overlay'][0]=0
        second['xyz_bits'][0]=123
        self.assertEqual(copies,[job('cluster',1),job('cluster',2)])
        self.assertEqual(pool_module.CLUSTER.encode(9,4,copies,3),frame)

    def test_overlay_shape_and_revision_are_not_coerced(self):
        for key,value in [('input_revision',0),('input_revision',True),('input_revision',2**32),
                ('enabled_overlay',[1,0]),('enabled_overlay',[1,True,0]),
                ('enabled_overlay',[1,2,0]),('enabled_overlay',bytes([1,1,0]))]:
            with self.subTest(key=key,value=value),self.assertRaises(ValueError):
                bad=job('cluster',2)
                bad[key]=value
                pool_module.CLUSTER.encode_batch(9,4,[job('cluster',1),bad],3)


def distant(index):
    row = job('local', index)
    row['xyz_bits'][3] = struct.unpack('<I', struct.pack('<f', 128.0))[0]
    return row


class SplitTests(unittest.TestCase):
    def test_split_requires_only_ready_group(self):
        source = ast.parse((HERE/'local_runtime.py').read_text(encoding='utf8'))
        submit = next(f for f in ast.walk(source) if isinstance(f, ast.FunctionDef) and f.name == 'submit')
        endpoint = pool_module.Endpoint.__new__(pool_module.Endpoint)
        endpoint.pool = mock.Mock()
        events = [{'kind': 1}, {'kind': 2}, {'kind': 2}]
        env = dict(services={1: endpoint}, Endpoint=pool_module.Endpoint, events=events)
        exec(compile(ast.Module(body=[submit], type_ignores=[]), 'local_runtime', 'exec'), env)
        rows = [distant(1), distant(2)]
        for flag in (True, False):
            env['submit'](1, 7, rows)
            endpoint.pool.submit.assert_called_with(endpoint, 7, rows, allow_split=flag)
            events.append({'kind': 2})

    def test_partial_refusal_stops_admission(self):
        pool = drain_fixture([1])
        pool.lane = 'local'
        pool.closed = pool.finishing = False
        pool.workers = [mock.Mock(encode_ns=0), mock.Mock(encode_ns=0)]
        pool.workers[1].submit_frame.return_value = False
        endpoint = pool.contexts[1]
        endpoint.graph_generation = 1
        endpoint.encode = lambda batch, jobs: (jobs, bytes(100))
        with self.assertRaisesRegex(RuntimeError, 'refused split'):
            endpoint.submit(7, [distant(1), distant(2)], allow_split=True)
        self.assertTrue(pool.finishing)
        self.assertFalse(pool.inflight or pool.split or endpoint.sent)
        with self.assertRaisesRegex(RuntimeError, 'no longer accepts'):
            endpoint.submit(7, [distant(1)])
        self.assertTrue(endpoint.outputs.empty())

    def test_hint_bounds(self):
        cut = pool_module.local_split
        self.assertEqual(cut([distant(1), job('local', 2)]), 0)
        self.assertEqual(cut([distant(1), distant(2)]), 1)
        self.assertEqual(cut([distant(1)] * 33), 0)
        bad = distant(3)
        bad['xyz_bits'][0] = 0x7fc00000
        self.assertEqual(cut([distant(1), bad, distant(2)]), 0)

    def test_reverse_order_no_partial_delivery(self):
        pool = drain_fixture([1])
        pool.inflight[8] = 1
        pool.split[8] = {}
        def part(worker, stamp):
            row = queue_reply(pool, worker, 8, 1)
            row['received']['host_ns'] = stamp
            row['result'].update(results=[worker], host_wall_ms=worker+1)
        part(1, 30)
        pool.route()
        self.assertTrue(pool.contexts[1].outputs.empty())
        self.assertIn(8, pool.inflight)
        part(0, 20)
        pool.route()
        reply, = pool.contexts[1].drain_ready()
        self.assertEqual(reply['received']['host_ns'], 30)
        self.assertEqual(reply['result']['results'], [0, 1])
        self.assertEqual(reply['result']['host_wall_ms'], 2)
        self.assertFalse(pool.inflight or pool.split)

    def test_duplicate_fragment_rejected(self):
        pool = drain_fixture([1])
        pool.split[8] = {}
        for _ in range(2):
            queue_reply(pool, 1, 8, 1)
        with self.assertRaisesRegex(ValueError, 'duplicate local batch part'):
            pool.route()
        self.assertTrue(pool.contexts[1].outputs.empty())


class DrainServicesTests(unittest.TestCase):
    def test_each_shared_pool_is_polled_once_and_all_context_replies_survive(self):
        first=drain_fixture((1,2,3))
        second=drain_fixture((4,5))
        expected=[]
        for pool in (first,second):
            for index,generation in enumerate(pool.contexts):
                expected.append((generation,queue_reply(pool,index%2,generation,generation)))
        services=dict(first.endpoints)
        services.update(second.endpoints)
        self.assertEqual(list(pool_module.drain_services(services)),expected)
        self.assertEqual([worker.drain_calls for worker in first.workers+second.workers],[1,1,1,1])
        self.assertFalse(first.inflight or second.inflight)
        self.assertTrue(all(endpoint.completed==endpoint.sent for endpoint in services.values()))

    def test_next_poll_is_fresh_and_delivers_late_reply(self):
        pool=drain_fixture((1,2,3,4))
        self.assertEqual(list(pool_module.drain_services(pool.endpoints)),[])
        reply=queue_reply(pool,1,7,3)
        self.assertEqual(list(pool_module.drain_services(pool.endpoints)),[(3,reply)])
        self.assertEqual([worker.drain_calls for worker in pool.workers],[2,2])
        self.assertEqual(list(pool_module.drain_services(pool.endpoints)),[])
        self.assertEqual([worker.drain_calls for worker in pool.workers],[3,3])

    def test_legacy_services_each_drain_once_alongside_pool(self):
        pool=drain_fixture((1,2,3))
        first,second=DrainWorker(),DrainWorker()
        first.outputs.put('legacy one')
        second.outputs.put('legacy two')
        services=dict(pool.endpoints)
        services.update(legacy1=first,legacy2=second)
        self.assertEqual(list(pool_module.drain_services(services)),
            [('legacy1','legacy one'),('legacy2','legacy two')])
        self.assertEqual([first.drain_calls,second.drain_calls],[1,1])
        self.assertEqual([worker.drain_calls for worker in pool.workers],[1,1])

    def test_physical_error_is_not_hidden_by_logical_queues(self):
        pool=drain_fixture((1,2,3))
        pool.workers[0].failure=RuntimeError('fixture physical failure')
        with self.assertRaisesRegex(RuntimeError,'fixture physical failure'):
            list(pool_module.drain_services(pool.endpoints))
        self.assertEqual(pool.workers[0].drain_calls,1)

    def test_lane_guard_still_marks_stop_on_failure_marker_or_route_exception(self):
        tree=ast.parse((HERE/'lane.py').read_text(encoding='utf-8-sig'))
        function=next(node for node in ast.walk(tree)
            if isinstance(node,ast.FunctionDef) and node.name=='guarded_route')
        OUT.mkdir(parents=True,exist_ok=True)
        for lane in ('local','cluster'):
            with self.subTest(lane=lane), tempfile.TemporaryDirectory(dir=OUT) as temporary:
                session=Path(temporary)
                route=mock.Mock(return_value=[])
                namespace=dict(session=session,args=SimpleNamespace(lane=lane),original_route=route,
                    fault_marker=session/('FAIL_'+lane.upper()))
                exec(compile(ast.fix_missing_locations(ast.Module(body=[function],type_ignores=[])),
                    str(HERE/'lane.py'),'exec'),namespace)
                guarded=namespace['guarded_route']
                self.assertEqual(guarded(),[])
                route.assert_called_once_with()
                marker=session/('FAIL_'+lane.upper())
                marker.touch()
                with self.assertRaisesRegex(RuntimeError,'injected joint worker failure'):
                    guarded()
                self.assertTrue((session/'STOP').exists())
                self.assertEqual(route.call_count,1)
                marker.unlink()
                (session/'STOP').unlink()
                route.side_effect=RuntimeError('fixture pool route fault')
                with self.assertRaisesRegex(RuntimeError,'fixture pool route fault'):
                    guarded()
                self.assertTrue((session/'STOP').exists())

    def test_resident_product_route_does_not_probe_fault_files(self):
        tree=ast.parse((HERE/'lane.py').read_text(encoding='utf-8-sig'))
        assignment=next(node for node in ast.walk(tree)
            if isinstance(node,ast.Assign) and any(isinstance(t,ast.Name) and t.id=='fault_marker' for t in node.targets))
        function=next(node for node in ast.walk(tree)
            if isinstance(node,ast.FunctionDef) and node.name=='guarded_route')
        OUT.mkdir(parents=True,exist_ok=True)
        for lane in ('local','cluster'):
            with self.subTest(lane=lane), tempfile.TemporaryDirectory(dir=OUT) as temporary:
                session=Path(temporary)
                (session/('FAIL_'+lane.upper())).touch()
                route=mock.Mock(return_value=[])
                namespace=dict(session=session,args=SimpleNamespace(lane=lane),original_route=route,
                    config=dict(service_mode=True,fixture=False))
                exec(compile(ast.fix_missing_locations(ast.Module(body=[assignment,function],type_ignores=[])),
                    str(HERE/'lane.py'),'exec'),namespace)
                with mock.patch.object(Path,'exists',side_effect=AssertionError('product fault-file probe')):
                    self.assertEqual(namespace['guarded_route'](),[])
                    route.side_effect=RuntimeError('real physical worker failure')
                    with self.assertRaisesRegex(RuntimeError,'real physical worker failure'):
                        namespace['guarded_route']()
                self.assertTrue((session/'STOP').exists())


class SharedWorkerTests(unittest.TestCase):
    def setUp(self):
        OUT.mkdir(parents=True,exist_ok=True)
        self.temporary=tempfile.TemporaryDirectory(dir=OUT)
        self.folder=Path(self.temporary.name)
        self.clock=pool_module.LOCAL.Clock()

    def tearDown(self):
        self.temporary.cleanup()

    def maps(self,lane,count):
        maps={}
        for generation in range(1,count+1):
            graph=self.folder/f'{lane}-{generation}.bin'
            (local_graph if lane=='local' else cluster_graph)(graph,generation)
            maps[(generation,generation*11)]=dict(generation=generation,graph=graph,graph_file=graph)
        return maps

    def exercise(self,lane,count):
        maps=self.maps(lane,count)
        exe=LOCAL_EXE if lane=='local' else CLUSTER_EXE
        cls=pool_module.LOCAL.Service if lane=='local' else pool_module.CLUSTER.Service
        pool=pool_module.SharedPool(lane,exe,maps,self.clock,self.folder)
        expected={}
        try:
            idle_tracker=SimpleNamespace(active={})
            idle_state=dict(next_seq=1,counter_extended=0)
            self.assertFalse(has_work(idle_tracker,pool.endpoints,state=idle_state))
            endpoint=next(iter(pool.endpoints.values()))
            endpoint.outputs.put(dict(result='fixture routed reply'))
            self.assertTrue(has_work(idle_tracker,pool.endpoints,state=idle_state))
            endpoint.outputs.get_nowait()
            # Original single-graph wire mode is the frozen comparator. Differing
            # graph geometry/material/costs expose accidental cross-graph reuse.
            for key,mapping in maps.items():
                service=cls(exe,mapping['graph'],1,mapping['generation'],self.clock)
                jobs=[job(lane,mapping['generation']*10+i) for i in range(1,4)]
                try:
                    self.assertTrue(service.submit(mapping['generation'],jobs))
                    service.finish()
                    answers=service.drain()[0]['result']['results']
                    expected[key]=[stable(answer) for answer in answers]
                finally:
                    if not service.closed:service.abort()
            for repeat in range(2):
                for key,mapping in maps.items():
                    for index in range(1,4):
                        batch=repeat*1000+mapping['generation']*10+index
                        self.assertTrue(pool.endpoints[key].submit(batch,[job(lane,mapping['generation']*10+index)]))
            self.assertEqual(len(pool_module.physical_services(pool.endpoints)),2)
            self.assertEqual(sum(worker.ready_value['actual_threads'] for worker in pool.workers),2)
            tracker=SimpleNamespace(total_requests=0,requests={},counts=Counter(),counters=Counter(),
                timing=runtime_telemetry.TimingSamples(),pending_summary=lambda:dict(
                    held_ready=0,held_skip=0,fault_counts={},actual_held_requests=0,active_held=0))
            if lane=='local':
                publisher=SimpleNamespace(counters=Counter(),rejections=Counter(),slots={},connection=None)
                sample=runtime_telemetry.local_sample(tracker,publisher,object(),pool.endpoints,{})
            else:
                sample=runtime_telemetry.ClusterCounters().sample(tracker,object(),None,pool.endpoints,{}, {})
            self.assertEqual(sample['workers']['configuredThreads'],2)
            self.assertEqual(len(sample['workers']['processes']),2)
            self.assertEqual(len({worker['pid'] for worker in sample['workers']['processes']}),2)
            pool.finish()
            for key,endpoint in pool.endpoints.items():
                answers=[stable(answer) for envelope in endpoint.drain() for answer in envelope['result']['results']]
                expected_by_id={answer['request_id']:answer for answer in expected[key]}
                self.assertEqual(len(answers),6)
                for answer in answers:self.assertEqual(answer,expected_by_id[answer['request_id']])
                endpoint.finish()  # Same physical processes must never receive another QUIT.
            self.assertTrue(all(worker.sent>0 for worker in pool.workers))
            for worker in pool.workers:
                self.assertEqual(worker.process.returncode,0)
                self.assertTrue(worker.acknowledged)
                self.assertEqual(worker.sent,worker.completed)
                self.assertEqual(worker.metrics()['executionObservation']['status'],'available')
            self.assertFalse(pool.inflight)
        finally:
            if not pool.closed:pool.finish()

    def test_local_four_graphs_share_two_slots_and_match_single_graph_bytes(self):
        self.exercise('local',4)

    def test_cluster_eight_graphs_share_two_slots_and_match_single_graph_results(self):
        self.exercise('cluster',8)

    def test_one_graph_still_has_two_independent_compute_slots(self):
        self.exercise('local',1)

    def test_batched_drain_after_finish_preserves_every_context_tail(self):
        maps=self.maps('local',4)
        pool=pool_module.SharedPool('local',LOCAL_EXE,maps,self.clock,self.folder)
        expected={}
        try:
            for key,mapping in maps.items():
                for index in (1,2):
                    batch=mapping['generation']*10+index
                    self.assertTrue(pool.endpoints[key].submit(batch,[job('local',batch)]))
                    expected[batch]=key
            pool.finish()
            replies=list(pool_module.drain_services(pool.endpoints))
            self.assertEqual(len(replies),len(expected))
            for key,envelope in replies:
                batch=envelope['result']['batch_id']
                self.assertEqual(key,expected.pop(batch))
                self.assertEqual(envelope['result']['graph_generation'],maps[key]['generation'])
            self.assertFalse(expected or pool.inflight)
            self.assertEqual(list(pool_module.drain_services(pool.endpoints)),[])
            self.assertTrue(all(worker.acknowledged and worker.process.returncode==0 for worker in pool.workers))
        finally:
            if not pool.closed:pool.finish()

    def test_utf8_graph_paths_with_chinese_and_spaces(self):
        self.folder=self.folder/'中文 图目录 with spaces'
        self.folder.mkdir()
        self.exercise('local',4)
        self.exercise('cluster',8)

    def test_duplicate_batch_across_graphs_is_rejected(self):
        maps=self.maps('local',2)
        pool=pool_module.SharedPool('local',LOCAL_EXE,maps,self.clock,self.folder)
        endpoints=list(pool.endpoints.values())
        try:
            self.assertTrue(endpoints[0].submit(1,[job('local',1)]))
            with self.assertRaisesRegex(ValueError,'duplicate in-flight lane batch'):
                endpoints[1].submit(1,[job('local',2)])
        finally:pool.finish()

    def test_split_finish_restores_original_order_and_generation(self):
        pool = pool_module.SharedPool('local', LOCAL_EXE, self.maps('local', 2), self.clock, self.folder)
        a, b = pool.endpoints.values()
        try:
            jobs = [distant(1), job('local', 2), distant(3)]
            self.assertTrue(a.submit(7, jobs, allow_split=True))
            self.assertIn(7, pool.split)
            with self.assertRaisesRegex(ValueError, 'duplicate in-flight'):
                b.submit(7, jobs)
            self.assertTrue(b.submit(8, jobs, allow_split=True))
            self.assertNotIn(8, pool.split)
            pool.finish()
            for endpoint in (a, b):
                reply, = endpoint.drain_ready()
                result = reply['result']
                self.assertEqual(result['graph_generation'], endpoint.graph_generation)
                self.assertEqual([row['request_id'] for row in result['results']], [1, 2, 3])
                self.assertEqual((endpoint.sent, endpoint.completed), (1, 1))
            self.assertFalse(pool.split or pool.inflight)
            self.assertTrue(all(w.acknowledged and w.sent == w.completed for w in pool.workers))
        finally:
            if not pool.closed:
                pool.finish()

    def test_failed_worker_finishes_remaining_worker(self):
        pool=pool_module.SharedPool('local',LOCAL_EXE,self.maps('local',2),self.clock,self.folder)
        pool.workers[0].process.terminate()
        pool.workers[0].process.wait(timeout=3)
        with self.assertRaises(RuntimeError):pool.finish()
        self.assertTrue(all(worker.process.poll() is not None for worker in pool.workers))

    def test_registry_rejects_duplicate_graph_generation(self):
        with self.assertRaisesRegex(ValueError,'registry count/identity'):
            pool_module.write_registry(self.folder/'bad.bin',[(1,'one'),(1,'two')])

    def test_stop_before_second_worker_cleans_first_worker(self):
        started=[]
        factory=pool_module.ManagedPhysicalService
        calls=0
        def before_worker():
            nonlocal calls
            calls+=1
            if calls==2:raise RuntimeError('fixture STOP during worker startup')
        def capture(*args,**kwargs):
            service=factory(*args,**kwargs)
            started.append(service)
            return service
        with mock.patch.object(pool_module,'ManagedPhysicalService',side_effect=capture):
            with self.assertRaisesRegex(RuntimeError,'fixture STOP'):
                pool_module.SharedPool('local',LOCAL_EXE,self.maps('local',2),self.clock,self.folder,before_worker)
        self.assertEqual(len(started),1)
        self.assertIsNotNone(started[0].process.poll())
        self.assertTrue(started[0].lifetime_receipt['pipes_closed'])
        self.assertFalse(started[0].lifetime_receipt['live_threads'])


if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('--local-exe',type=Path,default=LOCAL_EXE)
    parser.add_argument('--cluster-exe',type=Path,default=CLUSTER_EXE)
    parser.add_argument('--out',type=Path,default=OUT)
    args,remaining=parser.parse_known_args()
    LOCAL_EXE,CLUSTER_EXE,OUT=args.local_exe,args.cluster_exe,args.out
    unittest.main(argv=[__file__,*remaining],verbosity=2)
