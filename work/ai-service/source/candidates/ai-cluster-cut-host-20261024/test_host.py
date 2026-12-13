"""Bounded host tests; no worker, process attachment, live reads or old oracle."""
import copy
import argparse
import hashlib
import importlib.util
import json
from pathlib import Path
import struct
import time

HERE=Path(__file__).resolve().parent
ROOT=HERE.parent.parent.parent
def load(name,path):
    spec=importlib.util.spec_from_file_location(name,path)
    module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module);return module
mailbox=load('_test_cut_mailbox',HERE/'mailbox.py')
qualification=load('_test_cut_qualification',HERE/'qualification.py')
checks=[];inputs={}
def source(path):
    p=ROOT/path;raw=p.read_bytes();inputs[str(path).replace('\\','/')]=hashlib.sha256(raw).hexdigest();return raw
def read(path):return json.loads(source(path).decode('utf-8-sig'))
def check(name,fn):
    detail=fn();checks.append(dict(name=name,passed=True,detail=detail))
def reject(fn):
    try:fn()
    except (ValueError,AssertionError,KeyError):return True
    raise AssertionError('invalid input accepted')

def model():
    rows=b''.join(struct.pack('<IIHHHBB',0,0,first,degree,0,1,0) for first,degree in ((0,1),(1,1),(2,0)))
    portals=b''.join(struct.pack('<fffHHI',0,0,0,dst,0,0) for dst in (1,0))
    entry=dict(graph=0x20000,tree=0x21000,counts=dict(clusters=3,portals=2,weights=0,cluster_polygons=3),
               pointers=dict(clusters=0x30000,portals=0x31000,weights=0,cluster_polygons=0x32000))
    r=dict(request_id=1,generation=1,start=0,goal=2,selector=0,max_iterations=0,max_depth=0xFFFFFFFF,
        xyz_bits=[0]*6,input_revision=1,enabled_overlay=[1,1,1],resource=0x22000,manager=0x23000,
        owner=4,tid=1,ready_sequence=3,start_pointer=0x24000,goal_pointer=0x24100,graph=0x20000,tree=0x21000)
    a={k:copy.deepcopy(r[k]) for k in ('request_id','generation','start','goal','selector','max_iterations','max_depth','xyz_bits','input_revision')}
    a.update(status='unreachable_cut',nodes=[],cluster_path=[],incoming_portals=[],node_words=[],
        cut_node_count=3,cut_member_count=2,cut_edge_count=2,cut_bitmap_hex='03',
        read_indices=dict(clusters=[],portals=[],weights=[],enabled=[]))
    return r,a,dict(entry=entry,raw=dict(clusters=rows,portals=portals,weights=b''))
class Reader:
    def __init__(self,r):self.r=r;self.calls=[]
    def read(self,address,size):
        self.calls.append((address,size))
        for p,cid in ((self.r['start_pointer'],self.r['start']),(self.r['goal_pointer'],self.r['goal'])):
            if (address,size)==(p+20,4):return struct.pack('<I',cid|0xFFFF0000)
        raise AssertionError('unexpected read')

def packet(r,a,s):return mailbox.pack(r,a,s,Reader(r),0x1000000,0,1)
def success_proof(p,a):
    p=bytearray(p);u=lambda name,value:struct.pack_into('<I',p,mailbox.FIELDS[name],value)
    for k,v in dict(state=4,adopted=1,released=1,terminal_consumed=1,terminal_observed_raw=3).items():u(k,v)
    d=mailbox.decode(p);w=[mailbox.layout.MAGIC,mailbox.layout.VERSION,1,1]+[d[k] for k in ('cookie','resource','tid','ready_sequence','owner','manager','graph','tree','input_revision')]
    w += [a['cut_member_count'],a['cut_edge_count'],0,a['cut_node_count'],a['cut_node_count'],0,0,0,4,0,0,0,0,0]+[0]*5
    assert len(w)==32;struct.pack_into('<32I',p,mailbox.layout.WITNESS,*w);return bytes(p)

def synthetic_success():
    r,a,s=model();reader=Reader(r);p=mailbox.pack(r,a,s,reader,0x1000000,0,1)
    assert len(reader.calls)==2 and len(mailbox.decode_checks(p))==18
    assert not any(p[mailbox.layout.WITNESS:mailbox.layout.WITNESS+128])
    proof=success_proof(p,a);d=mailbox.verify(proof,a)
    assert d['cut_witness']['verified'];return dict(minimal_words=18,endpoint_reader_calls=2,synthetic_witness=True)

