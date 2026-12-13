"""Pure offline payload generation + bounded receipt contract tests."""
from pathlib import Path
import copy
import importlib.util
import struct
import sys
import types
import unittest

S=Path(__file__).resolve().parents[1]
R=S/'source/candidates';J=R/'ai-joint-cancel-race-20261024'
sys.path.insert(0,str(J))
import product_receipts as receipt

def load(name,path):
    spec=importlib.util.spec_from_file_location(name,path)
    module=importlib.util.module_from_spec(spec);sys.modules[name]=module
    spec.loader.exec_module(module);return module

local_mailbox=load('offline_cost_mailbox',R/'ai-owned-cost-host-20261024/mailbox.py')
terminal_mailbox=load('offline_terminal_mailbox',R/'ai-local-terminal-20261024/terminal_mailbox.py')
cluster_mailbox=load('offline_cluster_cut_mailbox',R/'ai-cluster-cut-host-20261024/mailbox.py')

def envelope(variant=26):
    raw=bytearray(1024);struct.pack_into('<6IQ',raw,0,receipt.MAGIC,1,1024,variant,0,88,987654321)
    return raw

def set_fields(raw,fields,values,offset=32):
    for name,value in values.items():struct.pack_into('<I',raw,offset+fields[name],value)

class Compact(unittest.TestCase):
    def local_packet(self):
        raw=envelope();fields=local_mailbox.FIELDS
        values=dict(state=4,cookie=88,resource=0x100000,tid=7,ready_sequence=9,owner=0x200000,
            manager=0x300000,tree=0x400000,cost_object=0x500000,word_count=3,check_bytes=20,
            node_count=2,adopt_committed=1,original_call_skips=1,release_count=1,
            consume_post_count=1,release_owner=0x200000,output_row_count=2,output_cost_bits=0x41200000,
            adoption_attempts=1)
        set_fields(raw,fields,values)
        identity={key:values[key] for key in ('cookie','resource','tid','ready_sequence','owner','manager','tree')}
        geom=dict(magic=local_mailbox.SNAPSHOT_MAGIC,version=1,word_count=3,complete=1,
            check_bytes=20,status=1,**identity)
        for index,name in enumerate(local_mailbox.SNAPSHOT_FIELDS):struct.pack_into('<I',raw,288+index*4,geom.get(name,0))
        struct.pack_into('<I',raw,288+0x6C,3)
        cost=dict(magic=0x31545343,version=1,count=1,complete=1,captured=1,status=1,phase=4,
            cost_object=values['cost_object'],**{key:identity[key] for key in identity if key!='tree'})
        for index,name in enumerate(local_mailbox.COST_FIELDS):struct.pack_into('<I',raw,416+index*4,cost.get(name,0))
        entry=dict(stable_header=bytes(raw[36:160]),kind='found',
            plan=dict(request_echo=dict(owner=values['owner']),node_count=2,nodes=[dict(f_bits=0),dict(f_bits=0x41200000)]),
            snapshot=dict(identity=tuple(identity.items()),word_count=3,check_bytes=20,
                map_descriptor=bytes(32),cost_pairs=((0x600000,0x3f800000),)))
        return raw,entry

    def parse_local(self,raw):return receipt.parse(bytes(raw),variant=26,slot=0,cookie=88,nonce=987654321)

    def test_normal_local_native_outcome_without_arrays_or_output_rows(self):
        raw,entry=self.local_packet()
        d,snapshot=receipt.local(self.parse_local(raw),entry,local_mailbox,terminal_mailbox)
        self.assertEqual(len(raw),1024);self.assertIsNone(d['output_rows'])
        self.assertTrue(snapshot['verified']);self.assertFalse(snapshot['full_content_audit'])
        self.assertEqual(snapshot['freshness_words_checked'],3)

    def test_required_local_freshness_and_cost_witnesses_cannot_be_skipped(self):
        for offset in (288+12,288+15*4,288+0x6C,416+12,416+18*4,416+25*4):
            with self.subTest(offset=offset):
                raw,entry=self.local_packet();struct.pack_into('<I',raw,offset,0)
                with self.assertRaises(ValueError):receipt.local(self.parse_local(raw),entry,local_mailbox,terminal_mailbox)

    def test_consumed_tail_f_is_still_mandatory(self):
        raw,entry=self.local_packet();struct.pack_into('<I',raw,32+local_mailbox.FIELDS['output_cost_bits'],0)
        with self.assertRaises(ValueError):receipt.local(self.parse_local(raw),entry,local_mailbox,terminal_mailbox)

    def test_lifecycle_gen_cookie_nonce_and_reserved_fail_closed(self):
        raw,entry=self.local_packet()
        for offset in (12,16,20,24,36,900):
            bad=bytearray(raw);bad[offset]^=1
            with self.subTest(offset=offset),self.assertRaises(ValueError):self.parse_local(bad)
        for name in ('release_count','original_call_skips','adopt_committed'):
            bad=bytearray(raw);struct.pack_into('<I',bad,32+local_mailbox.FIELDS[name],0)
            with self.subTest(name=name),self.assertRaises(ValueError):receipt.local(self.parse_local(bad),entry,local_mailbox,terminal_mailbox)

    def test_generated_payloads_have_distinct_fresh_mode_and_no_normal_rep_copy(self):
        for component in ('ai-local-return-20261026','ai-cluster-goal-terminal-20261024'):
            module=load('offline_'+component.replace('-','_'),R/component/'payload.py')
            for debug in (False,True):
                module.DEBUG_ENABLED=debug
                raw=module.build(0x80000000,0x10000000)
                self.assertEqual(len(raw),module.SIZE)
                self.assertEqual(struct.unpack_from('<4I',raw,0x1800),(0x314D4941,1,int(debug),1024))
                self.assertEqual(raw[0x1810:0x1820],bytes(16))
                if component=='ai-local-return-20261026':self.assertEqual(raw.count(bytes.fromhex('fcf3a5')),int(debug))
                if component=='ai-local-return-20261026':
                    actual=bytes.fromhex('8984af00900000')
                    self.assertEqual(actual in raw,debug)
                    self.assertEqual(bytes.fromhex('8984ef80d20000') in raw,debug)

    def test_normal_cluster_consume_without_reconstructed_output(self):
        raw=envelope(30);f=cluster_mailbox.FIELDS
        values=dict(state=4,cookie=88,resource=0x100000,ready_sequence=9,tid=7,
            owner=0x200000,manager=0x300000,graph=0x400000,tree=0x500000,node_count=2,
            adopted=1,consumed=1,released=1,terminal_status=2,output_count=2,input_revision=5,check_format=3)
        set_fields(raw,f,values)
        entry=dict(stable_header=bytes(raw[36:32+0x48]),answer=dict(status='found',input_revision=5,nodes=[{},{}]))
        parsed=receipt.parse(bytes(raw),variant=30,slot=0,cookie=88,nonce=987654321)
        decoded=receipt.cluster(parsed,entry,cluster_mailbox)
        self.assertIsNone(decoded['output_words']);self.assertFalse(decoded['full_output_audit'])
        struct.pack_into('<I',raw,32+f['input_revision'],6)
        with self.assertRaises(ValueError):receipt.cluster(receipt.parse(bytes(raw),variant=30,slot=0,cookie=88,nonce=987654321),entry,cluster_mailbox)

    def test_local_terminal_compact_preserves_original_consume_release(self):
        raw=envelope();f=local_mailbox.FIELDS
        values=dict(state=4,cookie=88,resource=0x100000,ready_sequence=9,tid=7,owner=0x200000,
            manager=0x300000,tree=0x400000,cost_object=0x500000,adopt_committed=1,
            original_call_skips=1,release_count=1,release_owner=0x200000,result_after_release=17)
        set_fields(raw,f,values)
        extras=dict(terminal_tag=0x3154474E,terminal_protocol=1,goal_material=2,goal_cost_bits=0xBF800000,
            terminal_consumed=1,terminal_result_before=17,terminal_observed_raw=3,
            terminal_release_return_pc=0x10012345,terminal_expected_release_pc=0x10012345)
        for name,value in extras.items():
            offset=terminal_mailbox.FIELDS[name]
            struct.pack_into('<I',raw,32+offset if offset<256 else 736+offset-0x4400,value)
        entry=dict(stable_header=bytes(raw[36:160]),kind='negative_goal',plan=dict(request_echo=dict(owner=0x200000)),
            answer=dict(status='negative_goal',goal_material=2,goal_cost_bits=0xBF800000))
        decoded,snapshot=receipt.local(self.parse_local(raw),entry,local_mailbox,terminal_mailbox)
        self.assertEqual(decoded['terminal_consumed'],1);self.assertIsNone(snapshot)
        struct.pack_into('<I',raw,736+0x18,0x10054321)
        with self.assertRaises(ValueError):receipt.local(self.parse_local(raw),entry,local_mailbox,terminal_mailbox)

    def test_cluster_cut_requires_bound_complete_actual_witness(self):
        raw=envelope(30);f=cluster_mailbox.FIELDS
        values=dict(state=4,cookie=88,resource=0x100000,ready_sequence=9,tid=7,owner=0x200000,
            manager=0x300000,graph=0x400000,tree=0x500000,adopted=1,released=1,terminal_status=3,
            terminal_consumed=1,terminal_observed_raw=3,result_kind=2,result_before=17,result_after=17,
            input_revision=5,check_format=3)
        set_fields(raw,f,values)
        struct.pack_into('<16I',raw,672,0x31545543,1,2,1,1,1,0x600000,0x700000,1,0,*([0]*6))
        witness=dict(magic=0x31545543,version=1,complete=1,status=1,phase=4,rows_checked=1,edges_checked=1,
            enabled_pre=2,enabled_post=2,**{name:values[name] for name in
            ('cookie','resource','tid','ready_sequence','owner','manager','graph','tree','input_revision')})
        for index,name in enumerate(cluster_mailbox.layout.WITNESS_FIELDS):struct.pack_into('<I',raw,544+index*4,witness.get(name,0))
        entry=dict(stable_header=bytes(raw[36:32+0x48]),answer=dict(status='unreachable_cut',input_revision=5),cut_descriptor=bytes(raw[672:736]))
        parsed=receipt.parse(bytes(raw),variant=30,slot=0,cookie=88,nonce=987654321)
        self.assertEqual(receipt.cluster(parsed,entry,cluster_mailbox)['cut_witness']['complete'],1)
        struct.pack_into('<I',raw,544+cluster_mailbox.layout.WITNESS_FIELDS.index('edges_checked')*4,0)
        with self.assertRaises(ValueError):receipt.cluster(receipt.parse(bytes(raw),variant=30,slot=0,cookie=88,nonce=987654321),entry,cluster_mailbox)

if __name__=='__main__':unittest.main(verbosity=2)
