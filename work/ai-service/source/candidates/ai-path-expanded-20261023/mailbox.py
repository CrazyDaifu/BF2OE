"""Immutable, one-shot V022 local path reply and persistent adoption proof."""
import importlib.util
import math
from pathlib import Path
import struct

_PLAN_HELPER = None


def _plan_helper():
    global _PLAN_HELPER
    if _PLAN_HELPER is None:
        spec=importlib.util.spec_from_file_location('_consumer_plan_spans',Path(__file__).resolve().parent/'plan.py')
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
    """Build 64 KiB; host owner reserves state1 and publishes state2 last.

    This validates only the selected owned path inputs; it is not a whole-map
    material epoch. The in-game consumer repeats every recorded comparison.
    """
    echo=plan['request_echo'];desc=plan['map_descriptor'];ready=request['ready_event']
    sequence=ready['sequence'];tid=ready['tid']
    table=_read(reader,allocation_base+GENERATION,GEN_COUNT*GEN_STRIDE)
    matches=[struct.unpack_from('<8I',table,i*GEN_STRIDE) for i in range(GEN_COUNT)
             if struct.unpack_from('<I',table,i*GEN_STRIDE)[0]==echo['resource']]
    if len(matches)!=1:raise ValueError('request generation slot unavailable')
    resource,got_tid,got_sequence,owner,startptr,goalptr,manager,_=matches[0]
    if (got_tid,got_sequence,owner,manager)!=(tid,sequence,echo['owner'],echo['manager']):
        raise ValueError('request generation changed before publication')
    count=plan['node_count'];raw=bytes.fromhex(plan['node_bytes_hex'])
    if not 2<=count<=MAX_NODES or len(raw)!=count*NODE_STRIDE:raise ValueError('adoption node count')
    expected_base=slot_address(allocation_base,slot_index)+NODES
    if plan['nodes_base']!=expected_base or plan['result_node']!=expected_base+(count-1)*NODE_STRIDE:
        raise ValueError('fake node allocation identity')
    for i in range(count):
        values=struct.unpack_from('<11I',raw,i*NODE_STRIDE)
        parent=0 if i==0 else expected_base+(i-1)*NODE_STRIDE
        if values[2]!=parent or values[3]!=parent or values[4]!=plan['polygon_path'][i]:raise ValueError('fake node chain')
        if values[7]!=i or not all(math.isfinite(struct.unpack('<f',struct.pack('<I',x))[0]) for x in values[5:7]+values[8:11]):raise ValueError('invalid fake node fields')
    spans=_plan_helper().validation_spans(plan)['spans']
    words={}
    def add(address,blob):
        if address%4 or len(blob)%4 or not 0x10000<=address or address+len(blob)>0x100000000:raise ValueError('unaligned validation word range')
        for i in range(0,len(blob),4):
            value=struct.unpack_from('<I',blob,i)[0]
            if address+i in words and words[address+i]!=value:raise ValueError('conflicting validation words')
            words[address+i]=value
    for span in spans:
        blob=bytes.fromhex(span['expected_hex'])
        add(span['address'],blob)
    for pointer,poly,xyz in ((startptr,echo['start'],echo['xyz_bits'][:3]),(goalptr,echo['goal'],echo['xyz_bits'][3:])):
        add(pointer+0x10,struct.pack('<I',poly));add(pointer+0x20,struct.pack('<3I',*xyz))
    checks=encode_checks(words)
    for address,size,items in check_read_spans(words):
        blob=_read(reader,address,size)
        if any(struct.unpack_from('<I',blob,key-address)[0]!=value for key,value in items):
            raise ValueError('current full path input changed')
    obj=_read(reader,echo['cost_object'],16);begin,end,capacity=struct.unpack_from('<3I',obj,4)
    cost_bits=plan['full_cost_bits'];cost_count=len(cost_bits)
    if not 1<=cost_count<=MAX_COSTS or begin%4 or end-begin!=cost_count*4 or not 0x10000<=begin<=end<=capacity:raise ValueError('full cost vector bounds')
    records=struct.unpack('<'+'I'*cost_count,_read(reader,begin,4*cost_count))
    for pointer,bits in zip(records,cost_bits):
        if not 0x10000<=pointer<=0xFFFFFFFC or _read(reader,pointer,4)!=struct.pack('<I',bits):raise ValueError('full cost record changed')
    if len(words)>MAX_WORDCHECKS:raise ValueError('path validation word capacity')
    packet=bytearray(SIZE)
    def setv(key,value):struct.pack_into('<I',packet,FIELDS[key],value&0xffffffff)
    values=dict(state=WRITING,cookie=(int(echo['request_id'])&0xffffffff) or 1,
      resource=resource,tid=tid,ready_sequence=sequence,owner=owner,manager=manager,
      tree=echo['tree'],cost_object=echo['cost_object'],polygon_count=desc['counts']['polygons'],
      polygon_pointer=desc['pointers']['polygons'],neighbor_pointer=desc['pointers']['neighbors'],
      node_count=count,word_count=len(words),check_bytes=len(checks),cost_count=cost_count,flag34=echo['flag34'],
      config2c=echo['config2c'],config30=echo['config30'],result_node=plan['result_node'],
      cost_begin=begin,cost_end=end,start_pointer=startptr,goal_pointer=goalptr,start=echo['start'],goal=echo['goal'])
    for field,offset,key,pointer in (('alternate_count',ALT_KEYS,'alternate_goals',echo['config2c']),('region_count',REGION_KEYS,'allowed_regions',echo['config30'])):
        keys=echo[key]
        if len(keys)>MAX_CONFIG_KEYS or keys!=sorted(set(keys)) or (not pointer and keys):raise ValueError('invalid owned configuration keys')
        if any(not isinstance(x,int) or not 0<=x<=(0xffff if key=='allowed_regions' else 0xffffffff) for x in keys):raise ValueError('invalid owned configuration key')
        values[field]=len(keys)
        if keys:struct.pack_into('<'+'I'*len(keys),packet,offset,*keys)
    for key,value in values.items():setv(key,value)
    struct.pack_into('<6I',packet,0x64,*echo['xyz_bits'])
    packet[WORDCHECKS:WORDCHECKS+len(checks)]=checks
    for i,(pointer,value) in enumerate(zip(records,cost_bits)):struct.pack_into('<2I',packet,COSTS+i*8,pointer,value)
    packet[NODES:NODES+len(raw)]=raw
    return bytes(packet)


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