def modifications():
    r,a,s=model()
    cases=[]
    for key,value in (('cut_node_count',8193),('cut_member_count',1),('cut_edge_count',3),('cut_edge_count',65537),('cut_bitmap_hex','83'),('cut_bitmap_hex','0300'),('cut_bitmap_hex','01'),('cut_bitmap_hex','07')):
        b=copy.deepcopy(a);b[key]=value;reject(lambda:mailbox.verify_cut_certificate(r,b,s));cases.append(key+':'+str(value))
    b=copy.deepcopy(a);b['nodes']=[{}];reject(lambda:mailbox.verify_cut_certificate(r,b,s));cases.append('nonempty_nodes')
    b=copy.deepcopy(r);b['enabled_overlay'][2]=0;reject(lambda:mailbox.verify_cut_certificate(b,a,s));cases.append('disabled_goal_wrong_kind')
    t=copy.deepcopy(s);raw=bytearray(t['raw']['portals']);struct.pack_into('<H',raw,12,2);t['raw']['portals']=bytes(raw)
    reject(lambda:mailbox.verify_cut_certificate(r,a,t));cases.append('reachable_goal_forgery')
    raw=bytearray(s['raw']['portals']);struct.pack_into('<H',raw,12,3);t['raw']['portals']=bytes(raw)
    reject(lambda:mailbox.verify_cut_certificate(r,a,t));cases.append('out_of_range_destination')
    t=copy.deepcopy(s);t['entry']['pointers']['clusters']=0xFFFFFFFC;reject(lambda:mailbox.verify_cut_certificate(r,a,t));cases.append('array_overflow')
    t=copy.deepcopy(s);raw=bytearray(t['raw']['clusters']);struct.pack_into('<HH',raw,8,2,1);t['raw']['clusters']=bytes(raw)
    reject(lambda:mailbox.verify_cut_certificate(r,a,t));cases.append('selected_span')
    return cases

def witness_modifications():
    r,a,s=model();p=success_proof(packet(r,a,s),a);cases=[]
    for offset,value in ((mailbox.layout.BITMAP,7),(mailbox.layout.BITMAP+1023,1),(mailbox.layout.DESCRIPTOR+12,1),
        (mailbox.layout.WITNESS+16,99),(mailbox.layout.WITNESS+8,0),(mailbox.layout.WITNESS+12,0),
        (mailbox.layout.WITNESS+13*4,1),(mailbox.layout.WITNESS+14*4,1),(mailbox.layout.WITNESS+16*4,2),
        (mailbox.layout.WITNESS+22*4,1),(mailbox.layout.WITNESS+27*4,1),(mailbox.FIELDS['terminal_consumed'],0),
        (mailbox.FIELDS['released'],0),(mailbox.FIELDS['adopted'],2)):
        b=bytearray(p);struct.pack_into('<I',b,offset,value);reject(lambda:mailbox.verify(bytes(b),a));cases.append(hex(offset))
    # A current safe closure can have different actual boundary structure.
    b=bytearray(p);struct.pack_into('<I',b,mailbox.layout.WITNESS+15*4,1);assert mailbox.verify(bytes(b),a)['cut_witness']['verified']
    return dict(rejections=cases,current_boundary_may_differ=True)

def rejected_witnesses():
    r,a,s=model();original=bytearray(packet(r,a,s));struct.pack_into('<I',original,0,5)
    assert mailbox.verify(bytes(original),a)['cut_witness']['status_name']=='not_attempted'
    for status,phase,reason in ((0,4,1),(2,1,20),(3,2,22),(4,2,23)):
        b=bytearray(success_proof(packet(r,a,s),a))
        for k,v in dict(state=5,adopted=0,released=0,terminal_consumed=0,terminal_observed_raw=0,reject_reason=reason).items():
            struct.pack_into('<I',b,mailbox.FIELDS[k],v)
        w=list(struct.unpack_from('<32I',b,mailbox.layout.WITNESS));w[2]=0;w[3]=status;w[21]=phase
        if status==4:w[18:21]=[0xC0000005,0x10000,0x123400]
        if status==3:w[14]=3 # live degree changed: valid rejection diagnostics may exceed expected edge_count.
        struct.pack_into('<32I',b,mailbox.layout.WITNESS,*w)
        d=mailbox.verify(bytes(b),a);assert not d['cut_witness']['verified']
    return dict(statuses=['not_attempted','incomplete','enabled_changed','invalid_cut','guarded_read_fault'])

