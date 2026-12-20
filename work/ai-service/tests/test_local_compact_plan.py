"""Owned-input compact/rich equivalence. No game process or service starts."""
import copy
import ctypes
import importlib.util
from pathlib import Path
import struct
import sys
import unittest

SOURCE=Path(__file__).resolve().parents[1]/'source/candidates'
sys.path.insert(0,str(SOURCE/'ai-joint-cancel-race-20261024'))


def load(name,path):
    spec=importlib.util.spec_from_file_location(name,path)
    module=importlib.util.module_from_spec(spec);sys.modules[name]=module;spec.loader.exec_module(module)
    return module


plan=load('_test_local_compact_plan',SOURCE/'ai-local-material-20261024/plan.py')
backend=load('_test_local_compact_backend',SOURCE/'ai-owned-cost-host-20261024/backend.py')
mailbox=load('_test_local_compact_mailbox',SOURCE/'ai-owned-cost-host-20261024/mailbox.py')
receipts=load('_test_local_compact_receipts',SOURCE/'ai-joint-cancel-race-20261024/product_receipts.py')
BASE=0x92000000
NODES=BASE+0x410000+0x4400


def bits(value):return struct.unpack('<I',struct.pack('<f',value))[0]


class Reader:
    def __init__(self,request):
        self.table=bytearray(2048);self.trace=[]
        event=request['input_event'];ready=request['ready_event']
        struct.pack_into('<8I',self.table,0,request['resource'],ready['tid'],ready['sequence'],event['w1'],
            0x88000000,0x88000080,event['w2'],0)
    def read(self,address,size):
        self.trace.append((address,size))
        if (address,size)!=(BASE+0xB000,2048):raise RuntimeError('unexpected fixture read')
        return bytes(self.table)


def fixture(count=2,degree=3):
    keys=('polygons','vertices','vertex_indices','neighbors')
    pointers=dict(zip(keys,(0x300000,0x400000,0x500000,0x600000)))
    counts=dict(polygons=count,vertices=count*degree,vertex_indices=count*degree,neighbors=count*degree)
    rows=[];vertices=[];indices=[];neighbors=[];nodes=[]
    for i in range(count):
        rows.append(struct.pack('<BBHIfff',degree,0,2,i*degree,0.,1.,0.))
        for j in range(degree):
            vertices.append(struct.pack('<fff',float(i),0.,float(j)))
            indices.append(i*degree+j);neighbors.append(i+1 if j==0 and i+1<count else 0xffffffff)
        parent=0x10000+(i-1)*44 if i else 0
        nodes.append(struct.pack('<11I',0,0,parent,parent,i,bits(float(i)),bits(float(i)),i,bits(float(i)),0,0))
    costs=struct.pack('<2I',bits(1.),bits(2.))
    entry=dict(tree=0x100000,cost_object=0x200000,counts=counts,pointers=pointers,cost_count=2,
        polygon_array=pointers['polygons'],neighbor_array=pointers['neighbors'],
        owned_cost_descriptor=dict(schema='BF2_OWNED_COST_V1',object=0x200000,begin=0x210000,end=0x210008,
            capacity=0x210100,record_pointers=[0x220000,0x220010]))
    geometry=dict(entry=entry,raw=dict(polygons=b''.join(rows),vertices=b''.join(vertices),
        vertex_indices=struct.pack('<'+'I'*len(indices),*indices),neighbors=struct.pack('<'+'I'*len(neighbors),*neighbors),costs=costs))
    request=dict(request_id=7,generation=3,map_generation='fixture-graph',resource=0x230000,tree=entry['tree'],
        cost_object=entry['cost_object'],start=0,goal=count-1,xyz_bits=[0,0,0,bits(float(count-1)),0,0],
        config2c=0,config30=0,flag34=0,slope_mode=0,alternate_goals=[],allowed_regions=[],material_overrides=[])
    echo=[request['resource'],0x240000,0x250000,request['tree'],request['start'],request['goal'],
        *request['xyz_bits'],request['cost_object'],0,0,0]
    request['input_event']={f'w{i}':v for i,v in enumerate(echo)}
    ready=[request['resource'],entry['tree'],count,pointers['polygons'],pointers['neighbors'],0,count-1,
        degree|(2<<16),0,degree|(2<<16),(count-1)*degree,bits(1.),bits(1.),entry['cost_object']]
    request['ready_event']=dict({f'w{i}':v for i,v in enumerate(ready)},tid=9,sequence=11)
    answer={key:copy.deepcopy(request[key]) for key in ('request_id','generation','start','goal','xyz_bits','config2c','config30','flag34','slope_mode','alternate_goals','allowed_regions','material_overrides')}
    answer.update(status='found',polygon_path=list(range(count)),portal_steps=[dict(polygon=i,ordinal=0,destination=i+1) for i in range(count-1)],
        terminal_polygon=count-1,prepared_status='ready',prepared_base=0x10000,prepared_node_count=count,
        prepared_node_bytes_hex=b''.join(nodes).hex(),cost=float(count-1))
    return request,answer,geometry


