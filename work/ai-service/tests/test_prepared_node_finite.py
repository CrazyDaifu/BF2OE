"""UInt32 node finiteness against Python's float32 oracle; no game access."""
import importlib.util
import math
from pathlib import Path
import random
import struct
import unittest

SOURCE=Path(__file__).resolve().parents[1]/'source/candidates/ai-worker-prepared-20261024/plan.py'
spec=importlib.util.spec_from_file_location('prepared_node_finite',SOURCE)
plan=importlib.util.module_from_spec(spec);spec.loader.exec_module(plan)


def finite(bits):
    return math.isfinite(struct.unpack('<f',struct.pack('<I',bits))[0])


def node_answer(bits=0,field=5):
    first=(0,0,0,0,10,0,0,0,0,0,0)
    second=[0,0,0x10000,0x10000,11,0,0,1,0,0,0]
    second[field]=bits
    return dict(prepared_status='ready',prepared_base=0x10000,prepared_node_count=2,
                prepared_node_bytes_hex=struct.pack('<22I',*first,*second).hex())


class PreparedFiniteTests(unittest.TestCase):
    def check_word(self,bits,field):
        answer=node_answer(bits,field)
        if not finite(bits):
            with self.assertRaisesRegex(ValueError,'worker prepared node nonfinite'):
                plan._prepared_nodes(answer,dict(xyz_bits=[0]*6),[10,11],0x60000000)
        else:
            nodes,raw=plan._prepared_nodes(answer,dict(xyz_bits=[0]*6),[10,11],0x60000000)
            words=struct.unpack('<22I',raw)
            self.assertEqual(words[11+field],bits)
            self.assertEqual(words[13:15],(0x60000000,0x60000000))
            self.assertEqual(nodes[1]['parent'],0x60000000)

    def test_exponent_sign_and_mantissa_boundaries_in_all_five_fields(self):
        # Includes signed zero, min/max subnormal, normal bounds, infinities,
        # signaling NaN and quiet NaN in each field g/f/x/y/z.
        for sign in (0,1):
            for exponent in range(256):
                for mantissa in (0,1,0x3fffff,0x400000,0x7ffffe,0x7fffff):
                    bits=(sign<<31)|(exponent<<23)|mantissa
                    for field in (5,6,8,9,10):self.check_word(bits,field)

    def test_deterministic_random_uint32_fields(self):
        rng=random.Random(49725)
        for index in range(100000):self.check_word(rng.getrandbits(32),(5,6,8,9,10)[index%5])

    def test_structural_rejection_and_start_identity_still_apply(self):
        for word,value,message in ((0,1,'structure'),(2,4,'structure'),(4,99,'structure'),(7,5,'structure'),(5,1,'start node'),(8,1,'start node')):
            answer=node_answer();words=list(struct.unpack('<22I',bytes.fromhex(answer['prepared_node_bytes_hex'])))
            words[word]=value;answer['prepared_node_bytes_hex']=struct.pack('<22I',*words).hex()
            with self.subTest(word=word),self.assertRaisesRegex(ValueError,message):
                plan._prepared_nodes(answer,dict(xyz_bits=[0]*6),[10,11],0x60000000)


if __name__=='__main__':unittest.main()
