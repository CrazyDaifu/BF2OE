"""Fresh GEN/cost packets and owner-produced readset proof validation."""
import importlib.util
import math
from pathlib import Path
import struct

_PLAN_HELPER = None
_spec=importlib.util.spec_from_file_location('native_mailbox_backend',Path(__file__).resolve().parent/'backend.py')
_backend=importlib.util.module_from_spec(_spec);_spec.loader.exec_module(_backend)


def _plan_helper():
    global _PLAN_HELPER
    if _PLAN_HELPER is None:
        spec=importlib.util.spec_from_file_location('_consumer_plan_spans',Path(__file__).resolve().parent.parent/'ai-native-plan-20261024/plan.py')
        module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
        _PLAN_HELPER=module
    return _PLAN_HELPER

SLOTS, SLOT_COUNT, SLOT_STRIDE = 0x410000, 8, 0x10000
SIZE, ALLOC_SIZE, NODES, NODE_STRIDE = 0x10000, 0x490000, 0x4400, 0x2C
MAILBOX = SLOTS

def slot_address(allocation_base, slot_index=0):
    if not 0 <= slot_index < SLOT_COUNT: raise ValueError("invalid slot index")
    return allocation_base + SLOTS + slot_index * SLOT_STRIDE
GENERATION, GEN_COUNT, GEN_STRIDE = 0xB000, 64, 32
WORDCHECKS, CHECK_CAPACITY, MAX_WORDCHECKS = 0x100, 0x4000, 4096
COSTS, MAX_COSTS, MAX_NODES = 0x4100, 64, 201
OUTPUT_ROWS = 0x6800
assert WORDCHECKS + CHECK_CAPACITY <= COSTS
assert COSTS + MAX_COSTS*8 <= NODES
assert NODES + MAX_NODES*NODE_STRIDE <= OUTPUT_ROWS
assert OUTPUT_ROWS + MAX_NODES*20 <= SIZE
EMPTY, WRITING, READY, ADOPTED, RETIRED, REJECTED = range(6)
ALT_KEYS, REGION_KEYS, MAX_CONFIG_KEYS = 0x8000, 0x8800, 512
FIELDS = dict(alternate_count=0xA8,region_count=0xB4,adoption_iteration=0xFC,check_bytes=0x7C,state=0,cookie=4,resource=8,tid=0xC,ready_sequence=0x10,owner=0x14,
 manager=0x18,tree=0x1C,cost_object=0x20,polygon_count=0x24,polygon_pointer=0x28,
 neighbor_pointer=0x2C,node_count=0x30,word_count=0x34,cost_count=0x38,flag34=0x3C,
 config2c=0x40,config30=0x44,result_node=0x48,cost_begin=0x4C,cost_end=0x50,
 start_pointer=0x54,goal_pointer=0x58,start=0x5C,goal=0x60,
 consume_post_count=0x80,output_path=0x84,output_row_count=0x88,output_cost_bits=0x8C,
 output_rows_begin=0x90,output_rows_end=0x94,release_owner=0x98,reject_reason=0x9C,
 adoption_attempts=0xA0,original_call_skips=0xA4,pre_sp=0xB8,pre_tid=0xBC,
 pre_armed=0xC0,adopt_committed=0xCC,result_after_release=0xD0,
 scratch_begin_after_release=0xD4,scratch_end_after_release=0xD8,release_count=0xDC,
 pre_output_begin=0xE0,pre_output_end=0xE4,pre_output_capacity=0xE8,proof_error=0xEC)
REASONS = {0:'none',1:'identity',2:'generation',3:'native_state',4:'configuration',
 5:'wordcheck',6:'full_cost',7:'node_bounds',8:'stopped',9:'release_identity',10:'retired_unused',11:'stale_generation'}


def _read(reader,address,size):
    data=reader.read(address,size)
    if len(data)!=size:raise RuntimeError('short mailbox input read')
    return data


def check_ranges(words):
    """Merge only exactly adjacent expected DWORDs; never read across a gap."""
    result=[];start=None;previous=None;values=[]
    for address,value in sorted(words.items()):
        if address%4 or not 0x10000<=address<=0xfffffffc or not 0<=value<=0xffffffff:
            raise ValueError('invalid validation word')
        if previous is not None and address!=previous+4:
            result.append((start,struct.pack('<'+'I'*len(values),*values)));values=[];start=None
        if start is None:start=address
        values.append(value);previous=address
    if values:result.append((start,struct.pack('<'+'I'*len(values),*values)))
    return result


