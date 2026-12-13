"""Check that partial native writes and raw FP state survive the wire producer."""
import json
from pathlib import Path
import struct
import tempfile
import unittest
import observe
import payload


def event(index, kind, words, eax=0):
    row=[0]*32
    row[:8]=[index*2+1,kind,1000+index,0,17,0x10000,eax,payload.SITES[kind]['rva']]
    row[16:24]=[index*2+2,*row[1:6],0,row[7]]
    words=list(words)+[0]*(16-len(words));row[8:16]=words[:8];row[24:32]=words[8:]
    return struct.pack('<32I',*row)


class Tests(unittest.TestCase):
    def analyze(self,events):
        self.temp=tempfile.TemporaryDirectory();self.addCleanup(self.temp.cleanup)
        self.folder=Path(self.temp.name)
        header=bytearray(256);struct.pack_into('<I',header,32,9)
        (self.folder/'header.bin').write_bytes(header)
        (self.folder/'events.bin').write_bytes(b''.join(events))
        return observe.analyze(self.folder)

    def test_partial_write_keeps_initial_nan_bits(self):
        start=[0]*16;start[7:10]=[0x7fc12345,0xff800000,0x27f]
        end=[0x7fc12345,0xc0800000,0,0x27f]
        r=self.analyze([event(0,1,start),event(1,2,end,eax=0x12345600)])
        self.assertEqual(r['paired_calls'],1)
        self.assertEqual(r['native_al'],{0:1})
        self.assertEqual(r['fcw_changed_pairs'],0)
        case=json.loads((self.folder/'NATIVE_CASES.json').read_text())[0]
        self.assertEqual(case['expected_raw'],[0,0x7fc12345,0xc0800000])
        wire=(self.folder/'NUMERIC_INPUT.bin').read_bytes()
        self.assertEqual(wire[:12],b'BF2NUM01'+struct.pack('<I',1))
        self.assertEqual(struct.unpack('<10I',wire[12:]),tuple(start[:10]))

    def test_cw_change_visible(self):
        start=[0]*16;start[9]=0x27f
        self.assertEqual(self.analyze([event(0,1,start),event(1,2,[0,0,0,0x37f])])['fcw_changed_pairs'],1)

    def test_incomplete_tail_not_replayed(self):
        r=self.analyze([event(0,1,[0]*16)])
        self.assertEqual(r['paired_calls'],0)
        self.assertEqual(r['unpaired_begins'],1)
        self.assertEqual(r['data_status'],'no_samples')

    def native_example(self, wrong=False):
        bits=lambda x:struct.unpack('<I',struct.pack('<f',x))[0]
        start=[*map(bits,(-5.,0.,0.,1.,0.,0.,1.)),0x7fc12345,0xff800000,0x27f]
        end=[bits(4.),bits(6.),1,0x27f]
        if wrong:end[0]^=1
        self.analyze([event(0,1,start),event(1,2,end,eax=1)])
        return observe.replay(self.folder)

    def test_batched_child_process_and_analytical_match(self):
        result=self.native_example()
        self.assertEqual((result['cases'],result['exact_matches'],result['mismatches']),(1,1,0))

    def test_one_bit_difference_is_reported(self):
        result=self.native_example(wrong=True)
        self.assertEqual(result['mismatches'],1)
        self.assertEqual(result['first_mismatches'][0]['index'],0)


if __name__=='__main__':unittest.main()
