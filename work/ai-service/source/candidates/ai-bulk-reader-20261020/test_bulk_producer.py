import sys
import struct
import unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'ai-minimal-producer-20261020'))
import minimal_producer as old
import test_minimal_producer as fixture_source
import bulk_producer as bulk

class DenseReader:
    def __init__(self, memory):
        self.memory = dict(memory)
        self.calls = []
        self.mutation = None
        self.observations = 0
        self.fail_span = None
    def put(self, address, fmt, *values):
        for i,b in enumerate(struct.pack(fmt,*values)):
            self.memory[address+i] = b
    def read(self, address, size):
        self.calls.append((address,size))
        if self.mutation:
            target, fn = self.mutation
            if address <= target < address+size:
                self.observations += 1
                if self.observations == 2:
                    fn(self)
        if self.fail_span and self.fail_span == (address,size):
            return None
        try:
            return bytes(self.memory[address+i] for i in range(size))
        except KeyError:
            return None

class BulkTests(unittest.TestCase):
    def setUp(self):
        self.f = fixture_source.ProducerTests(); self.f.setUp()
        # Opaque bytes solely make fixture spans readable; they have no fields.
        for address,size in ((self.f.player,0xDC),(self.f.owner,0xC4)):
            for offset in range(size):
                self.f.r.memory.setdefault(address+offset, 0xA5)
    def run_frame(self, implementation, reader=None):
        r = reader or DenseReader(self.f.r.memory)
        ticks = iter((100,200))
        result=implementation.read_raw_frame(r,self.f.layout,epoch=1,sequence=1,
                    identity={'fixture':'not-a-supported-profile'},profile_gates_passed=True,
                    clock=lambda:next(ticks))
        return result,r
    def test_exact_static_output_and_calls(self):
        a,ra=self.run_frame(old); b,rb=self.run_frame(bulk)
        metrics=b.pop('bulk_read_metrics')
        self.assertEqual(a,b)
        self.assertEqual(metrics['calls'],len(rb.calls))
        self.assertEqual(metrics['bulk_successes'],4)
        self.assertEqual(metrics['fallback_groups'],0)
        self.assertEqual(len(ra.calls)-len(rb.calls),8)
        self.assertLessEqual(len(rb.calls),len(ra.calls)*0.8)
        self.assertEqual(metrics['requested_bytes'],sum(n for _,n in rb.calls))
    def test_all_dynamic_gate_mutations(self):
        f=self.f; l=f.layout
        cases=[(f.manager,'<I',(0,)),(l.aidll_base+l.manager_global_rva,'<I',(0,)),
            (f.manager+0x24,'<II',(f.slots,f.slots+8)),
            (f.slots,'<I',(0,)), (f.holder,'<I',(0,)),
            (f.bot,'<I',(0,)),(f.bot+0xB0,'<I',(0,)),
            (f.adapter+4,'<I',(0,)),(f.player,'<I',(0,)),
            (f.player+0xB8,'<I',(8,)),(f.player+0xD8,'<I',(2,)),
            (f.player+0x80,'<I',(0,)),(f.controlled+4,'<I',(0,)),
            (f.owner,'<I',(0,)),(f.owner+4,'<I',(0x20,)),
            (f.vptr+0x68,'<I',(0,)),(f.owner+0xB8,'<fff',(11,20,30))]
        for target,fmt,values in cases:
            with self.subTest(target=hex(target)):
                outcomes=[]
                for impl in (old,bulk):
                    r=DenseReader(f.r.memory)
                    r.mutation=(target,lambda rr,t=target,ff=fmt,v=values:rr.put(t,ff,*v))
                    try:
                        out,_=self.run_frame(impl,r)
                        out.pop('bulk_read_metrics',None)
                        self.assertFalse(out['entities'])
                        outcomes.append(out)
                    except ValueError as e:
                        outcomes.append(str(e))
                self.assertEqual(outcomes[0],outcomes[1])
    def test_static_invalid_values(self):
        f=self.f
        for address,fmt,values in [(f.owner+4,'<I',(0x20,)),
            (f.owner+4,'<I',(0x80000,)),(f.vptr+0x68,'<I',(0,)),
            (f.owner+0xB8,'<fff',(float('nan'),20,30)),
            (f.player,'<I',(0,)),(f.bot,'<I',(0,))]:
            with self.subTest(address=hex(address),values=values):
                results=[]
                for impl in (old,bulk):
                    r=DenseReader(f.r.memory);r.put(address,fmt,*values)
                    out,_=self.run_frame(impl,r);out.pop('bulk_read_metrics',None)
                    self.assertFalse(out['entities']);results.append(out)
                self.assertEqual(*results)
    def test_opaque_gap_failure_only_narrow_fallback(self):
        for address,size in ((self.f.player,0xDC),(self.f.owner,0xC4)):
            with self.subTest(address=hex(address)):
                r=DenseReader(self.f.r.memory);r.fail_span=(address,size)
                actual,_=self.run_frame(bulk,r)
                metrics=actual.pop('bulk_read_metrics');expected,_=self.run_frame(old)
                self.assertEqual(expected,actual)
                self.assertEqual(metrics['fallback_groups'],2)
    def test_narrow_field_unreadable_still_rejects(self):
        r=DenseReader(self.f.r.memory)
        del r.memory[self.f.player+0xD8]
        out,_=self.run_frame(bulk,r)
        self.assertEqual(out['entities'],[])
        self.assertEqual(out['producer_rejected'],{'unreadable field':1})
    def test_no_bot_plan_reads(self):
        _,r=self.run_frame(bulk)
        for offset in (0x78,0x80,0xA0,0x1A8):
            self.assertFalse(any(a<=self.f.bot+offset<a+n for a,n in r.calls))
    def test_upper_layer_gate_retained(self):
        r=DenseReader(self.f.r.memory)
        with self.assertRaisesRegex(ValueError,'upper-layer'):
            bulk.read_raw_frame(r,self.f.layout,epoch=1,sequence=1,identity=None)
        self.assertEqual(r.calls,[])
    def test_no_cross_frame_cache(self):
        r=DenseReader(self.f.r.memory)
        a,_=self.run_frame(bulk,r)
        r.put(self.f.owner+0xB8,'<fff',15,20,30)
        b,_=self.run_frame(bulk,r)
        self.assertEqual(a['entities'][0]['position_xyz'],[10,20,30])
        self.assertEqual(b['entities'][0]['position_xyz'],[15,20,30])

if __name__=='__main__': unittest.main()
