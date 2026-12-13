"""Deterministic controller ownership and timing contracts; no process access."""
import copy,json,time,unittest
from pathlib import Path
from controller import Tracker
HERE=Path(__file__).resolve().parent
KEY=(0x30000,0x40000);RESOURCE=0x10000;MANAGER=0x20000;BASE=0x10000000

def maps():
 return {KEY:dict(entry=dict(counts=dict(polygons=2),polygon_array=0x50000,neighbor_array=0x60000),rows=[(3,0,4,0),(2,1,5,3)],cost_bits=[0x3f800000,0x40000000],generation='fixture-owned-v1')}
def event(kind,seq,**overrides):
 w=[0]*16;w[0]=RESOURCE
 if kind==1:
  w[1:]=[0x1234,MANAGER,KEY[0],0,1,0x3f800000,0x40000000,0x40400000,0x40800000,0x40a00000,0x40c00000,KEY[1],0,0,0]
 elif kind==2:
  w[1:]=[KEY[0],2,0x50000,0x60000,0,1,3|(4<<16),0,2|(1<<8)|(5<<16),3,0x3f800000,0x40000000,KEY[1],0x7f,0]
 elif kind in (3,5,6,7):
  w[1:]=[2 if kind==5 else 0 if kind==7 else 1,17,0x1234,0x70000,0,0xffffffff,MANAGER,KEY[0],1,0x1234,BASE+0xb2f02 if kind==6 else 0,0x123456,RESOURCE,0x7f,0]
 e=dict(kind=kind,sequence=seq,sequence_extended=seq,index=(seq-1)//2,tid=42,tsc=2000 if kind==3 else 1000,aux=7)
 e.update((f'w{i}',v) for i,v in enumerate(w));e.update(overrides);return e
class Submit:
 def __init__(self,accepted=True):self.calls=[];self.accepted=accepted
 def __call__(self,key,batch,jobs):self.calls.append((key,batch,copy.deepcopy(jobs)));return self.accepted

def response(t,s,index=0,**answer_changes):
 key,batch,jobs=s.calls[index];answers=copy.deepcopy(jobs)
 for a in answers:a.update(finished_tsc=1200,finished_aux=7,found=True,path=[0,1]);a.update(answer_changes)
 return dict(result=dict(batch_id=batch,graph_generation=t.maps[key]['generation'],results=answers),received=dict(tsc=1500,aux=7))
class Contracts(unittest.TestCase):
 def prepared(self):
  t=Tracker(maps(),BASE);s=Submit();t.process([event(1,1),event(2,3)],s,lambda:dict(tsc=1050,aux=7));return t,s
 def test_real_payload_schema(self):
  # Exact current native-window identity and field packing, not inferred game semantics.
  p=HERE.parent/'ai-native-path-20261023'/'payload.py'
  src=p.read_text(encoding='utf-8-sig')
  self.assertIn("rva=0x47E95",src);self.assertIn("rva=0x47EB2",src)
  self.assertIn("rva=0x47DF3",src);self.assertIn("rva=0x47E24",src)
  self.assertIn("copy('8b41'+('0c' if kind==6 else '14'),11)",src)
 def test_early_dispatch_before_advance_and_consume(self):
  t,s=self.prepared();self.assertEqual(len(s.calls),1);self.assertNotIn('first_advance',t.requests[1])
  self.assertNotIn('consume',t.requests[1]);t.process([event(3,5),event(5,7)],s,lambda:None)
  self.assertEqual(t.requests[1]['first_advance']['sequence'],5);self.assertEqual(t.requests[1]['consume']['sequence'],7);self.assertEqual(len(s.calls),1)
 def test_same_poll_cancel_or_clear_not_dispatched(self):
  for kind in (6,7):
   with self.subTest(kind=kind):
    t=Tracker(maps(),BASE);s=Submit();t.process([event(1,1),event(2,3),event(kind,5)],s,lambda:None)
    self.assertEqual(s.calls,[]);self.assertEqual(t.counters['retired_before_enqueue'],1)
 def test_non_cancel_release_caller_not_marked_cancel(self):
  t,s=self.prepared();t.process([event(6,5,w11=BASE+0x48300)],s,lambda:None)
  self.assertNotIn('canceled',t.requests[1])
 def test_late_reply_is_inactive(self):
  for kind in (6,7):
   with self.subTest(kind=kind):
    t,s=self.prepared();t.process([event(kind,5)],s,lambda:None);t.receive(KEY,response(t,s))
    self.assertFalse(t.requests[1]['active_when_host_processed']);self.assertEqual(t.counters['inactive_when_host_processed'],1)
 def test_resource_reuse_generation_isolated(self):
  t,s=self.prepared();t.process([event(7,5),event(1,7),event(2,9)],s,lambda:dict(tsc=1100,aux=7))
  self.assertIs(t.active[RESOURCE],t.requests[7]);self.assertEqual(s.calls[1][2][0]['generation'],7)
  t.receive(KEY,response(t,s,0));self.assertFalse(t.requests[1]['active_when_host_processed']);self.assertNotIn('reply',t.requests[7])
  t.receive(KEY,response(t,s,1));self.assertTrue(t.requests[7]['active_when_host_processed'])
 def test_same_poll_reuse_without_clear_only_new_generation_enqueued(self):
  t=Tracker(maps(),BASE);s=Submit();t.process([event(1,1),event(2,3),event(1,5),event(2,7)],s,lambda:123)
  self.assertEqual(len(s.calls),1);self.assertEqual([r['request_id'] for r in s.calls[0][2]],[5]);self.assertEqual(t.counters['new_input_before_clear'],1)
  self.assertIs(t.active[RESOURCE],t.requests[5]);self.assertNotIn('batch_id',t.requests[1])
 def test_response_wrong_map_key_raises(self):
  t,s=self.prepared()
  with self.assertRaisesRegex(ValueError,'batch map mismatch'):t.receive((KEY[0]+4,KEY[1]),response(t,s))
 def test_endpoint_row_material_cost_and_map_mismatch(self):
  for changes,reason in ((dict(w7=3|(1<<8)|(4<<16)),'endpoint_row_changed'),(dict(w8=99),'endpoint_row_changed'),(dict(w11=0x3f000000),'endpoint_cost_changed'),(dict(w12=0x3f000000),'endpoint_cost_changed'),(dict(w3=0x99900),'map_descriptor_changed'),(dict(w13=0x99900),'ready_identity_changed')):
   with self.subTest(reason=reason,changes=changes):
    t=Tracker(maps(),BASE);s=Submit();t.process([event(1,1),event(2,3,**changes)],s,lambda:None)
    self.assertEqual(s.calls,[]);self.assertEqual(t.requests[1]['not_dispatched'],reason)
 def test_nonzero_unsupported_config_not_dispatched(self):
  for field in ('w13','w14'):
   with self.subTest(field=field):
    t=Tracker(maps(),BASE);s=Submit();t.process([event(1,1,**{field:1}),event(2,3)],s,lambda:None)
    self.assertEqual(s.calls,[]);self.assertEqual(t.counters['unsupported_config'],1)
 def test_queue_full_one_nonblocking_attempt(self):
  t=Tracker(maps(),BASE);s=Submit(False);t.process([event(1,1),event(2,3)],s,lambda:123)
  self.assertEqual(len(s.calls),1);self.assertEqual(t.batches,{});self.assertEqual(t.requests[1]['not_dispatched'],'queue_full');self.assertEqual(t.counters['queue_full_dropped'],1)
 def test_bad_echo_raises(self):
  for field,value in (('generation',99),('start',1),('goal',0),('xyz_bits',[0]*6),('config2c',1),('config30',1),('flag34',9),('slope_mode',9)):
   with self.subTest(field=field):
    t,s=self.prepared()
    with self.assertRaisesRegex(ValueError,'echo mismatch'):t.receive(KEY,response(t,s,**{field:value}))
 def test_graph_generation_and_batch_identity_errors_raise(self):
  for mutate,message in ((lambda r:r['result'].update(graph_generation='wrong'),'graph mismatch'),(lambda r:r['result'].update(batch_id=999),'unknown response'),(lambda r:r['result']['results'][0].update(request_id=999),'request echo'),(lambda r:r['result'].update(error='fixture-error'),'worker error')):
   with self.subTest(message=message):
    t,s=self.prepared();r=response(t,s);mutate(r)
    with self.assertRaisesRegex(ValueError,message):t.receive(KEY,r)
 def test_same_aux_timing_and_cross_aux_exclusion(self):
  for received_aux,finished_aux,receipt_count,compute_count in ((7,7,1,1),(8,7,0,1),(7,8,1,0),(8,8,0,0)):
   with self.subTest(received_aux=received_aux,finished_aux=finished_aux):
    t,s=self.prepared();t.process([event(3,5)],s,lambda:None);r=response(t,s,finished_aux=finished_aux);r['received']['aux']=received_aux;t.receive(KEY,r)
    summary=t.summary(1_000_000);a=summary['same_aux_received_lead'];b=summary['same_aux_compute_lead']
    self.assertEqual(a['count'],receipt_count);self.assertEqual(b['count'],compute_count)
    if receipt_count:self.assertEqual(a['median_us'],500);self.assertEqual(a['before_first_advance'],1)
    if compute_count:self.assertEqual(b['median_us'],800);self.assertEqual(b['before_first_advance'],1)
 def test_late_same_aux_timing_preserves_negative_lead(self):
  t,s=self.prepared();t.process([event(3,5)],s,lambda:None);r=response(t,s,finished_tsc=2300);r['received']['tsc']=2500;t.receive(KEY,r)
  summary=t.summary(1_000_000);self.assertEqual(summary['same_aux_received_lead']['median_us'],-500);self.assertEqual(summary['same_aux_compute_lead']['median_us'],-300)
  self.assertEqual(summary['same_aux_received_lead']['before_first_advance'],0)
def main():
 out=HERE/'controller-fixture-results'/str(time.time_ns());out.mkdir(parents=True)
 suite=unittest.defaultTestLoader.loadTestsFromTestCase(Contracts);result=unittest.TextTestRunner(verbosity=2).run(suite)
 record=dict(passed=result.wasSuccessful(),tests=result.testsRun,failures=[dict(test=str(t),traceback=s) for t,s in result.failures],errors=[dict(test=str(t),traceback=s) for t,s in result.errors],scope='Offline controller state transitions and mocked queue/worker/clock only; no game or process writes.')
 (out/'RESULT.json').write_text(json.dumps(record,indent=2),encoding='utf-8');print(json.dumps(dict(out=str(out),**record),indent=2))
 if not result.wasSuccessful():raise SystemExit(1)
if __name__=='__main__':main()