def old_behaviors():
    r,a,s=model();r['goal']=1
    b={k:copy.deepcopy(r[k]) for k in ('request_id','generation','start','goal','selector','max_iterations','max_depth','xyz_bits','input_revision')}
    b.update(status='found',cluster_path=[0,1],incoming_portals=[65535,0],node_words=[0xFFFF0000,1],
        nodes=[dict(cluster=0,incoming=65535,g=0.,f=0.,depth=0),dict(cluster=1,incoming=0,g=0.,f=0.,depth=1)],
        read_indices=dict(clusters=[0,1],portals=[0,1],weights=[],enabled=[0,1]))
    p=packet(r,b,s);q=mailbox._legacy.pack(r,b,s,Reader(r),0x1000000,0,1);assert p==q
    r['goal']=2;r['enabled_overlay'][2]=0;b.update(goal=2,status='disabled_goal',cluster_path=[],incoming_portals=[],node_words=[],nodes=[],read_indices=dict(clusters=[],portals=[],weights=[],enabled=[]))
    p=packet(r,b,s);q=mailbox._legacy.pack(r,b,s,Reader(r),0x1000000,0,1);assert p==q
    return dict(found_bytes_equal=True,disabled_goal_bytes_equal=True)

def edge_zero_start_disabled():
    r,a,s=model();r['enabled_overlay'][0]=0;a.update(cut_member_count=1,cut_edge_count=0,cut_bitmap_hex='01')
    raw=bytearray(s['raw']['clusters']);struct.pack_into('<H',raw,10,0);s['raw']['clusters']=bytes(raw)
    assert mailbox.verify_cut_certificate(r,a,s)['edge_count']==0
    return True

def actual_1807():
    base=Path('temp/runs/ai-joint-material-20261024/1792811770665502800/round-2/cluster')
    rs=read(base/'formal/REQUESTS.json');r=next(r for r in rs if r['request_id']==1807)
    cases=read(Path('source/candidates/ai-worker-cluster-cut-20261024/fixture-results/1792812601514590900/REAL_CASES.json'))
    answer=next(a for a in cases['answers'] if a['request_id']==1807)
    e=read(base/'before/SNAPSHOT.json')['maps'][0]
    s=dict(entry=e,raw={key:source(base/'before'/e['files'][key]) for key in ('clusters','portals','weights')})
    c=mailbox.verify_cut_certificate(r,answer,s)
    assert (c['total_nodes'],c['member_count'],c['edge_count'])==(1959,1943,7633)
    reader=Reader(r);p=mailbox.pack(r,answer,s,reader,0x1000000,0,1807)
    assert len(mailbox.decode_checks(p))==18 and len(reader.calls)==2
    changed=copy.deepcopy(r);changed['enabled_overlay'][357]=1
    reject(lambda:mailbox.verify_cut_certificate(changed,answer,s))
    return {k:c[k] for k in ('total_nodes','member_count','edge_count','bitmap_bytes','owned_boundary_edges')}