def encode_checks(words):
    if not 1<=len(words)<=MAX_WORDCHECKS:raise ValueError('path validation word capacity')
    data=b''.join(struct.pack('<2I',address,len(blob)//4)+blob for address,blob in check_ranges(words))
    if len(data)>CHECK_CAPACITY:raise ValueError('path validation byte capacity')
    return data


def check_read_spans(words):
    """Batch required words inside a single mapped 4KiB page per RPM call.

    Gap bytes are read but are never included in the native comparison stream.
    A failed page read rejects the plan; no unverified values are accepted.
    """
    pages={}
    for address,value in sorted(words.items()):pages.setdefault(address>>12,[]).append((address,value))
    return [(items[0][0],items[-1][0]+4-items[0][0],items) for items in pages.values()]


def decode_checks(packet):
    size=struct.unpack_from('<I',packet,FIELDS['check_bytes'])[0]
    count=struct.unpack_from('<I',packet,FIELDS['word_count'])[0]
    if not 12<=size<=CHECK_CAPACITY or size%4 or not 1<=count<=MAX_WORDCHECKS:
        raise ValueError('invalid compact validation header')
    cursor=WORDCHECKS;end=cursor+size;words=[]
    while cursor<end:
        if end-cursor<12:raise ValueError('truncated compact range')
        address,n=struct.unpack_from('<2I',packet,cursor);cursor+=8
        if not n or n>count-len(words) or n>(end-cursor)//4 or address%4 or not 0x10000<=address or address+4*n>0x100000000:
            raise ValueError('invalid compact range bounds')
        words.extend((address+i*4,struct.unpack_from('<I',packet,cursor+i*4)[0]) for i in range(n))
        cursor+=4*n
    if cursor!=end or len(words)!=count:raise ValueError('compact word count mismatch')
    return words


def pack_plan(plan,request,reader,allocation_base,slot_index=0):
    packet=bytearray(_backend.pack_plan(plan,request,reader,allocation_base,slot_index,helper=_plan_helper()))
    packet[SNAPSHOT_DESCRIPTOR:SNAPSHOT_DESCRIPTOR+32]=_map_descriptor(plan)
    return bytes(packet)


SNAPSHOT_VALUES, SNAPSHOT_METADATA, SNAPSHOT_DESCRIPTOR = 0x9000,0xD000,0xD040
SNAPSHOT_MAGIC,SNAPSHOT_VERSION=0x3153524F,1 # ORS1
SNAPSHOT_FIELDS=('magic','version','word_count','complete','cookie','resource','tid','ready_sequence',
    'owner','manager','tree','check_bytes','fault_code','fault_address','fault_eip','status')
SNAPSHOT_STATUS={0:'incomplete',1:'complete',2:'word_mismatch',3:'guarded_read_fault',4:'unsafe_range',5:'descriptor_mismatch'}
_SNAPSHOT_METRICS=dict(snapshot_prepared=0,snapshot_proofs_seen=0,snapshot_adopted_verified=0,
    snapshot_words_verified=0,snapshot_not_adopted=0,snapshot_read_faults=0,snapshot_word_mismatches=0,
    snapshot_unsafe_readsets=0,snapshot_validation_rejections=0)


def _map_descriptor(plan):
    descriptor=plan['map_descriptor'];keys=('polygons','vertices','vertex_indices','neighbors')
    values=[descriptor['counts'][k] for k in keys]+[descriptor['pointers'][k] for k in keys]
    if any(type(v) is not int or not 0<=v<=0xffffffff for v in values):raise ValueError('snapshot map descriptor bounds')
    return struct.pack('<8I',*values)


def prepare(plan,request,packet):
    """Freeze expected data locally; never reads/writes a process or proof.

    Call immediately after pack_plan. This descriptor belongs only to that
    publication. It is not a cache, live content epoch, or source of actuals.
    """
    if not isinstance(packet,bytes) or len(packet)!=SIZE:raise ValueError('snapshot packet size/type')
    d=decode(packet);echo=plan['request_echo'];ready=request['ready_event']
    identity=dict(cookie=(echo['request_id']&0xffffffff) or 1,resource=echo['resource'],tid=ready['tid'],
        ready_sequence=ready['sequence'],owner=echo['owner'],manager=echo['manager'],tree=echo['tree'])
    if d['state']!=WRITING or d['adopt_committed'] or any(d[k]!=v for k,v in identity.items()):
        raise ValueError('snapshot packet request identity')
    descriptor=_map_descriptor(plan)
    if packet[SNAPSHOT_DESCRIPTOR:SNAPSHOT_DESCRIPTOR+32]!=descriptor:raise ValueError('snapshot input map descriptor')
    if any(packet[SNAPSHOT_VALUES:SNAPSHOT_DESCRIPTOR]) or any(packet[SNAPSHOT_DESCRIPTOR+32:]):
        raise ValueError('snapshot input evidence must be empty')
    expected={}
    def add(address,value):
        if address in expected and expected[address]!=value:raise ValueError('snapshot expected word conflict')
        expected[address]=value
    for span in _plan_helper().validation_spans(plan)['spans']:
        raw=bytes.fromhex(span['expected_hex'])
        if len(raw)%4:raise ValueError('snapshot plan span alignment')
        for i in range(0,len(raw),4):add(span['address']+i,struct.unpack_from('<I',raw,i)[0])
    for pointer,polygon,xyz in ((d['start_pointer'],echo['start'],echo['xyz_bits'][:3]),
            (d['goal_pointer'],echo['goal'],echo['xyz_bits'][3:])):
        add(pointer+0x10,polygon)
        for i,value in enumerate(xyz):add(pointer+0x20+i*4,value)
    ordered=tuple(sorted(expected.items()));actual=tuple(decode_checks(packet))
    if actual!=ordered:raise ValueError('snapshot packet differs from original plan checks')
    if tuple(d[k] for k in ('start','goal','flag34','config2c','config30'))!=tuple(echo[k] for k in ('start','goal','flag34','config2c','config30')):
        raise ValueError('snapshot packet original inputs changed')
    _SNAPSHOT_METRICS['snapshot_prepared']+=1
    return dict(schema='BF2_OWNER_READSET_EXPECTED_V1',request_id=echo['request_id'],identity=tuple(identity.items()),
        word_count=len(ordered),check_bytes=d['check_bytes'],words=ordered,
        stable_header=packet[4:0x80],checks=packet[WORDCHECKS:WORDCHECKS+d['check_bytes']],map_descriptor=descriptor)


def verify_snapshot(proof,prepared):
    """Validate actual values copied by the original owner in its final gate.

    Adoption requires complete owner evidence. Non-adopted results return
    diagnostic counts only, never a successful content-validation result.
    This function never synthesizes actuals or changes the persisted proof.
    """
    _SNAPSHOT_METRICS['snapshot_proofs_seen']+=1
    try:
        if prepared.get('schema')!='BF2_OWNER_READSET_EXPECTED_V1' or not isinstance(proof,bytes) or len(proof)!=SIZE:
            raise ValueError('snapshot proof/prepared contract')
        if proof[4:0x80]!=prepared['stable_header']:raise ValueError('snapshot immutable request header changed')
        if proof[WORDCHECKS:WORDCHECKS+prepared['check_bytes']]!=prepared['checks']:
            raise ValueError('snapshot ordered comparison stream changed')
        if proof[SNAPSHOT_DESCRIPTOR:SNAPSHOT_DESCRIPTOR+32]!=prepared['map_descriptor']:
            raise ValueError('snapshot map descriptor changed')
        metadata=dict(zip(SNAPSHOT_FIELDS,struct.unpack_from('<16I',proof,SNAPSHOT_METADATA)))
        first_bad,expected_bad,actual_bad,captured,seh_active=struct.unpack_from('<5I',proof,0xD060)
        adopted=bool(struct.unpack_from('<I',proof,FIELDS['adopt_committed'])[0])
        complete=metadata['complete'];status=metadata['status']
        if complete not in (0,1) or status not in SNAPSHOT_STATUS:raise ValueError('snapshot completion/status bounds')
        attempted=bool(metadata['magic'])
        if attempted:
            if (metadata['magic'],metadata['version'])!=(SNAPSHOT_MAGIC,SNAPSHOT_VERSION):raise ValueError('snapshot owner protocol changed')
            for key,value in prepared['identity']:
                if metadata[key]!=value:raise ValueError('snapshot owner identity changed: '+key)
            if metadata['word_count']!=prepared['word_count'] or metadata['check_bytes']!=prepared['check_bytes'] or captured>prepared['word_count']:
                raise ValueError('snapshot owner count changed')
        elif any(metadata.values()) or first_bad or expected_bad or actual_bad or captured or seh_active or any(proof[SNAPSHOT_VALUES:SNAPSHOT_METADATA]):
            raise ValueError('unbound snapshot contains owner evidence')
        if not adopted:
            if complete:raise ValueError('non-adopted result cannot claim complete snapshot')
            if status==1:raise ValueError('non-adopted result cannot claim successful snapshot status')
            if status==2 and (first_bad>=prepared['word_count'] or expected_bad!=prepared['words'][first_bad][1] or actual_bad==expected_bad):
                raise ValueError('snapshot mismatch diagnostic changed')
            if status==3 and (metadata['fault_code'] not in (0xC0000005,0xC0000006,0x80000001) or not metadata['fault_address'] or not metadata['fault_eip']):
                raise ValueError('snapshot guarded fault diagnostic changed')
            _SNAPSHOT_METRICS['snapshot_not_adopted']+=1
            _SNAPSHOT_METRICS['snapshot_read_faults']+=int(status==3)
            _SNAPSHOT_METRICS['snapshot_word_mismatches']+=int(status==2)
            _SNAPSHOT_METRICS['snapshot_unsafe_readsets']+=int(status in (4,5))
            return dict(schema='BF2_OWNER_READSET_VERIFICATION_V1',request_id=prepared['request_id'],
                adopted=False,verified=False,complete=False,attempted=attempted,status=SNAPSHOT_STATUS[status] if attempted else 'not_attempted',
                captured_count=captured,first_bad_index=first_bad,expected_bad=expected_bad,actual_bad=actual_bad,
                fault_code=metadata['fault_code'],fault_address=metadata['fault_address'],fault_eip=metadata['fault_eip'],seh_active=seh_active)
        if (metadata['magic'],metadata['version'],complete,status)!=(SNAPSHOT_MAGIC,SNAPSHOT_VERSION,1,1):
            raise ValueError('adopted snapshot is missing owner completion')
        if captured!=prepared['word_count']:
            raise ValueError('snapshot owner count changed')
        if metadata['fault_code'] or metadata['fault_address'] or metadata['fault_eip'] or seh_active or first_bad or expected_bad or actual_bad:
            raise ValueError('adopted snapshot contains active or faulted read')
        actual=struct.unpack_from('<'+'I'*prepared['word_count'],proof,SNAPSHOT_VALUES)
        if actual!=tuple(value for address,value in prepared['words']):raise ValueError('snapshot actual word differs from original plan')
        _SNAPSHOT_METRICS['snapshot_adopted_verified']+=1
        _SNAPSHOT_METRICS['snapshot_words_verified']+=len(actual)
        return dict(schema='BF2_OWNER_READSET_VERIFICATION_V1',request_id=prepared['request_id'],
            adopted=True,verified=True,complete=True,attempted=True,status='complete',word_count=len(actual),captured_count=captured,
            actual_bytes=len(actual)*4,geometry_remote_read_calls=0)
    except BaseException:
        _SNAPSHOT_METRICS['snapshot_validation_rejections']+=1
        raise


def metrics():
    return dict(_backend.metrics(),**_SNAPSHOT_METRICS)


def close(reader):
    return _backend.close(reader)


def decode(data):
    if len(data)!=SIZE:raise ValueError('mailbox decode needs 64 KiB')
    result={name:struct.unpack_from('<I',data,offset)[0] for name,offset in FIELDS.items()}
    result['state_name']=['empty','writing','ready','adopted_or_reserved','retired','rejected'][result['state']] if result['state']<=5 else 'invalid'
    result['reject_name']=REASONS.get(result['reject_reason'],'unknown')
    result['adopted_count']=int(bool(result['adopt_committed']))
    result['skip_count']=result['original_call_skips']
    n=result['output_row_count']
    if n>MAX_NODES:raise ValueError('invalid persistent output row count')
    result['output_rows']=[dict(polygon_id=v[0],previous_polygon_id=v[1],xyz_bits=list(v[2:]))
        for v in struct.iter_unpack('<5I',data[OUTPUT_ROWS:OUTPUT_ROWS+n*20])]
    return result
