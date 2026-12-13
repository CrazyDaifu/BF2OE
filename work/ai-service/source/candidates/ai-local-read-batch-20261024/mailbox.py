"""Immutable, one-shot V022 local path reply and persistent adoption proof."""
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
    return _backend.pack_plan(plan,request,reader,allocation_base,slot_index,helper=_plan_helper())


def metrics():
    return _backend.metrics()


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
