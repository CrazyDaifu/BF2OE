"""Fresh GEN plus owned preparation costs; original owner validates actuals."""
import ctypes
from functools import lru_cache
from pathlib import Path
import struct
import time
import importlib.util

HERE=Path(__file__).resolve().parent
_READ=ctypes.CFUNCTYPE(ctypes.c_int,ctypes.c_uint32,ctypes.c_uint32,ctypes.c_void_p)
_LIB=None
_METRICS=dict(pack_calls=0,pack_succeeded=0,native_call_ns=0,seed_encode_ns=0,binary_span_seed_calls=0,reader_calls=0,reader_bytes=0,reader_callback_ns=0,validation_words=0,encoded_check_bytes=0,readability_callbacks=0,virtual_query_ex_calls=0,cost_batch_read_calls=0,cost_batch_read_bytes=0,query_handle_open_calls=0,query_handle_close_calls=0,query_identity_api_calls=0,generation_read_calls=0,generation_read_bytes=0,cost_object_read_calls=0,cost_object_read_bytes=0,cost_pointer_read_calls=0,cost_pointer_read_bytes=0,cost_record_read_calls=0,cost_record_read_bytes=0)

_spec=importlib.util.spec_from_file_location('_owned_cost_backend_descriptor',HERE/'cost_descriptor.py')
_descriptor=importlib.util.module_from_spec(_spec);_spec.loader.exec_module(_descriptor)


def close(reader):
    # No query handle is acquired by this component.
    del reader


def _library():
    global _LIB
    if _LIB is None:
        lib=ctypes.CDLL(str(HERE/'native_mailbox.dll'))
        lib.pack_mailbox.argtypes=[ctypes.c_char_p,ctypes.c_size_t,_READ,ctypes.c_void_p,ctypes.c_size_t,
            ctypes.POINTER(ctypes.c_uint64),ctypes.c_char_p,ctypes.c_size_t]
        lib.pack_mailbox.restype=ctypes.c_int;_LIB=lib
    return _LIB


@lru_cache(maxsize=8192)
def _span(address,hex_value):
    raw=bytes.fromhex(hex_value)
    if address%4 or len(raw)%4 or not 0x10000<=address or address+len(raw)>0x100000000:
        raise ValueError('unaligned validation word range')
    return struct.pack('<2I',address,len(raw))+raw

def _keys(values):
    # Non-integral and out-of-uint32 inputs cannot be represented in the seed.
    # Sorted/unique, pointer presence and region width remain native checks.
    if any(not isinstance(v,int) or not 0<=v<=0xffffffff for v in values):raise ValueError('invalid owned configuration key')
    return struct.pack('<'+'I'*len(values),*values)

def metrics():
    c=_span.cache_info()
    stage_calls=sum(_METRICS[k+'_read_calls'] for k in ('generation','cost_object','cost_pointer','cost_record'))
    stage_bytes=sum(_METRICS[k+'_read_bytes'] for k in ('generation','cost_object','cost_pointer','cost_record'))
    return dict(_METRICS,unclassified_read_calls=_METRICS['reader_calls']-stage_calls,
        unclassified_read_bytes=_METRICS['reader_bytes']-stage_bytes,
        geometry_read_calls=0,geometry_read_bytes=0,
        geometry_validation_phase='ORIGINAL_OWNER_PRE_ADOPTION_AND_HOST_POST_HARVEST',
        cost_validation_phase='OWNED_PREPARATION_ORIGINAL_OWNER_AND_HOST_CST1',
        span_seed_cache_hits=c.hits,span_seed_cache_misses=c.misses,span_seed_cache_entries=c.currsize)