def build(values,compact):
    request,answer,geometry=values
    return plan.build_plan(request,answer,geometry,NODES,request['map_generation'],compact=compact)


def packet(value,request,selected_backend=backend,helper=plan):
    reader=Reader(request)
    result=selected_backend.pack_plan(value,request,reader,BASE,0,helper=helper)
    assert reader.trace==[(BASE+0xB000,2048)]
    return result


class CompactPlan(unittest.TestCase):
    def test_packet_and_receipt_equal(self):
        values=fixture();before=plan.metrics();rich=build(values,False);rich_counts=plan.metrics()
        compact=build(values,True);compact_counts=plan.metrics()
        self.assertEqual(rich_counts['worker_prepared_relocations'],before['worker_prepared_relocations']+1)
        self.assertEqual(compact_counts['worker_prepared_relocations'],rich_counts['worker_prepared_relocations'])
        self.assertEqual(compact_counts['worker_prepared_nodes'],rich_counts['worker_prepared_nodes'])
        self.assertEqual(compact_counts['compact_plan_inputs'],rich_counts['compact_plan_inputs']+1)
        self.assertEqual(compact_counts['compact_input_nodes'],rich_counts['compact_input_nodes']+len(values[1]['polygon_path']))
        left=packet(rich,values[0]);right=packet(compact,values[0])
        self.assertEqual(left,right)
        self.assertNotIn('node_bytes_hex',compact);self.assertNotIn('_canonical_node_bytes',rich)
        self.assertEqual(compact['_canonical_node_bytes'].hex(),values[1]['prepared_node_bytes_hex'])
        self.assertEqual(compact['path_contexts'],rich['path_contexts'])
        self.assertEqual(compact['nodes'],[dict(f_bits=rich['nodes'][-1]['f_bits'])])
        # Full selected mailbox adds the same owned descriptor before receipts.
        rich_packet=mailbox.pack_plan(rich,values[0],Reader(values[0]),BASE,0)
        compact_packet=mailbox.pack_plan(compact,values[0],Reader(values[0]),BASE,0)
        self.assertEqual(rich_packet,compact_packet)
        self.assertEqual(receipts.prepare_local(rich,values[0],rich_packet,mailbox),
            receipts.prepare_local(compact,values[0],compact_packet,mailbox))

    def test_shared_corner_spans_are_deduplicated_by_native(self):
        values=fixture(12)
        values[2]['raw']['vertex_indices']=struct.pack('<36I',*([0,1,2]*12))
        rich=build(values,False);compact=build(values,True)
        self.assertEqual(packet(rich,values[0]),packet(compact,values[0]))

    def test_endpoint_material_override_equal(self):
        values=fixture();r,a,g=values
        patches=[dict(polygon=1,before=0,after=1)]
        r['material_overrides']=copy.deepcopy(patches);a['material_overrides']=copy.deepcopy(patches)
        r['ready_event']['w9']|=1<<8;r['ready_event']['w12']=bits(2.)
        raw=bytearray.fromhex(a['prepared_node_bytes_hex']);struct.pack_into('<2I',raw,44+20,bits(2.),bits(2.))
        a['prepared_node_bytes_hex']=raw.hex();a['cost']=2.
        rich=build(values,False);compact=build(values,True)
        self.assertEqual(packet(rich,r),packet(compact,r))

    def test_conflicting_owned_spans_rejected(self):
        values=fixture();values[2]['entry']['pointers']['vertices']=values[2]['entry']['pointers']['polygons']
        for compact in (False,True):
            value=build(values,compact)
            with self.assertRaisesRegex(ValueError,'conflicting validation words'):packet(value,values[0])

    def reject_both(self,change):
        for compact in (False,True):
            values=fixture();change(*values)
            with self.assertRaises((ValueError,KeyError,TypeError)):
                value=build(values,compact)
                packet(value,values[0])

    def test_bad_nodes(self):
        mutations=[(0,1),(4,1),(8,4),(12,4),(16,1),(28,1),(32,bits(2.)),
            *[(offset,value) for offset in (20,24,32,36,40) for value in (0x7f800000,0xff800000,0x7fc00001)]]
        for offset,value in mutations:
            def change(request,answer,geometry):
                raw=bytearray.fromhex(answer['prepared_node_bytes_hex']);struct.pack_into('<I',raw,offset,value)
                answer['prepared_node_bytes_hex']=raw.hex()
            with self.subTest(offset=offset,value=value):self.reject_both(change)
        self.reject_both(lambda r,a,g:a.update(prepared_status='missing'))
        self.reject_both(lambda r,a,g:a.update(prepared_node_bytes_hex='00'))
        self.reject_both(lambda r,a,g:a.update(cost=100.))
        self.reject_both(lambda r,a,g:a.update(cost=float('inf')))
        self.reject_both(lambda r,a,g:a.update(cost=float('nan')))

    def test_ready_material_region_topology_cost_rejections(self):
        self.reject_both(lambda r,a,g:r['ready_event'].update(w3=0x777000))
        self.reject_both(lambda r,a,g:r['ready_event'].update(w12=bits(3.)))
        self.reject_both(lambda r,a,g:a.update(material_overrides=[dict(polygon=1,before=0,after=1)]))
        self.reject_both(lambda r,a,g:a['portal_steps'][0].update(ordinal=1))
        self.reject_both(lambda r,a,g:g['entry']['owned_cost_descriptor'].update(end=0x210004))
        def regions(r,a,g):
            r['config30']=a['config30']=0x260000;r['allowed_regions']=a['allowed_regions']=[3];r['input_event']['w14']=0x260000
        self.reject_both(regions)

    def test_alternate_terminal_still_validates_original_goal(self):
        for compact in (False,True):
            r,a,g=fixture(3)
            r['config2c']=a['config2c']=r['input_event']['w13']=0x260000
            r['alternate_goals']=a['alternate_goals']=[1]
            a.update(polygon_path=[0,1],portal_steps=a['portal_steps'][:1],terminal_polygon=1,
                prepared_node_count=2,prepared_node_bytes_hex=a['prepared_node_bytes_hex'][:176],cost=1.)
            result=build((r,a,g),compact)
            self.assertEqual([c['polygon'] for c in result['path_contexts']],[0,1,2])
            r['ready_event']['w10']+=1
            with self.assertRaisesRegex(ValueError,'endpoint_row_changed'):
                build((r,a,g),compact)

    def test_portal_must_have_exact_fields_and_endpoints(self):
        for patch in ({'destination':0},{'polygon':1},{'extra':0}):
            for compact in (False,True):
                r,a,g=fixture()
                a['portal_steps'][0].update(patch)
                with self.assertRaisesRegex(ValueError,'portal topology'):
                    build((r,a,g),compact)

    def test_address_overflow(self):
        for compact in (False,True):
            r,a,g=fixture()
            with self.assertRaises(ValueError):plan.build_plan(r,a,g,0xfffffff0,r['map_generation'],compact=compact)

    def test_fresh_gen_still_required(self):
        values=fixture()
        for compact in (False,True):
            value=build(values,compact);reader=Reader(values[0]);struct.pack_into('<I',reader.table,8,999)
            with self.assertRaisesRegex(ValueError,'generation changed'):
                backend.pack_plan(value,values[0],reader,BASE,0,helper=plan)

    def test_capacity_rejection_keeps_exact_evidence(self):
        # More unique owned corners than the fixed packet can represent.
        values=fixture(100,20)
        for compact in (False,True):
            value=build(values,compact)
            r=values[0];r['pending_registration']=dict(held=True,generation=dict(start_pointer=0x88000000,goal_pointer=0x88000080))
            with self.assertRaises(mailbox.PacketCapacityError) as caught:
                mailbox.pack_plan(value,r,Reader(r),BASE,0)
            evidence=caught.exception.evidence
            self.assertGreater(evidence['actual'],evidence['limit'])


if __name__=='__main__':unittest.main()