def native_interop(folder):
    folder=folder.resolve();relative=folder.relative_to(ROOT.resolve())
    receipt=read(relative/'RESULT.json')
    assert receipt['passed']
    # Bind the actual native receipt to every file identity it records, without
    # executing its fixture or assuming a later source still matches it.
    for name,identity in receipt['identity'].items():
        assert hashlib.sha256(source(relative.parent.parent/name)).hexdigest()==identity
    def saved(name):return source(relative/name)
    def answer_from_packet(p):
        d=mailbox.decode(p);c=struct.unpack_from('<16I',p,mailbox.layout.DESCRIPTOR)
        words={a:v for a,k,v in mailbox.decode_checks(p)}
        answer=dict(status='unreachable_cut',request_id=1,generation=1,start=d['start'],goal=d['goal'],
            xyz_bits=[words[d['manager']+8+i*4] for i in range(6)],selector=d['selector'],
            max_iterations=words[d['resource']+8],max_depth=words[d['resource']+12],input_revision=d['input_revision'],
            nodes=[],cluster_path=[],incoming_portals=[],node_words=[],cut_node_count=c[2],cut_member_count=c[3],
            cut_edge_count=c[4],cut_bitmap_hex=p[mailbox.layout.BITMAP:mailbox.layout.BITMAP+c[5]].hex())
        return d,c,words,answer
    p=saved('normal_fp_5.bin');d,c,words,answer=answer_from_packet(p);data=saved('data.bin')
    # The fixture's owned data allocation is fixed at 0x20000000. Only saved
    # initial data is read here; this test never opens or changes a process.
    data_base=0x20000000
    r={k:d[k] for k in ('start','goal','selector','input_revision','resource','manager','owner','tid',
                       'ready_sequence','start_pointer','goal_pointer','graph','tree')}
    r.update({k:copy.deepcopy(answer[k]) for k in ('request_id','generation','xyz_bits','max_iterations','max_depth')})
    r['enabled_overlay']=[int(bool(data[c[6]-data_base+i*16+14])) for i in range(c[2])]
    e=dict(graph=r['graph'],tree=r['tree'],counts=dict(clusters=c[2],portals=c[8],
        cluster_polygons=words[d['graph']+4],weights=words[d['graph']+40]),pointers=dict(clusters=c[6],
        portals=c[7],cluster_polygons=words[d['graph']],weights=words[d['graph']+44]))
    raw={key:data[e['pointers'][key]-data_base:e['pointers'][key]-data_base+e['counts'][key]*stride]
         for key,stride in (('clusters',16),('portals',20),('weights',4))}
    class SavedReader:
        def read(self,address,size):
            assert size==4 and address in (r['start_pointer']+20,r['goal_pointer']+20)
            return struct.pack('<I',words[address])
    rebuilt=mailbox.pack(r,answer,dict(entry=e,raw=raw),SavedReader(),0x30000000,0,d['cookie'])
    assert rebuilt==p,'formal host packet differs from actual native fixture input'
    proof=saved('normal-release-proof.bin');verified=mailbox.verify(proof,answer)
    assert verified['cut_witness']['verified'] and verified['terminal_consumed']==verified['released']==1
    result=[dict(case='normal-release',status=verified['cut_witness']['status_name'],verified=True)]
    for name in ('enabled_boundary_reopened','new_edge_outside_cut','invalid_destination','portal_span_out_of_bounds',
                 'canceled_generation_before_adopt','old_generation_after_reuse','cluster_noaccess','portal_guard','portal_decommit'):
        _,_,_,answer=answer_from_packet(saved(name+'.bin'))
        verified=mailbox.verify(saved(name+'-proof.bin'),answer)
        assert not verified['adopted'] and not verified['cut_witness']['verified']
        result.append(dict(case=name,status=verified['cut_witness']['status_name'],verified=False))
    later=folder/'post_scan_original_typed_reject-proof.bin'
    assert later.is_file(),'actual later original typed rejection is required'
    name=later.name.removesuffix('-proof.bin')
    _,_,_,answer=answer_from_packet(saved(name+'.bin'))
    verified=mailbox.verify(saved(later.name),answer);w=verified['cut_witness']
    assert not verified['adopted'] and not w['verified'] and (w['phase'],w['status'],w['complete'])==(4,0,0)
    result.append(dict(case=name,status=w['status_name'],phase=4,verified=False))
    return dict(actual_private_x86_proofs=len(result),formal_packet_slot_stride_bytes_equal=mailbox.payload.SLOT_STRIDE,cases=result,
        fixture=str(relative).replace('\\','/'),scope='Actual private native proof interop, not a new native/game run.')

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--native-fixture',type=Path)
    args=parser.parse_args()
    check('synthetic_packet_and_witness',synthetic_success)
    check('owned_certificate_boundaries',modifications)
    check('actual_witness_mutation_boundaries',witness_modifications)
    check('rejected_witnesses_are_not_adoption',rejected_witnesses)
    check('old_found_and_disabled_goal_bytes',old_behaviors)
    check('edge_zero_and_disabled_start',edge_zero_start_disabled)
    check('saved_game_1807_and_enable357',actual_1807)
    if args.native_fixture:check('actual_native_proof_interop',lambda:native_interop(args.native_fixture))
    out=HERE/'fixture-results'/str(time.time_ns());out.mkdir(parents=True)
    result=dict(passed=True,actual_native_interop=bool(args.native_fixture),identity=qualification.identity(),inputs=inputs,checks=checks,
        scope='Pure host owned certificate and synthetic proof boundaries; saved actual worker1807 reply reused without worker/oracle rerun. No native/game acceptance.')
    (out/'RESULT.json').write_text(json.dumps(result,ensure_ascii=False,indent=2),encoding='utf-8')
    print(json.dumps(dict(results=str(out),passed=True,groups=len(checks))))

if __name__=='__main__':main()

