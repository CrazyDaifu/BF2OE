"""Cluster-only 64KiB mailbox; never writes a process."""
from pathlib import Path
import struct
import math
import payload
import importlib.util
_spec=importlib.util.spec_from_file_location('cluster_dynamic_overlay',Path(__file__).with_name('dynamic_overlay.py'))
overlay=importlib.util.module_from_spec(_spec);_spec.loader.exec_module(overlay)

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
 overlay_pointer=payload.OVERLAY_POINTER,overlay_size=payload.OVERLAY_SIZE)

def decode(data):
    if len(data)!=SIZE:raise ValueError('cluster slot size')
    d={k:struct.unpack_from('<I',data,o)[0] for k,o in FIELDS.items()}
    if d['output_count']>payload.MAX_NODES:raise ValueError('output proof capacity')
    d['output_words']=list(struct.unpack_from('<'+'I'*d['output_count'],data,OUTPUT))
    return d

def pack(request,answer,snapshot,reader,allocation,slot,cookie):
    if answer['status']!='found':raise ValueError('cluster worker did not find a route')
    for k in ('request_id','generation','start','goal','xyz_bits','selector','max_iterations','max_depth','input_revision'):
        if answer[k]!=request[k]:raise ValueError('cluster echo mismatch: '+k)
    nodes=answer['nodes'];count=len(nodes)
    if not 2<=count<=payload.MAX_NODES:raise ValueError('cluster path node capacity')
    if [n['cluster'] for n in nodes]!=answer['cluster_path'] or nodes[0]['cluster']!=request['start'] or nodes[-1]['cluster']!=request['goal']:
        raise ValueError('cluster path endpoints')
    if len({n['cluster'] for n in nodes})!=count:raise ValueError('cluster cycle')
    base=allocation+payload.SLOTS+slot*SIZE;out=bytearray(SIZE)
    values=dict(cookie=cookie,resource=request['resource'],tid=request['tid'],ready_sequence=request['ready_sequence'],
        owner=request['owner'],manager=request['manager'],graph=request['graph'],tree=request['tree'],cost_object=0,
        selector=request['selector'],node_count=count,start=request['start'],goal=request['goal'],
        tail=base+NODES+(count-1)*28,start_pointer=request['start_pointer'],goal_pointer=request['goal_pointer'],
        input_revision=request['input_revision'],check_format=payload.CHECK_FORMAT,
        overlay_address=overlay.address(allocation,request['ready_sequence']),
        overlay_pointer=snapshot['entry']['pointers']['clusters'],overlay_size=snapshot['entry']['counts']['clusters'])
    enabled=request['enabled_overlay']
    if (type(request['input_revision']) is not int or not 1<=request['input_revision']<=0xFFFFFFFF or
            not isinstance(enabled,list) or len(enabled)!=values['overlay_size'] or
            not 1<=len(enabled)<=payload.OVERLAY_MAX or any(type(x) is not int or x not in (0,1) for x in enabled)):
        raise ValueError('cluster enabled overlay revision/count/values')
    required={}
    def project(address,value,kind=0):
        key=(address,kind)
        if key in required and required[key]!=value:raise ValueError('conflicting validation projection')
        if kind and (address,0) in required and projection(required[address,0],kind)!=value:
            raise ValueError('conflicting exact/projected validation word')
        if not kind:
            for other in (payload.CHECK_LOW16,payload.CHECK_BOOL_BYTE2):
                if (address,other) in required and projection(value,other)!=required[address,other]:
                    raise ValueError('conflicting exact/projected validation word')
        required[key]=value
    def words(address,raw):
        if address%4 or len(raw)%4:raise ValueError('cluster required-word alignment')
        for offset in range(0,len(raw),4):
            value=struct.unpack_from('<I',raw,offset)[0]
            project(address+offset,value)
    e=snapshot['entry'];raw=snapshot['raw']
    for key,co,po in (('cluster_polygons',4,0),('clusters',12,8),('portals',16,20),('weights',40,44)):
        words(request['graph']+co,struct.pack('<I',e['counts'][key]));words(request['graph']+po,struct.pack('<I',e['pointers'][key]))
    readset=answer.get('read_indices')
    if readset is None:raise ValueError('worker read set missing')
    if 'enabled' not in readset:raise ValueError('worker enabled read set missing')
    for key,stride in (('clusters',16),('portals',20),('weights',4)):
        for index in readset[key]:
            if not 0<=index<e['counts'][key]:raise ValueError('worker read index outside owned array')
            pointer=e['pointers'][key]+index*stride;row=raw[key][index*stride:(index+1)*stride]
            if key=='clusters':
                words(pointer+8,row[8:12]);project(pointer+12,struct.unpack_from('<H',row,12)[0],payload.CHECK_LOW16)
            elif key=='portals':
                words(pointer,row[:12]);project(pointer+12,struct.unpack_from('<H',row,12)[0],payload.CHECK_LOW16);words(pointer+16,row[16:20])
            else:words(pointer,row)
    for index in readset['enabled']:
        if type(index) is not int or not 0<=index<len(enabled):raise ValueError('worker enabled read index outside owned overlay')
        project(e['pointers']['clusters']+index*16+12,enabled[index],payload.CHECK_BOOL_BYTE2)
    words(request['manager']+8,struct.pack('<6I',*request['xyz_bits']))
    words(request['resource']+8,struct.pack('<2I',request['max_iterations'],request['max_depth']))
    for ptr,cid in ((request['start_pointer'],request['start']),(request['goal_pointer'],request['goal'])):
        # Keep incoming portal in this word: D9910 ctor initializes it to FFFF.
        row=reader.read(ptr+20,4)
        if row is None or len(row)!=4:raise ValueError('cluster endpoint no longer readable')
        if struct.unpack_from('<H',row)[0]!=cid:raise ValueError('cluster endpoint identity changed')
        words(ptr+20,row)
    if len(required)>payload.MAX_CHECKS:raise ValueError('cluster validation capacity')
    values['check_count']=len(required)
    checks=encode_checks(required)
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
        assert d['state']==4 and d['released']==1 and d['result_after']==0 and not d['proof_error'],d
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
    spans=[];first=None;previous=None;values=[];current_kind=None
    for (address,kind),value in sorted(required.items(),key=lambda item:(item[0][1],item[0][0])):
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
