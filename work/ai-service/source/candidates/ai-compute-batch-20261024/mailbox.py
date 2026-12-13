"""Cluster-only 64KiB mailbox; never writes a process."""
from pathlib import Path
import struct
import math
import payload

SIZE=payload.SLOT_STRIDE
NODES,OUTPUT=payload.NODES,payload.OUTPUT
FIELDS=dict(state=0,cookie=4,resource=8,tid=12,ready_sequence=16,owner=20,manager=24,
 graph=28,tree=32,cost_object=36,selector=40,node_count=44,start=48,goal=52,
 check_count=56,check_bytes=88,tail=60,start_pointer=64,goal_pointer=68,adopted=72,consumed=76,
 released=80,reject_reason=84,output_pointer=96,pre_begin=100,pre_end=104,pre_cap=108,
 output_count=112,proof_error=116,pre_sp=120,armed=124,result_after=128,scratch_after=132)

def decode(data):
    if len(data)!=SIZE:raise ValueError('cluster slot size')
    d={k:struct.unpack_from('<I',data,o)[0] for k,o in FIELDS.items()}
    if d['output_count']>payload.MAX_NODES:raise ValueError('output proof capacity')
    d['output_words']=list(struct.unpack_from('<'+'I'*d['output_count'],data,OUTPUT))
    return d

def pack(request,answer,snapshot,reader,allocation,slot,cookie):
    if answer['status']!='found':raise ValueError('cluster worker did not find a route')
    for k in ('request_id','generation','start','goal','xyz_bits','selector','max_iterations','max_depth'):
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
        tail=base+NODES+(count-1)*28,start_pointer=request['start_pointer'],goal_pointer=request['goal_pointer'])
    required={}
    def words(address,raw):
        if address%4 or len(raw)%4:raise ValueError('cluster required-word alignment')
        for offset in range(0,len(raw),4):
            value=struct.unpack_from('<I',raw,offset)[0]
            if address+offset in required and required[address+offset]!=value:raise ValueError('conflicting validation word')
            required[address+offset]=value
    e=snapshot['entry'];raw=snapshot['raw']
    for key,co,po in (('cluster_polygons',4,0),('clusters',12,8),('portals',16,20),('weights',40,44)):
        words(request['graph']+co,struct.pack('<I',e['counts'][key]));words(request['graph']+po,struct.pack('<I',e['pointers'][key]))
    readset=answer.get('read_indices')
    if readset is None:raise ValueError('worker read set missing')
    for key,stride in (('clusters',16),('portals',20),('weights',4)):
        for index in readset[key]:
            if not 0<=index<e['counts'][key]:raise ValueError('worker read index outside owned array')
            words(e['pointers'][key]+index*stride,raw[key][index*stride:(index+1)*stride])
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
    if d['adopted']:
        assert d['state']==4 and d['released']==1 and d['result_after']==0 and not d['proof_error'],d
        if d['consumed']:assert d['output_words']==answer['node_words'] and d['output_count']==len(answer['nodes']),d
    else:assert d['state']==5,d
    return d


def encode_checks(required):
    if not 1<=len(required)<=payload.MAX_CHECKS:raise ValueError('cluster validation word capacity')
    spans=[];first=None;previous=None;values=[]
    for address,value in sorted(required.items()):
        if address%4 or not 0x10000<=address<=0xFFFFFFFC or not 0<=value<=0xFFFFFFFF:
            raise ValueError('cluster validation word bounds')
        if previous is not None and address!=previous+4:
            spans.append(struct.pack('<II',first,len(values))+struct.pack('<'+'I'*len(values),*values));values=[];first=None
        if first is None:first=address
        values.append(value);previous=address
    if values:spans.append(struct.pack('<II',first,len(values))+struct.pack('<'+'I'*len(values),*values))
    data=b''.join(spans)
    if len(data)>payload.CHECK_BYTES:raise ValueError('cluster validation byte capacity')
    return data


def decode_checks(packet):
    total,size=struct.unpack_from('<I',packet,56)[0],struct.unpack_from('<I',packet,88)[0]
    if not 1<=total<=payload.MAX_CHECKS or not 12<=size<=payload.CHECK_BYTES or size%4:
        raise ValueError('compact cluster validation header')
    end=256+size;cursor=256;words=[]
    while cursor<end:
        if end-cursor<12:raise ValueError('compact cluster truncated block')
        address,count=struct.unpack_from('<II',packet,cursor);cursor+=8
        if not count or count>total-len(words) or count>(end-cursor)//4 or address%4 or not 0x10000<=address or address+count*4>0x100000000:
            raise ValueError('compact cluster range bounds')
        words.extend((address+i*4,struct.unpack_from('<I',packet,cursor+i*4)[0]) for i in range(count));cursor+=count*4
    if cursor!=end or len(words)!=total:raise ValueError('compact cluster word count')
    return words
