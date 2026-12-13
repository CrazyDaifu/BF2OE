"""Fresh GEN/cost packing; live geometry validation belongs to the owner."""
import ctypes
from functools import lru_cache
from pathlib import Path
import struct
import time
import weakref
from ctypes import wintypes as W

HERE=Path(__file__).resolve().parent
_READ=ctypes.CFUNCTYPE(ctypes.c_int,ctypes.c_uint32,ctypes.c_uint32,ctypes.c_void_p)
_READABLE=ctypes.CFUNCTYPE(ctypes.c_int,ctypes.c_uint32,ctypes.c_uint32)
_LIB=None
_QUERY_HANDLES=weakref.WeakKeyDictionary()
_METRICS=dict(pack_calls=0,pack_succeeded=0,native_call_ns=0,seed_encode_ns=0,reader_calls=0,reader_bytes=0,reader_callback_ns=0,validation_words=0,encoded_check_bytes=0,readability_callbacks=0,virtual_query_ex_calls=0,cost_batch_read_calls=0,cost_batch_read_bytes=0,query_handle_open_calls=0,query_handle_close_calls=0,query_identity_api_calls=0,generation_read_calls=0,generation_read_bytes=0,cost_object_read_calls=0,cost_object_read_bytes=0,cost_pointer_read_calls=0,cost_pointer_read_bytes=0,cost_record_read_calls=0,cost_record_read_bytes=0)

def _close_query(k,handle):
    _METRICS['query_handle_close_calls']+=1
    if not k.CloseHandle(handle):raise ctypes.WinError(ctypes.get_last_error())

class _MBI(ctypes.Structure):
    _fields_=[('BaseAddress',ctypes.c_void_p),('AllocationBase',ctypes.c_void_p),('AllocationProtect',W.DWORD),('PartitionId',W.WORD),('RegionSize',ctypes.c_size_t),('State',W.DWORD),('Protect',W.DWORD),('Type',W.DWORD)]

def _readable(reader,address,size):
    # Explicit fixture protocol: mapped-page knowledge in an owned byte model.
    # Live readers use VirtualQueryEx below, never inferred sparse/model pages.
    fixture=getattr(reader,'fixture_readable',None)
    if fixture is not None:return bool(fixture(address,size))
    owned=_QUERY_HANDLES.get(reader);handle=owned[0] if owned else None
    k=ctypes.WinDLL('kernel32',use_last_error=True)
    k.VirtualQueryEx.argtypes=[W.HANDLE,ctypes.c_void_p,ctypes.POINTER(_MBI),ctypes.c_size_t];k.VirtualQueryEx.restype=ctypes.c_size_t
    if handle is None:
        source=reader.handle
        if not source:raise RuntimeError('cost batch reader is closed')
        k.GetProcessId.argtypes=[W.HANDLE];k.GetProcessId.restype=W.DWORD
        k.OpenProcess.argtypes=[W.DWORD,W.BOOL,W.DWORD];k.OpenProcess.restype=W.HANDLE
        k.CloseHandle.argtypes=[W.HANDLE];k.CloseHandle.restype=W.BOOL
        k.GetProcessTimes.argtypes=[W.HANDLE]+[ctypes.POINTER(W.FILETIME)]*4;k.GetProcessTimes.restype=W.BOOL
        _METRICS['query_identity_api_calls']+=1
        pid=k.GetProcessId(source)
        if not pid:raise ctypes.WinError(ctypes.get_last_error())
        _METRICS['query_handle_open_calls']+=1
        handle=k.OpenProcess(0x400,False,pid)
        if not handle:raise ctypes.WinError(ctypes.get_last_error())
        try:
            def ticks(which):
                fields=[W.FILETIME() for _ in range(4)];_METRICS['query_identity_api_calls']+=1
                if not k.GetProcessTimes(which,*[ctypes.byref(v) for v in fields]):raise ctypes.WinError(ctypes.get_last_error())
                return fields[0].dwLowDateTime|(fields[0].dwHighDateTime<<32)
            source_created,query_created=ticks(source),ticks(handle)
            if source_created!=query_created or query_created!=reader.creation_ticks:raise ValueError('cost batch query process identity changed')
        except BaseException:_close_query(k,handle);raise
        cleanup=weakref.finalize(reader,_close_query,k,handle)
        _QUERY_HANDLES[reader]=(handle,cleanup)
    info=_MBI();_METRICS['virtual_query_ex_calls']+=1
    if k.VirtualQueryEx(handle,address,ctypes.byref(info),ctypes.sizeof(info))!=ctypes.sizeof(info):raise ctypes.WinError(ctypes.get_last_error())
    readable=info.Protect&0xff in (2,4,8,0x20,0x40,0x80)
    return info.State==0x1000 and readable and not info.Protect&0x100 and int(info.BaseAddress or 0)<=address and address+size<=int(info.BaseAddress or 0)+info.RegionSize

