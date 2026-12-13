"""Independent hand-computable node folds, log edges and worker integration."""
import json
from pathlib import Path
import struct
import tempfile
import unittest
import observe
import payload


def bits(x):
    return struct.unpack('<I',struct.pack('<f',x))[0]


Q = [bits(x) for x in (0,0,0,1)]


def event(kind, values, ordinal, factor=.5, ftw=0, weight=.5):
    w = [0]*16
    w[:7] = list(values)
    w[7] = bits(weight if kind == 1 else factor)
    w[8] = bits(factor) if kind == 1 else 0
    w[9:16] = [ordinal,3,0x200000,0x7f,ftw,0,0xb31e7b]
    return kind,w


def sequence():
    return [event(1,Q+[bits(0)]*3,0),
            event(1,Q+[bits(10)]*3,1),
            event(2,Q+[bits(20)]*3,2),
            event(3,Q+[bits(12.5)]*3,2)]


def write_capture(folder, events):
    header = bytearray(256)
    struct.pack_into('<I',header,32,payload.VARIANT)
    (folder/'header.bin').write_bytes(header)
    raw = bytearray()
    for i,(kind,w) in enumerate(events):
        r = [0]*32
        r[:8] = [i*2+1,kind,i*1000+1,0,17,0x100000,0,payload.SITES[kind]['rva']]
        r[16:24] = [i*2+2,*r[1:6],1,r[7]]
        r[8:16],r[24:32] = w[:8],w[8:]
        raw.extend(struct.pack('<32I',*r))
    (folder/'events.bin').write_bytes(raw)


class AnalysisTests(unittest.TestCase):
    def run_case(self, seq):
        with tempfile.TemporaryDirectory() as name:
            p = Path(name)
            write_capture(p,seq)
            return observe.analyze(p)

    def test_complete_ordered_node(self):
        r = self.run_case(sequence())
        self.assertEqual(r['eligible_nodes'],1)
        self.assertEqual(r['eligible_item_count'],2)
        self.assertEqual(r['eligible_nodes_with_base'],1)
        self.assertEqual(r['record_contract_errors'],{})

    def test_missing_base_rejected(self):
        seq = sequence()
        r = self.run_case(seq[:2]+seq[-1:])
        self.assertEqual(r['eligible_nodes'],0)
        self.assertEqual(r['record_contract_errors'],{'base_branch_mismatch':1})

    def test_nonempty_stack_explicit_exclusion(self):
        seq = sequence()
        seq[1][1][13] = 128
        r = self.run_case(seq)
        self.assertEqual(r['rejection_reasons'],{'nonempty_x87_stack':1})
        self.assertEqual(r['record_contract_errors'],{})

    def test_tail_and_prefix_excluded(self):
        r = self.run_case(sequence()[1:])
        self.assertEqual(r['eligible_nodes'],0)
        self.assertEqual(r['prefix_events_without_node_begin'],3)
        r = self.run_case(sequence()[:-1])
        self.assertEqual(r['eligible_nodes'],0)
        self.assertEqual(r['incomplete_nodes_at_end'],1)

    def test_order_mismatch_visible(self):
        seq = sequence()
        seq[1][1][9] = 7
        r = self.run_case(seq)
        self.assertEqual(r['eligible_nodes'],0)
        self.assertIn('item_order',r['record_contract_errors'])

    def test_nonfallback_copy(self):
        seq = [event(1,Q+[bits(7)]*3,0,factor=1),
               event(3,Q+[bits(7)]*3,1,factor=1)]
        r = self.run_case(seq)
        self.assertEqual(r['eligible_nodes'],1)
        self.assertEqual(r['eligible_nodes_with_base'],0)

    def test_log_to_worker_parallel_matches_hand_values(self):
        with tempfile.TemporaryDirectory() as name:
            p = Path(name)
            # Distinct independent nodes ensure all requested worker threads work.
            seq = []
            for i in range(64):
                for kind,w in sequence():
                    w[10] = i
                    seq.append((kind,w))
            write_capture(p,seq)
            r = observe.analyze(p)
            self.assertEqual(r['eligible_nodes'],64)
            result = observe.replay(p)
            self.assertTrue(result['native_all_outputs_match'])
            self.assertTrue(result['single_parallel_bitwise_equal'])
            self.assertEqual([x['distinct_worker_threads'] for x in result['runs']],[1,2,4])


if __name__ == '__main__':
    unittest.main()
