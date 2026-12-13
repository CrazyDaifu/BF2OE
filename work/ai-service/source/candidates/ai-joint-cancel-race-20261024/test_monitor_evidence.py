import ast,json,tempfile,unittest
from pathlib import Path
from monitor_evidence import Evidence
import retention
class MonitoringTests(unittest.TestCase):
 def test_bounded_samples_and_exit_flush(self):
  with tempfile.TemporaryDirectory() as d:
   e=Evidence(d);packet=bytes(65536);receipt=bytes(1024)
   for i in range(10000):e.record(0,i,i,packet,receipt)
   for i in range(100):e.record(0,i,i,packet,receipt,'bad proof')
   self.assertEqual(len(e.rows),40);self.assertFalse((Path(d)/'MONITOR_SAMPLES').exists())
   e.close();e.close();index=json.loads((Path(d)/'MONITOR_SAMPLES/INDEX.json').read_text())
   self.assertEqual(index['seen'],{'success':10000,'error':100});self.assertEqual(len(index['records']),40)
   self.assertEqual(sum(p.stat().st_size for p in (Path(d)/'MONITOR_SAMPLES').glob('*.bin')),40*(65536+1024))
   self.assertTrue(all(x['proof_scope']=='compact-receipt-only' for x in index['records']))
 def test_cluster_full_packet_compact_receipt(self):
  with tempfile.TemporaryDirectory() as d:
   e=Evidence(d);e.record(0,1,1,bytes(0xCC000),bytes(1024),'bad');e.close()
   self.assertEqual((Path(d)/'MONITOR_SAMPLES/0-packet.bin').stat().st_size,0xCC000)
 def test_summary_uses_counters_after_history_truncation(self):
  tree=ast.parse(Path(__file__).with_name('local_runtime.py').read_text())
  node=next(x for x in tree.body if isinstance(x,ast.FunctionDef) and x.name=='review_adoption')
  ns={'VALIDATION_DEBUG':False,'save':lambda *a:None}
  exec(compile(ast.Module(body=[node],type_ignores=[]),'summary','exec'),ns)
  result=ns['review_adoption'](Path('.'),None,{'proofs':[], 'counters':{'adopted':100000,'terminal_adopted':27,'consume_witnessed':100000,'terminal_consumed':27}},None)
  self.assertEqual(result['adopted'],100000);self.assertEqual(result['terminal_adopted'],27)
  self.assertEqual(result['consume_witnessed'],100027);self.assertFalse(result['full_output_audit'])
 def test_history_bounded_counts_full(self):
  with tempfile.TemporaryDirectory() as d:
   old=retention.BOUNDED_MONITOR;retention.BOUNDED_MONITOR=True
   try:
    h=retention.HistoryStore(d)
    for i in range(10000):h.append('events',{'i':i})
    h.close();self.assertEqual(h.counts['events'],10000)
    self.assertEqual(len(h.paths['events'].read_text().splitlines()),retention.MONITOR_ROWS)
   finally:retention.BOUNDED_MONITOR=old
if __name__=='__main__':unittest.main()