def close(reader):
    """Release only this component's optional read-only query handle."""
    owned=_QUERY_HANDLES.pop(reader,None)
    if owned:owned[1]()

def _library():
    global _LIB
    if _LIB is None:
        lib=ctypes.CDLL(str(HERE/'native_mailbox.dll'))
        lib.pack_mailbox.argtypes=[ctypes.c_char_p,ctypes.c_size_t,_READ,_READABLE,ctypes.c_void_p,ctypes.c_size_t,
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
        span_seed_cache_hits=c.hits,span_seed_cache_misses=c.misses,span_seed_cache_entries=c.currsize)

def pack_plan(plan,request,reader,allocation_base,slot_index,*,helper):
    _METRICS['pack_calls']+=1;start=time.perf_counter_ns()
    if not 0<=slot_index<8:raise ValueError('invalid slot index')
    echo=plan['request_echo'];desc=plan['map_descriptor'];ready=request['ready_event']
    raw=bytes.fromhex(plan['node_bytes_hex']);path=plan['polygon_path'];costs=plan['full_cost_bits']
    spans=helper.validation_spans(plan)['spans'];span_blob=b''.join(_span(s['address'],s['expected_hex']) for s in spans)
    alt=echo['alternate_goals'];regions=echo['allowed_regions'];alt_blob=_keys(alt);region_blob=_keys(regions)
    cookie=(int(echo['request_id'])&0xffffffff) or 1
    words=[echo['resource'],ready['tid'],ready['sequence'],echo['owner'],echo['manager'],echo['tree'],echo['cost_object'],
        desc['counts']['polygons'],desc['pointers']['polygons'],desc['pointers']['neighbors'],plan['node_count'],plan['nodes_base'],
        plan['result_node'],allocation_base,slot_index,echo['start'],echo['goal'],echo['flag34'],echo['config2c'],echo['config30'],
        cookie,len(costs),len(alt),len(regions),len(spans),len(raw),len(path),len(span_blob),*echo['xyz_bits']]
    if len(words)!=34:raise ValueError('invalid original XYZ')
    try:
        seed=struct.pack('<8s34I',b'NMPACK01',*words)+raw+struct.pack('<'+'I'*len(path),*path)+struct.pack('<'+'I'*len(costs),*costs)+alt_blob+region_blob+span_blob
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
    @_READABLE
    def readable(address,size):
        _METRICS['readability_callbacks']+=1
        try:return int(_readable(reader,address,size))
        except BaseException as exc:callback_error.append(exc);return 0
    output=ctypes.create_string_buffer(0x10000);error=ctypes.create_string_buffer(256);stats=(ctypes.c_uint64*15)()
    lib=_library();began=time.perf_counter_ns()
    ok=lib.pack_mailbox(seed,len(seed),read,readable,output,len(output),stats,error,len(error))
    _METRICS['native_call_ns']+=time.perf_counter_ns()-began
    _METRICS['cost_batch_read_calls']+=stats[5];_METRICS['cost_batch_read_bytes']+=stats[6]
    for i,phase in enumerate(('generation','cost_object','cost_pointer','cost_record')):
        _METRICS[phase+'_read_calls']+=stats[7+i*2];_METRICS[phase+'_read_bytes']+=stats[8+i*2]
    if callback_error:raise callback_error[0]
    if not ok:raise ValueError(error.value.decode('utf-8'))
    _METRICS['pack_succeeded']+=1;_METRICS['validation_words']+=stats[2];_METRICS['encoded_check_bytes']+=stats[3]
    return output.raw
