"""Actual tracker/owned-byte decisions with private synthetic inputs only."""
import copy
import importlib.util
import json
from pathlib import Path
import struct
import time
import unittest

HERE=Path(__file__).resolve().parent
def load(name,path):
    spec=importlib.util.spec_from_file_location(name,path)
    module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module);return module
controller=load('_pending_host_test_controller',HERE/'controller.py')
qualification=load('_pending_host_test_qualification',HERE/'qualification.py')
state=controller.hold_state
BASE=0x30000000
RESOURCE,MANAGER,TREE,COST=0x20000000,0x20000100,0x20000200,0x20000300
START,GOAL,POLYGONS,NEIGHBORS=0x20000800,0x20000900,0x20001000,0x20002000
MODULE=0x10000000

def event(kind,sequence,resource=RESOURCE):
    e=dict(kind=kind,sequence=sequence,sequence_extended=sequence,tid=7,aux=0,tsc=sequence)
    e.update({f'w{i}':0 for i in range(16)});e['w0']=resource
    return e

def events(sequence=1,resource=RESOURCE):
    first=event(1,sequence,resource)
    first.update(w1=13,w2=MANAGER,w3=TREE,w4=0,w5=2,w9=0x41200000,w12=COST)
    ready=event(2,sequence+2,resource)
    ready.update(w1=TREE,w2=3,w3=POLYGONS,w4=NEIGHBORS,w5=0,w6=2,
        w7=0x101,w8=0,w9=0x101,w10=2,w11=0x3F800000,w12=0x3F800000,w13=COST)
    return first,ready

def mapping():
    return {(TREE,COST):dict(generation=1,entry=dict(tree=TREE,cost_object=COST,
        counts=dict(polygons=3),polygon_array=POLYGONS,neighbor_array=NEIGHBORS),
        rows=[(1,1,0,i) for i in range(3)],cost_bits=[0xBF800000,0x3F800000])}

class OwnedReader:
    def __init__(self,sequence=3,held=True):
        self.header=bytearray(0xD0);self.body=bytearray(3072);self.calls=[]
        self.fail_header=False;self.fail_body=False;self.short_body=False
        state.configure_hold(self.header,[(TREE,COST,3,POLYGONS,NEIGHBORS)])
        self.header_word(state.READY_COUNT,1);self.header_word(state.SKIP_COUNT,8)
        self.set_row(sequence=sequence,held=held)
    def header_word(self,offset,value):struct.pack_into('<I',self.header,offset,value)
    def set_row(self,sequence=3,held=True,gen=None,registration=None,index=0):
        generation=dict(resource=RESOURCE,tid=7,ready_sequence=sequence,owner=13,
            start_pointer=START,goal_pointer=GOAL,manager=MANAGER,eligible=1)
        if gen:generation.update(gen)
        h=dict(ready_sequence=sequence if held else 0,tid=7,resource=RESOURCE,manager=MANAGER)
        if registration:h.update(registration)
        struct.pack_into('<8I',self.body,index*32,*[generation[k] for k in state.GEN_FIELDS])
        struct.pack_into('<4I',self.body,2048+index*16,*[h[k] for k in state.HELD_FIELDS])
    def read(self,address,size):
        self.calls.append((address,size))
        if (address,size)==(BASE+0x4C,0xD0-0x4C):
            if self.fail_header:raise OSError('fixture owned header unavailable')
            return bytes(self.header[0x4C:0xD0])
        if (address,size)==(BASE+0xB000,3072):
            if self.fail_body:raise OSError('fixture owned registration unavailable')
            return bytes(self.body[:-1] if self.short_body else self.body)
        raise AssertionError('unexpected engine/object read '+str((address,size)))

