"""Cluster-only 64KiB mailbox; never writes a process."""
from pathlib import Path
import struct
import math
import payload
import importlib.util
_spec=importlib.util.spec_from_file_location('cluster_dynamic_overlay',Path(__file__).with_name('dynamic_overlay.py'))
overlay=importlib.util.module_from_spec(_spec);_spec.loader.exec_module(overlay)

_native_spec=importlib.util.spec_from_file_location('cluster_owned_checks',Path(__file__).with_name('native_checks.py'))
_native_checks=importlib.util.module_from_spec(_native_spec);_native_spec.loader.exec_module(_native_checks)

SIZE=payload.SLOT_STRIDE
NODES,OUTPUT=payload.NODES,payload.OUTPUT
FIELDS=dict(state=0,cookie=4,resource=8,tid=12,ready_sequence=16,owner=20,manager=24,
 graph=28,tree=32,cost_object=36,selector=40,node_count=44,start=48,goal=52,
 check_count=56,check_bytes=88,tail=60,start_pointer=64,goal_pointer=68,adopted=72,consumed=76,
 released=80,reject_reason=84,output_pointer=96,pre_begin=100,pre_end=104,pre_cap=108,
 output_count=112,proof_error=116,pre_sp=120,armed=124,result_after=128,scratch_after=132,
 input_revision=payload.INPUT_REVISION,check_format=payload.CHECK_FORMAT_OFFSET,
 reject_stage=payload.REJECT_STAGE,reject_address=payload.REJECT_ADDRESS,
 reject_expected=payload.REJECT_EXPECTED,reject_actual=payload.REJECT_ACTUAL,
 overlay_address=payload.OVERLAY_ADDRESS,refresh_revision=payload.REFRESH_REVISION,
 overlay_pointer=payload.OVERLAY_POINTER,overlay_size=payload.OVERLAY_SIZE,
 result_kind=payload.RESULT_KIND,terminal_status=payload.TERMINAL_STATUS,
 terminal_observed_raw=payload.TERMINAL_OBSERVED_RAW,terminal_consumed=payload.TERMINAL_CONSUMED,
 result_before=payload.RESULT_BEFORE,release_return_pc=payload.RELEASE_RETURN_PC)

def decode(data):
    if len(data)!=SIZE:raise ValueError('cluster slot size')
    d={k:struct.unpack_from('<I',data,o)[0] for k,o in FIELDS.items()}
    if d['output_count']>payload.MAX_NODES:raise ValueError('output proof capacity')
    d['output_words']=list(struct.unpack_from('<'+'I'*d['output_count'],data,OUTPUT))
    return d

def pack(request,answer,snapshot,reader,allocation,slot,cookie):
    terminal=answer['status']=='disabled_goal'
    if answer['status'] not in ('found','disabled_goal'):raise ValueError('unsupported cluster worker result')
    for k in ('request_id','generation','start','goal','xyz_bits','selector','max_iterations','max_depth','input_revision'):
        if answer[k]!=request[k]:raise ValueError('cluster echo mismatch: '+k)
    nodes=answer['nodes'];count=len(nodes)
    if terminal:
        if nodes or answer['cluster_path'] or answer['incoming_portals'] or answer['node_words']:
            raise ValueError('disabled goal terminal must have no successful path')
        if request['start']==request['goal']:raise ValueError('same-cluster goal cannot be disabled terminal')
    else:
        if not 2<=count<=payload.MAX_NODES:raise ValueError('cluster path node capacity')
        if [n['cluster'] for n in nodes]!=answer['cluster_path'] or nodes[0]['cluster']!=request['start'] or nodes[-1]['cluster']!=request['goal']:
            raise ValueError('cluster path endpoints')
        if len({n['cluster'] for n in nodes})!=count:raise ValueError('cluster cycle')
    base=allocation+payload.SLOTS+slot*SIZE;out=bytearray(SIZE)
    values=dict(cookie=cookie,resource=request['resource'],tid=request['tid'],ready_sequence=request['ready_sequence'],
        owner=request['owner'],manager=request['manager'],graph=request['graph'],tree=request['tree'],cost_object=0,
        selector=request['selector'],node_count=count,start=request['start'],goal=request['goal'],
        tail=0 if terminal else base+NODES+(count-1)*28,start_pointer=request['start_pointer'],goal_pointer=request['goal_pointer'],
        result_kind=int(terminal),terminal_status=3 if terminal else 2,
        input_revision=request['input_revision'],check_format=payload.CHECK_FORMAT,
        overlay_address=overlay.address(allocation,request['ready_sequence']),
        overlay_pointer=snapshot['entry']['pointers']['clusters'],overlay_size=snapshot['entry']['counts']['clusters'])
    enabled=request['enabled_overlay']
    if (type(request['input_revision']) is not int or not 1<=request['input_revision']<=0xFFFFFFFF or
            not isinstance(enabled,list) or len(enabled)!=values['overlay_size'] or
            not 1<=len(enabled)<=payload.OVERLAY_MAX or any(type(x) is not int or x not in (0,1) for x in enabled)):
        raise ValueError('cluster enabled overlay revision/count/values')
    if not 0<=request['start']<len(enabled) or not 0<=request['goal']<len(enabled):raise ValueError('cluster terminal endpoint bounds')
    if terminal and enabled[request['goal']]!=0:raise ValueError('disabled goal terminal requires owned goal false')
    e=snapshot['entry'];extra=[]
    for key,co,po in (('cluster_polygons',4,0),('clusters',12,8),('portals',16,20),('weights',40,44)):
        extra.extend(((request['graph']+co,e['counts'][key]),(request['graph']+po,e['pointers'][key])))
    extra.extend((request['manager']+8+i*4,value) for i,value in enumerate(request['xyz_bits']))
    extra.extend(((request['resource']+8,request['max_iterations']),(request['resource']+12,request['max_depth'])))
    for ptr,cid in ((request['start_pointer'],request['start']),(request['goal_pointer'],request['goal'])):
        row=reader.read(ptr+20,4)
        if row is None or len(row)!=4:raise ValueError('cluster endpoint no longer readable')
        value=struct.unpack('<I',row)[0]
        if value&65535!=cid:raise ValueError('cluster endpoint identity changed')
        extra.append((ptr+20,value))
    values['check_count'],checks=_native_checks.build(request,answer,snapshot,extra)
    values['check_bytes']=len(checks)
    for k,v in values.items():struct.pack_into('<I',out,FIELDS[k],v)
    out[256:256+len(checks)]=checks
    for i,n in enumerate(nodes):
        if not 0<=n['cluster']<=65535 or not 0<=n['incoming']<=65535 or not all(math.isfinite(n[k]) for k in ('g','f')):raise ValueError('invalid cluster result node')
        struct.pack_into('<IIIffHHI',out,NODES+i*28,0,0,base+NODES+(i-1)*28 if i else 0,n['g'],n['f'],n['cluster'],n['incoming'],n['depth'])
    return bytes(out)

