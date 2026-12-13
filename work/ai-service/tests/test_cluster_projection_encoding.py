"""Cluster typed projections/packet compatibility; no process or live memory I/O."""
import copy
import hashlib
import importlib.util
from pathlib import Path
import struct
import unittest

SOURCE=Path(__file__).resolve().parents[1]/'source/candidates'
spec=importlib.util.spec_from_file_location('projection_packet_models',SOURCE/'ai-cluster-cut-host-20261024/test_host.py')
models=importlib.util.module_from_spec(spec);spec.loader.exec_module(models)
mailbox=models.mailbox
legacy=mailbox._legacy


def found():
    r,_,snapshot=models.model();r['goal']=1
    snapshot['entry']['counts']['weights']=2
    snapshot['entry']['pointers']['weights']=0x33000
    snapshot['raw']['weights']=struct.pack('<2f',1.,2.)
    answer={k:copy.deepcopy(r[k]) for k in ('request_id','generation','start','goal','selector','max_iterations','max_depth','xyz_bits','input_revision')}
    answer.update(status='found',cluster_path=[0,1],incoming_portals=[65535,0],node_words=[0xFFFF0000,1],
        nodes=[dict(cluster=0,incoming=65535,g=0.,f=0.,depth=0),dict(cluster=1,incoming=0,g=0.,f=0.,depth=1)],
        read_indices=dict(clusters=[0,1],portals=[0,1],weights=[0,1],enabled=[0,1]))
    return r,answer,snapshot


def packet(r,answer,snapshot):
    return mailbox.pack(r,answer,snapshot,models.Reader(r),0x1000000,2,37)


class ClusterProjectionEncodingTests(unittest.TestCase):
    def test_found_all_row_kinds_match_saved_packet(self):
        value=packet(*found())
        self.assertEqual(hashlib.sha256(value).hexdigest(),'382f5b19a72eebf5da30b030e3757aa8b4c98d9a92ffb83bff80f1bb07e3a015')
        checks=mailbox.decode_checks(value)
        self.assertEqual(len(checks),struct.unpack_from('<I',value,56)[0])
        self.assertEqual({k for _,k,_ in checks},{0,legacy.payload.CHECK_LOW16,legacy.payload.CHECK_BOOL_BYTE2})

    def test_disabled_goal_and_cut_packets_match_saved_packets(self):
        r,a,s=found();r['goal']=2;r['enabled_overlay'][2]=0
        a.update(goal=2,status='disabled_goal',cluster_path=[],incoming_portals=[],node_words=[],nodes=[],
            read_indices=dict(clusters=[],portals=[],weights=[],enabled=[]))
        self.assertEqual(hashlib.sha256(packet(r,a,s)).hexdigest(),'79536fd9bae67475022c2fb704182e015ddc73da11800f35d0c5d8d29c674540')
        self.assertEqual(hashlib.sha256(packet(*models.model())).hexdigest(),'12baf2d286998bb72e8c3275240cba189ab5f003df2f1c807bbe10d702997075')

    def test_duplicate_read_indices_keep_exact_projection_union(self):
        r,a,s=found();expected=packet(r,a,s)
        for key in a['read_indices']:a['read_indices'][key]*=2
        self.assertEqual(packet(r,a,s),expected)

    def test_typed_span_order_and_boundaries(self):
        low,boolean=legacy.payload.CHECK_LOW16,legacy.payload.CHECK_BOOL_BYTE2
        required={(0x10010,boolean):1,(0x10004,low):65535,(0x1000C,0):3,
            (0x10004,0):2,(0x10000,boolean):0,(0x10000,low):1,(0x10000,0):1}
        expected=(struct.pack('<II2I',0x10000,2,1,2)+struct.pack('<III',0x1000C,1,3)+
            struct.pack('<II2I',0x10000,low|2,1,65535)+
            struct.pack('<III',0x10000,boolean|1,0)+struct.pack('<III',0x10010,boolean|1,1))
        self.assertEqual(legacy.encode_checks(required),expected)

    def test_projection_address_value_and_kind_rejections(self):
        low,boolean=legacy.payload.CHECK_LOW16,legacy.payload.CHECK_BOOL_BYTE2
        cases=[({},ValueError),({(0xFFFF,0):0},ValueError),({(0x10001,0):0},ValueError),
            ({(0x100000000,0):0},ValueError),({(0x10000,0):-1},ValueError),
            ({(0x10000,0):0x100000000},ValueError),({(0x10000,low):65536},ValueError),
            ({(0x10000,boolean):2},ValueError),({(0x10000,1):0},ValueError),
            ({(0x10000,0.0):0},TypeError),({(0x10000,float(low)):0},TypeError),
            ({(0x10000,0):0,(0x10004,'unknown'):1},TypeError),
            ({(0x10000,0):0,(0x10004,None):1},TypeError),
            ({(0x10000,0):1.0},struct.error),({(65536.0,0):1},struct.error)]
        for value,kind in cases:
            with self.subTest(value=value):
                with self.assertRaises(kind):legacy.encode_checks(value)

    def test_read_index_bounds_and_typed_projection_conflict(self):
        for name in ('clusters','portals','weights','enabled'):
            r,a,s=found();a['read_indices'][name]=[-1]
            with self.subTest(name=name):
                with self.assertRaises(ValueError):packet(r,a,s)
        r,a,s=found();s['entry']['pointers']['clusters']=r['graph']+4
        with self.assertRaisesRegex(ValueError,'conflicting'):packet(r,a,s)

    def test_unaligned_and_short_rows_preserve_rejection(self):
        r,a,s=found();s['entry']['pointers']['portals']+=1
        with self.assertRaisesRegex(ValueError,'alignment'):packet(r,a,s)
        r,a,s=found();s['raw']['weights']=s['raw']['weights'][:-2]
        with self.assertRaisesRegex(ValueError,'alignment'):packet(r,a,s)

    def test_echo_cycle_and_nonfinite_nodes_remain_rejected(self):
        for modify in ('echo','cycle','nonfinite'):
            r,a,s=found()
            if modify=='echo':a['generation']+=1
            elif modify=='cycle':a['nodes'][1]['cluster']=0;a['cluster_path']=[0,0]
            else:a['nodes'][0]['g']=float('nan')
            with self.subTest(modify=modify):
                with self.assertRaises(ValueError):packet(r,a,s)


if __name__=='__main__':unittest.main()