class PolicyTests(unittest.TestCase):
    def tracker(self,reader=None,maps=None):
        reader=reader if reader is not None else OwnedReader()
        t=controller.Tracker(mapping() if maps is None else maps,MODULE,reader).bind(dict(allocation_base=BASE))
        sent=[]
        def submit(key,batch,jobs):sent.append((key,batch,copy.deepcopy(jobs)));return True
        return t,reader,sent,submit
    @staticmethod
    def now():return dict(tsc=100,aux=0,host_ns=100)
    def test_held_is_metadata_and_original_job_unchanged(self):
        t,reader,sent,submit=self.tracker();t.process(events(),submit,self.now)
        plain=controller._base.Tracker(mapping(),MODULE,None);old=[]
        plain.process(events(),lambda key,batch,jobs:old.append((key,batch,copy.deepcopy(jobs))) or True,self.now)
        self.assertEqual(sent,old);self.assertEqual(t.counters,plain.counters)
        self.assertTrue(t.requests[1]['async_held']);self.assertNotIn('async_held',sent[0][2][0])
        self.assertEqual(reader.calls,[(BASE+0x4C,132),(BASE+0xB000,3072)])
        self.assertIsNone(t.pending_failure());self.assertEqual(len(reader.calls),2)
        summary=t.pending_summary();self.assertEqual((summary['held_ready'],summary['held_skip'],summary['actual_held_requests']),(1,8,1))
    def test_one_owned_snapshot_per_ready_batch(self):
        t,reader,sent,submit=self.tracker();a,b=events();t.process([a,b,dict(b)],submit,self.now)
        self.assertEqual(reader.calls.count((BASE+0xB000,3072)),1)
        self.assertEqual(t.pending_summary()['counters']['snapshot_batches'],1)
    def test_no_ready_reads_header_only_and_catches_native_fault(self):
        t,reader,sent,submit=self.tracker();t.process([events()[0]],submit,self.now)
        self.assertFalse(reader.calls);self.assertIsNone(t.pending_failure());self.assertEqual(len(reader.calls),1)
        reader.header_word(state.FAULT,1);reader.header_word(state.FAULT_RESOURCE,RESOURCE);reader.header_word(state.FAULT_REASON,4)
        result=t.pending_failure();self.assertEqual((result['reason'],result['resource'],result['native_reason']),('native_pending_fault',RESOURCE,4))
        self.assertFalse(any(n==3072 for _,n in reader.calls));t.stop_pending();self.assertEqual(t.pending_failure(),result)
    def test_unselected_old_native_scope_unchanged(self):
        t,reader,sent,submit=self.tracker(OwnedReader(held=False));t.process(events(),submit,self.now)
        self.assertFalse(t.requests[1]['async_held']);self.assertEqual(len(sent),1);self.assertIsNone(t.pending_failure())
    def test_generation_mismatch_never_claims_held(self):
        for field,value in [('tid',8),('ready_sequence',5),('resource',RESOURCE+4),('manager',MANAGER+4),('owner',14)]:
            with self.subTest(field=field):
                reader=OwnedReader();reader.set_row(gen={field:value});t,reader,sent,submit=self.tracker(reader)
                t.process(events(),submit,self.now);self.assertFalse(t.requests[1]['async_held']);self.assertIsNone(t.pending_failure())
    def test_held_registration_mismatch_is_explicit_not_dispatch(self):
        for field,value in [('tid',8),('ready_sequence',5),('resource',RESOURCE+4),('manager',MANAGER+4)]:
            with self.subTest(field=field):
                reader=OwnedReader();reader.set_row(registration={field:value});t,reader,sent,submit=self.tracker(reader)
                t.process(events(),submit,self.now);self.assertFalse(sent);self.assertFalse(t.requests[1]['async_held'])
                self.assertEqual(t.pending_failure()['reason'],'pending_registration_invalid')
    def test_duplicate_or_ineligible_registration_is_not_admitted(self):
        for mode in ('duplicate','ineligible'):
            reader=OwnedReader()
            if mode=='duplicate':reader.set_row(index=1)
            else:reader.set_row(gen=dict(eligible=0))
            t,reader,sent,submit=self.tracker(reader);t.process(events(),submit,self.now)
            self.assertFalse(sent);self.assertEqual(t.pending_failure()['reason'],'pending_registration_invalid')
    def test_snapshot_failures_are_visible(self):
        for mode in ('fail_body','short_body'):
            reader=OwnedReader();setattr(reader,mode,True);t,reader,sent,submit=self.tracker(reader)
            t.process(events(),submit,self.now);self.assertFalse(sent)
            self.assertEqual(t.pending_failure()['reason'],'pending_snapshot_unavailable')
    def test_header_failures_are_visible(self):
        t,reader,sent,submit=self.tracker();reader.fail_header=True
        self.assertEqual(t.pending_failure()['reason'],'pending_header_unavailable')
        t,reader,sent,submit=self.tracker();reader.header_word(state.PROTOCOL,99)
        self.assertEqual(t.pending_failure()['reason'],'pending_header_unavailable')
    def test_cancel_and_retire_in_batch_do_not_report_queue_failure(self):
        for kind in (6,7):
            t,reader,sent,submit=self.tracker();tail=event(kind,5);tail['w11']=MODULE+0xB2F02
            t.process([*events(),tail],lambda *args:False,self.now)
            self.assertFalse(sent);self.assertIsNone(t.pending_failure())
            self.assertEqual(t.counters['retired_before_enqueue'],1)
    def test_generation_reuse_drops_old_failure_without_false_stop(self):
        t,reader,sent,submit=self.tracker();t.process(events(),submit,self.now);t.reject_pending(1,'test','old failure')
        reader.set_row(sequence=7);t.process(events(sequence=5),submit,self.now)
        self.assertTrue(t.requests[5]['async_held']);self.assertIs(t.active[RESOURCE],t.requests[5])
        self.assertIsNone(t.pending_failure());self.assertEqual([x[2][0]['request_id'] for x in sent],[1,5])
    def test_incompatible_held_request_reports_real_reason(self):
        t,reader,sent,submit=self.tracker();a,b=events();b['w2']=4;t.process([a,b],submit,self.now)
        self.assertFalse(sent);result=t.pending_failure()
        self.assertEqual((result['reason'],result['detail']),('held_not_dispatched','map_descriptor_changed'))
    def test_queue_full_is_fatal_only_for_active_held(self):
        for held in (False,True):
            t,reader,sent,submit=self.tracker(OwnedReader(held=held));t.process(events(),lambda *args:False,self.now)
            result=t.pending_failure()
            if held:self.assertEqual((result['reason'],result['detail']),('held_not_dispatched','queue_full'))
            else:self.assertIsNone(result)
    def test_host_rejection_canceled_before_poll_is_not_false_failure(self):
        t,reader,sent,submit=self.tracker();t.process(events(),submit,self.now);t.reject_pending(1,'worker_plan','shape unsupported')
        c=event(6,5);c['w11']=MODULE+0xB2F02;t.process([c],submit,self.now);self.assertIsNone(t.pending_failure())
        t,reader,sent,submit=self.tracker();t.process(events(),submit,self.now);t.reject_pending(1,'worker_plan','shape unsupported')
        self.assertEqual(t.pending_failure()['reason'],'held_host_rejected')
    def test_worker_receive_keeps_full_original_echo_validation(self):
        t,reader,sent,submit=self.tracker();t.process(events(),submit,self.now);key,batch,jobs=sent[0]
        answer=dict(jobs[0],status='found',polygon_path=[0,1,2]);bad=dict(answer,generation=5)
        def envelope(a):return dict(result=dict(batch_id=batch,graph_generation=1,results=[a]),received=self.now())
        with self.assertRaisesRegex(ValueError,'generation echo mismatch'):t.receive(key,envelope(bad))
        self.assertNotIn('reply',t.requests[1]);t.receive(key,envelope(answer))
        self.assertEqual(t.requests[1]['reply'],answer);self.assertEqual(t.counters['replies'],1)
    def test_stop_tail_closes_admission_without_freed_view_reads(self):
        t,reader,sent,submit=self.tracker();t.stop_pending();reader.fail_header=reader.fail_body=True
        t.process(events(),submit,self.now);self.assertFalse(sent);self.assertFalse(reader.calls)
        self.assertIsNone(t.pending_failure(stopping=True));self.assertEqual(t.pending_summary()['counters']['stopping_ready'],1)
    def test_saved_final_header_records_exact_counters_no_live_read(self):
        t,reader,sent,submit=self.tracker();t.process(events(),submit,self.now);t.stop_pending()
        calls=list(reader.calls);reader.header_word(state.SKIP_COUNT,99);reader.header_word(state.READY_COUNT,2);reader.header_word(0x4C,1)
        summary=t.observe_final_header(bytes(reader.header));self.assertEqual(reader.calls,calls)
        self.assertEqual((summary['held_skip'],summary['held_ready'],summary['actual_held_requests']),(99,2,1));self.assertTrue(summary['final_header_observed'])
        reader.header_word(state.FAULT,1);reader.header_word(state.FAULT_REASON,3)
        t.observe_final_header(bytes(reader.header));self.assertEqual(t.pending_failure(stopping=True)['native_reason'],3)
    def test_bind_and_final_header_bounds(self):
        for base in (True,0,0x10001,0xFFFFFFFF):
            with self.assertRaises(ValueError):controller.Tracker(mapping(),MODULE,OwnedReader()).bind(base)
        t,reader,sent,submit=self.tracker()
        with self.assertRaises(ValueError):t.bind(BASE+0x10000)
        with self.assertRaises(ValueError):t.observe_final_header(bytes(0xCF))
        with self.assertRaises(ValueError):controller.Tracker(mapping(),MODULE,None).bind(BASE)
        with self.assertRaises(ValueError):controller.Tracker(mapping(),MODULE,reader).process([],submit,self.now)

if __name__=='__main__':
    start=time.perf_counter();suite=unittest.defaultTestLoader.loadTestsFromTestCase(PolicyTests)
    result=unittest.TextTestRunner(verbosity=2).run(suite)
    out=HERE/'fixture-results'/str(time.time_ns());out.mkdir(parents=True)
    record=dict(passed=result.wasSuccessful(),testsRun=result.testsRun,failures=len(result.failures),errors=len(result.errors),
        elapsedSeconds=time.perf_counter()-start,identity=qualification.identity(),
        scope='Synthetic private bytes read through actual owned decoder and material tracker; no game/worker/native execution.')
    (out/'RESULT.json').write_text(json.dumps(record,indent=2),encoding='utf-8')
    print(json.dumps(dict(passed=record['passed'],testsRun=record['testsRun'],receipt=str(out/'RESULT.json'))))
    raise SystemExit(0 if record['passed'] else 1)
