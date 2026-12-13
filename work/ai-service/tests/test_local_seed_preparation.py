"""Owned seed preparation: stable bytes and rejection at the native boundary."""
import copy
from pathlib import Path
import struct
import sys
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parent))
import test_local_compact_plan as fixture


def build(values,compact=True):
    request,answer,geometry=values
    return fixture.plan.build_plan(request,answer,geometry,fixture.NODES,request['map_generation'],compact=compact)


def pack(plan,request):
    reader=fixture.Reader(request)
    return fixture.backend.pack_plan(plan,request,reader,fixture.BASE,0,helper=fixture.plan),reader.trace


class SeedPreparationTests(unittest.TestCase):
    def test_owned_descriptor_seed_is_byte_exact_and_descriptor_change_refreshes(self):
        values=fixture.fixture(12)
        first=build(values)
        original,trace=pack(first,values[0])
        self.assertEqual(trace,[(fixture.BASE+0xB000,2048)])
        self.assertEqual(original,pack(build(values,False),values[0])[0])
        iterable=build(values)
        iterable['owned_cost_descriptor']=dict(iterable['owned_cost_descriptor'])
        iterable['owned_cost_descriptor']['record_pointers']=iter(iterable['owned_cost_descriptor']['record_pointers'])
        self.assertEqual(original,pack(iterable,values[0])[0])
        for _ in range(3):self.assertEqual(original,pack(build(values),values[0])[0])
        # Only owned preparation changes here. A descriptor change must never
        # reuse the prior descriptor seed, even when all raw byte objects stay.
        values[2]['entry']['pointers']['vertices']+=0x10000
        updated=pack(build(values),values[0])[0]
        self.assertNotEqual(original,updated)
        self.assertEqual(updated,pack(build(values,False),values[0])[0])

    def test_native_cost_refusals_remain_value_errors_before_any_read(self):
        values=fixture.fixture(4)
        compact=build(values);rich=build(values,False)
        def header(key,value):return lambda p:p['owned_cost_descriptor'].__setitem__(key,value)
        def pointer(value):return lambda p:p['owned_cost_descriptor']['record_pointers'].__setitem__(0,value)
        cases=[header('object',0x200004),header('begin',0x210001),header('end',0x210004),
            header('capacity',0x210004),header('capacity',0x400000),pointer(0),pointer(0x220001),
            pointer(-4),pointer(0x100000000),pointer(True),
            lambda p:p['owned_cost_descriptor']['record_pointers'].__setitem__(1,0x220000),
            lambda p:p['full_cost_bits'].__setitem__(0,0x7f800000),
            lambda p:p['full_cost_bits'].__setitem__(0,0xff800000),
            lambda p:p['full_cost_bits'].__setitem__(0,0x7fc00001),
            lambda p:p['full_cost_bits'].__setitem__(0,0x7f800001),
            lambda p:p['full_cost_bits'].__setitem__(0,True),
            lambda p:p['owned_cost_descriptor'].__setitem__('schema','unknown'),
            lambda p:p['owned_cost_descriptor'].__setitem__('extra',1),
            lambda p:p['owned_cost_descriptor']['record_pointers'].pop()]
        for index,mutate in enumerate(cases):
            for source in (compact,rich):
                plan=copy.deepcopy(source)
                # Rich freeze returns an immutable pointer tuple; make the
                # deliberately malformed owned input consistently mutable.
                plan['owned_cost_descriptor']['record_pointers']=list(plan['owned_cost_descriptor']['record_pointers'])
                mutate(plan);reader=fixture.Reader(values[0])
                with self.subTest(case=index,compact='_canonical_node_bytes' in plan):
                    with self.assertRaises(ValueError):
                        fixture.backend.pack_plan(plan,values[0],reader,fixture.BASE,0,helper=fixture.plan)
                    self.assertEqual(reader.trace,[])

    def test_invalid_owned_spans_still_refuse_and_word_conflicts_are_not_hidden(self):
        for compact in (True,False):
            values=fixture.fixture(4)
            values[2]['entry']['pointers']['vertices']=0xfffffff8
            with self.subTest(compact=compact),self.assertRaises(ValueError):pack(build(values,compact),values[0])
        values=fixture.fixture(4)
        for compact in (True,False):
            plan=build(values,compact)
            count,seed=fixture.plan.validation_span_seed(plan)
            address,size=struct.unpack_from('<2I',seed)
            value=struct.unpack_from('<I',seed,8)[0]^1
            plan['_validation_span_seed']=(count+1,seed+struct.pack('<3I',address,4,value))
            with self.subTest(compact=compact),self.assertRaisesRegex(ValueError,'conflicting validation words'):
                pack(plan,values[0])


if __name__=='__main__':unittest.main(verbosity=2)