def pack_buffer(plan,request,reader,allocation_base,slot_index,*,helper):
    _METRICS['pack_calls']+=1;start=time.perf_counter_ns()
    if not 0<=slot_index<8:raise ValueError('invalid slot index')
    echo=plan['request_echo'];desc=plan['map_descriptor'];ready=request['ready_event']
    numeric='_numeric_node_bytes' in plan
    compact=numeric or '_canonical_node_bytes' in plan
    raw=plan['_numeric_node_bytes'] if numeric else plan['_canonical_node_bytes'] if compact else bytes.fromhex(plan['node_bytes_hex'])
    path=plan['polygon_path'];costs=plan['full_cost_bits']
    owned=(_descriptor.seed_descriptor if compact else _descriptor.freeze)(plan.get('owned_cost_descriptor'),echo['cost_object'],costs)
    if '_validation_span_seed' in plan:
        span_count,span_blob=plan['_validation_span_seed']
        _METRICS['binary_span_seed_calls']+=1
    elif hasattr(helper,'validation_span_seed'):
        span_count,span_blob=helper.validation_span_seed(plan)
        _METRICS['binary_span_seed_calls']+=1
    else:
        # Existing diagnostic helpers still expose the public span dictionary API.
        spans=helper.validation_spans(plan)['spans'];span_count=len(spans)
        span_blob=b''.join(_span(s['address'],s['expected_hex']) for s in spans)
    alt=echo['alternate_goals'];regions=echo['allowed_regions'];alt_blob=_keys(alt);region_blob=_keys(regions)
    cookie=(int(echo['request_id'])&0xffffffff) or 1
    words=[echo['resource'],ready['tid'],ready['sequence'],echo['owner'],echo['manager'],echo['tree'],echo['cost_object'],
        desc['counts']['polygons'],desc['pointers']['polygons'],desc['pointers']['neighbors'],plan['node_count'],plan['nodes_base'],
        plan['result_node'],allocation_base,slot_index,echo['start'],echo['goal'],echo['flag34'],echo['config2c'],echo['config30'],
        cookie,len(costs),len(alt),len(regions),span_count,len(raw),len(path),len(span_blob),*echo['xyz_bits']]
    if len(words)!=34:raise ValueError('invalid original XYZ')
    try:
        seed=struct.pack('<8s34I',b'NMCOST03' if numeric else b'NMCOST02' if compact else b'NMCOST01',*words)+(struct.pack('<d',plan['_worker_cost']) if compact else b'')+raw+struct.pack('<'+'I'*len(path),*path)+struct.pack('<'+'I'*len(costs),*costs)+struct.pack('<3I',owned['begin'],owned['end'],owned['capacity'])+struct.pack('<'+'I'*len(costs),*owned['record_pointers'])+alt_blob+region_blob+span_blob
    except struct.error as exc:raise ValueError('native mailbox seed integer bounds') from exc
    _METRICS['seed_encode_ns']+=time.perf_counter_ns()-start
    callback_error=[]
    @_READ
    def read(address,size,destination):
        began=time.perf_counter_ns();_METRICS['reader_calls']+=1;_METRICS['reader_bytes']+=size
        try:
            data=reader.read(address,size)
            if len(data)!=size:raise RuntimeError('short mailbox input read')
            ctypes.memmove(destination,data,size);return 1
        except BaseException as exc:
            callback_error.append(exc);return 0
        finally:_METRICS['reader_callback_ns']+=time.perf_counter_ns()-began
    output=ctypes.create_string_buffer(0x10000);error=ctypes.create_string_buffer(256);stats=(ctypes.c_uint64*15)()
    lib=_library();began=time.perf_counter_ns()
    ok=lib.pack_mailbox(seed,len(seed),read,output,len(output),stats,error,len(error))
    _METRICS['native_call_ns']+=time.perf_counter_ns()-began
    _METRICS['cost_batch_read_calls']+=stats[5];_METRICS['cost_batch_read_bytes']+=stats[6]
    for i,phase in enumerate(('generation','cost_object','cost_pointer','cost_record')):
        _METRICS[phase+'_read_calls']+=stats[7+i*2];_METRICS[phase+'_read_bytes']+=stats[8+i*2]
    if callback_error:raise callback_error[0]
    if not ok:raise ValueError(error.value.decode('utf-8'))
    _METRICS['pack_succeeded']+=1;_METRICS['validation_words']+=stats[2];_METRICS['encoded_check_bytes']+=stats[3]
    return output


# Keep the immutable packet API for direct callers. The mailbox uses the
# mutable buffer so it can finalize the descriptor before freezing once.
def pack_plan(plan,request,reader,allocation_base,slot_index,*,helper):
    return pack_buffer(plan,request,reader,allocation_base,slot_index,helper=helper).raw
