"""RES4 numeric rows to the unchanged mailbox; only owned fixture workers."""
import copy
import json
import os
from pathlib import Path
import struct
import sys
import tempfile
import time
import unittest

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
import test_local_compact_plan as fixture
import worker_pool

transport=worker_pool.LOCAL.legacy
helper=os.environ.get('BF2OE_WIRE_HELPER')
if helper:
    for module in (fixture.backend,fixture.mailbox._backend):
        module.HERE=Path(helper).resolve().parent
        module._LIB=None
TEMP=HERE.parents[2]/'temp/ai-local-wire-r31-20261031/implementation/fixtures'
TEMP.mkdir(parents=True,exist_ok=True)


def text(value):
    raw=value.encode('ascii')
    return struct.pack('<H',len(raw))+raw


def response(answer,*,numeric=None):
    raw=struct.pack('<4sIQQIdQII',b'RES4',1,1,7,1,0.,0,0,1)
    raw+=struct.pack('<QQI',answer['request_id'],answer['generation'],0)
    raw+=text(answer['status'])+text('goal')
    raw+=struct.pack('<IdQQQQQI',answer['terminal_polygon'],answer['cost'],0,0,0,0,0,0)
    path=answer['polygon_path'];steps=answer['portal_steps']
    raw+=struct.pack('<I',len(path))+struct.pack('<'+'I'*len(path),*path)
    raw+=struct.pack('<I',len(steps))
    for step in steps:raw+=struct.pack('<3I',step['polygon'],step['ordinal'],step['destination'])
    raw+=text(answer['prepared_status'])
    if numeric is None:
        numeric=b''.join(struct.pack('<5I',row[5],row[6],*row[8:11])
            for row in struct.iter_unpack('<11I',bytes.fromhex(answer['prepared_node_bytes_hex'])))
    return raw+struct.pack('<I',len(numeric)//4)+numeric


def decode(values,*,compact,numeric=None):
    request,answer,_=values
    return transport.decode_result(response(answer,numeric=numeric),
        {1:[transport.echo(request,1)]},1,1,7,compact=compact)['results'][0]


def publish(values,answer):
    request,_,geometry=values
    plan=fixture.plan.build_plan(request,answer,geometry,fixture.NODES,request['map_generation'],compact=True)
    return plan,fixture.mailbox.pack_plan(plan,request,fixture.Reader(request),fixture.BASE,0)


class NumericWireTests(unittest.TestCase):
    def test_normal_json_roundtrip_matches_default_rich_packet_and_receipt(self):
        values=fixture.fixture(12)
        rich=decode(values,compact=False)
        self.assertEqual(rich['prepared_node_bytes_hex'],values[1]['prepared_node_bytes_hex'])
        normal=json.loads(json.dumps(decode(values,compact=True)))
        self.assertNotIn('prepared_node_bytes_hex',normal)
        self.assertEqual(normal['prepared_node_count'],12)
        self.assertEqual(len(bytes.fromhex(normal['prepared_numeric_wire_hex'])),12*20)
        rich_common={k:v for k,v in rich.items() if k!='prepared_node_bytes_hex'}
        normal_common={k:v for k,v in normal.items() if k!='prepared_numeric_wire_hex'}
        self.assertEqual(rich_common,normal_common)
        left,left_packet=publish(values,rich);right,right_packet=publish(values,normal)
        self.assertEqual(left_packet,right_packet)
        self.assertEqual(len(right_packet),0x10000)
        self.assertEqual(fixture.receipts.prepare_local(left,values[0],left_packet,fixture.mailbox),
                         fixture.receipts.prepare_local(right,values[0],right_packet,fixture.mailbox))
        self.assertEqual(len(right['_numeric_node_bytes']),12*20)
        self.assertNotIn('_canonical_node_bytes',right)

    def test_numeric_finite_start_tailcost_and_stale_gen_rejections(self):
        values=fixture.fixture()
        normal=decode(values,compact=True)
        for offset,value in ((0,0x80000000),(4,0x80000000),(8,fixture.bits(2.)),
                *[(20+offset,bits) for offset in (0,4,8,12,16)
                    for bits in (0x7f800000,0xff800000,0x7fc00001,0x7f800001)]):
            with self.subTest(offset=offset,value=value):
                malformed=copy.deepcopy(normal);raw=bytearray.fromhex(malformed['prepared_numeric_wire_hex'])
                struct.pack_into('<I',raw,offset,value);malformed['prepared_numeric_wire_hex']=raw.hex()
                with self.assertRaises(ValueError):publish(values,malformed)
        malformed=copy.deepcopy(normal);malformed['cost']=100.
        with self.assertRaisesRegex(ValueError,'cost differs'):publish(values,malformed)
        plan,_=publish(values,normal)
        reader=fixture.Reader(values[0]);struct.pack_into('<I',reader.table,8,999)
        with self.assertRaisesRegex(ValueError,'generation changed'):
            fixture.backend.pack_plan(plan,values[0],reader,fixture.BASE,0,helper=fixture.plan)

    def test_wire_and_seed_counts_and_capacity_reject_without_fallback(self):
        values=fixture.fixture()
        good=decode(values,compact=True)
        for data in (b'',b'\0'*4,b'\0'*(202*20)):
            with self.subTest(size=len(data)),self.assertRaises(ValueError):
                decode(values,compact=True,numeric=data)
        for field,value in (('prepared_numeric_wire_hex','00'),('prepared_status','missing'),('prepared_node_count',1)):
            malformed=copy.deepcopy(good);malformed[field]=value
            with self.subTest(field=field),self.assertRaises(ValueError):publish(values,malformed)
        values=fixture.fixture(100,20);normal=decode(values,compact=True)
        values[0]['pending_registration']=dict(held=True,generation=dict(start_pointer=0x88000000,goal_pointer=0x88000080))
        with self.assertRaises(fixture.mailbox.PacketCapacityError) as caught:publish(values,normal)
        self.assertGreater(caught.exception.evidence['actual'],caught.exception.evidence['limit'])

    def test_real_shared_pool_worker_normal_and_rich_to_mailbox(self):
        values=fixture.fixture();request,_,geometry=values
        request['map_generation']=7
        with tempfile.TemporaryDirectory(dir=TEMP) as directory:
            folder=Path(directory);graph=folder/'graph.bin';entry=geometry['entry'];raw=geometry['raw'];counts=entry['counts']
            graph.write_bytes(struct.pack('<8s6IQ',b'PASTAR01',counts['polygons'],counts['vertices'],
                counts['vertex_indices'],counts['neighbors'],entry['cost_count'],0,7)+
                b''.join(raw[key] for key in ('polygons','vertices','vertex_indices','neighbors','costs')))
            packets=[]
            for compact in (False,True):
                pool=worker_pool.SharedPool('local',worker_pool.HERE.parent/'ai-worker-material-20261024/local_worker.exe',
                    {(1,1):dict(generation=7,graph=graph)},transport.Clock(),folder,compact=compact)
                try:
                    self.assertTrue(pool.endpoints[(1,1)].submit(1,[request]))
                    deadline=time.monotonic()+5;replies=[]
                    while not replies and time.monotonic()<deadline:
                        replies=list(worker_pool.drain_services(pool.endpoints))
                        if not replies:time.sleep(.001)
                    self.assertEqual(len(replies),1)
                    answer=json.loads(json.dumps(replies[0][1]['result']['results'][0]))
                    self.assertEqual(answer['status'],'found')
                    self.assertEqual('prepared_numeric_wire_hex' in answer,compact)
                    _,packet=publish(values,answer);packets.append(packet)
                finally:pool.finish()
            self.assertEqual(packets[0],packets[1])

    def test_repeated_validation_spans_deduplicate_before_capacity_and_reject_conflicts(self):
        values=fixture.fixture();normal=decode(values,compact=True)
        plan,expected=publish(values,normal)
        count,blob=plan['_validation_span_seed']
        repeated=copy.deepcopy(plan)
        repeated['_validation_span_seed']=(count+5000,blob+blob[:12]*5000)
        self.assertEqual(fixture.packet(repeated,values[0]),fixture.packet(plan,values[0]))
        endpoint=struct.pack('<3I',0x88000020,4,values[0]['xyz_bits'][0])
        repeated['_validation_span_seed']=(count+1,blob+endpoint)
        self.assertEqual(fixture.packet(repeated,values[0]),fixture.packet(plan,values[0]))
        repeated['_validation_span_seed']=(count+1,blob+struct.pack('<3I',0x88000020,4,1))
        with self.assertRaisesRegex(ValueError,'conflicting validation words'):
            fixture.packet(repeated,values[0])

    def test_maximum_node_count_preserves_complete_relocated_chain(self):
        values=fixture.fixture(201)
        values[2]['raw']['vertex_indices']=struct.pack('<603I',*([0,1,2]*201))
        rich=decode(values,compact=False);normal=decode(values,compact=True)
        _,expected=publish(values,rich);_,actual=publish(values,normal)
        self.assertEqual(actual,expected)
        tail=fixture.mailbox.NODES+200*44
        self.assertEqual(struct.unpack_from('<2I',actual,tail+8),(fixture.NODES+199*44,)*2)
        self.assertEqual(struct.unpack_from('<I',actual,tail+28)[0],200)


if __name__=='__main__':unittest.main(verbosity=2)