def verify(proof,answer):
    d=decode(proof)
    assert d['check_format']==payload.CHECK_FORMAT and d['input_revision']==answer['input_revision'],d
    if d['adopted']:
        assert d['state']==4 and d['released']==1 and not d['proof_error'],d
        if d['result_kind']==1:
            assert answer['status']=='disabled_goal' and d['terminal_status']==3,d
            assert d['node_count']==d['tail']==d['consumed']==d['output_count']==0,d
            assert d['result_after']==d['result_before'],d
        else:
            assert d['result_kind']==0 and d['terminal_status']==2 and d['result_after']==0,d
            if d['consumed']:assert d['output_words']==answer['node_words'] and d['output_count']==len(answer['nodes']),d
    else:assert d['state']==5,d
    return d


def projection(value,kind):
    if kind==0:return value
    if kind==payload.CHECK_LOW16:return value&65535
    if kind==payload.CHECK_BOOL_BYTE2:return int(bool((value>>16)&255))
    raise ValueError('cluster projection kind')


def encode_checks(required):
    if not 1<=len(required)<=payload.MAX_CHECKS:raise ValueError('cluster validation word capacity')
    buckets={0:[],payload.CHECK_LOW16:[],payload.CHECK_BOOL_BYTE2:[]}
    for (address,kind),value in required.items():
        if kind not in buckets:
            # Preserve the original rejection path for unknown/mixed kinds.
            ordered=[(a,k,v) for (a,k),v in sorted(required.items(),key=lambda item:(item[0][1],item[0][0]))]
            break
        # Keep the original kind object; equal float/int keys must not become
        # an accepted integer projection through bucket normalization.
        buckets[kind].append((address,kind,value))
    else:
        ordered=[]
        for bucket in buckets.values():ordered.extend(sorted(bucket))
    spans=[];first=None;previous=None;values=[];current_kind=None
    for address,kind,value in ordered:
        if address%4 or not 0x10000<=address<=0xFFFFFFFC or not 0<=value<=0xFFFFFFFF:
            raise ValueError('cluster validation word bounds')
        if kind not in (0,payload.CHECK_LOW16,payload.CHECK_BOOL_BYTE2):raise ValueError('cluster projection kind')
        if (kind==payload.CHECK_LOW16 and value>65535) or (kind==payload.CHECK_BOOL_BYTE2 and value>1):
            raise ValueError('cluster projected expected value')
        if previous is not None and (address!=previous+4 or kind!=current_kind):
            spans.append(struct.pack('<II',first,len(values)|current_kind)+struct.pack('<'+'I'*len(values),*values));values=[];first=None
        if first is None:first=address
        values.append(value);previous=address;current_kind=kind
    if values:spans.append(struct.pack('<II',first,len(values)|current_kind)+struct.pack('<'+'I'*len(values),*values))
    data=b''.join(spans)
    if len(data)>payload.CHECK_BYTES:raise ValueError('cluster validation byte capacity')
    return data


def decode_checks(packet):
    if struct.unpack_from('<I',packet,payload.CHECK_FORMAT_OFFSET)[0]!=payload.CHECK_FORMAT:
        raise ValueError('cluster typed check format required')
    total,size=struct.unpack_from('<I',packet,56)[0],struct.unpack_from('<I',packet,88)[0]
    if not 1<=total<=payload.MAX_CHECKS or not 12<=size<=payload.CHECK_BYTES or size%4:
        raise ValueError('compact cluster validation header')
    end=256+size;cursor=256;words=[]
    while cursor<end:
        if end-cursor<12:raise ValueError('compact cluster truncated block')
        address,encoded=struct.unpack_from('<II',packet,cursor);cursor+=8
        kind=encoded&~payload.CHECK_COUNT_MASK;count=encoded&payload.CHECK_COUNT_MASK
        if kind not in (0,payload.CHECK_LOW16,payload.CHECK_BOOL_BYTE2):raise ValueError('cluster projection kind')
        if not count or count>total-len(words) or count>(end-cursor)//4 or address%4 or not 0x10000<=address or address+count*4>0x100000000:
            raise ValueError('compact cluster range bounds')
        for i in range(count):
            value=struct.unpack_from('<I',packet,cursor+i*4)[0]
            if (kind==payload.CHECK_LOW16 and value>65535) or (kind==payload.CHECK_BOOL_BYTE2 and value>1):raise ValueError('cluster projected expected value')
            words.append((address+i*4,kind,value))
        cursor+=count*4
    if cursor!=end or len(words)!=total:raise ValueError('compact cluster word count')
    return words
