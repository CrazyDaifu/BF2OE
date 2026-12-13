"""JSON-safe, pathless cluster result -> exact owner-native return command."""
import importlib.util
from pathlib import Path
import struct

_spec=importlib.util.spec_from_file_location('_cluster_return_codegen',Path(__file__).resolve().parent.parent/'ai-cluster-cut-20261024/return_codegen.py')
ABI=importlib.util.module_from_spec(_spec);_spec.loader.exec_module(ABI)
IDENTITY=dict(cookie=4,resource=8,tid=12,ready_sequence=16,owner=20,manager=24,
              graph=28,tree=32,selector=40,start=48,goal=52,start_pointer=64,goal_pointer=68,
              input_revision=0x88,check_format=0x8C,result_kind=0xB0)


def eligible(answer):
    return (answer.get('status')=='disconnected'
        and all(answer.get(k)==[] for k in ('nodes','cluster_path','incoming_portals','node_words'))
        and all(answer.get(k)==0 for k in ('cut_node_count','cut_member_count','cut_edge_count'))
        and answer.get('cut_bitmap_hex')=='')


def pack(request,answer,size,cookie):
    if not eligible(answer):raise ValueError('cluster native return requires a pathless uncertified disconnected result')
    if not request.get('async_held') or request.get('retired') or request.get('native_returned'):
        raise ValueError('cluster native return requires active held request')
    for key in ('request_id','generation','start','goal','xyz_bits','selector','max_iterations','max_depth','input_revision'):
        if answer.get(key)!=request.get(key):raise ValueError('cluster native return echo '+key)
    values={key:request[key] for key in IDENTITY if key not in ('cookie','check_format','result_kind')}
    values.update(cookie=cookie,check_format=3,result_kind=ABI.KIND)
    out=bytearray(size)
    def uint(value):
        if type(value) is not int or not 0<=value<=0xFFFFFFFF:raise ValueError('cluster native return uint32')
        return value
    if type(request['request_id']) is not int or request['request_id']<=0 or not cookie:
        raise ValueError('cluster native return request/cookie')
    for key,value in values.items():struct.pack_into('<I',out,IDENTITY[key],uint(value))
    for key in ('resource','tid','ready_sequence','manager','graph','tree','start_pointer','goal_pointer','input_revision'):
        if not values[key]:raise ValueError('cluster native return zero '+key)
    if type(request['xyz_bits']) is not list or len(request['xyz_bits'])!=6:raise ValueError('cluster native return XYZ')
    struct.pack_into('<8I',out,ABI.XYZ,*map(uint,request['xyz_bits']),uint(request['max_iterations']),uint(request['max_depth']))
    struct.pack_into('<II',out,ABI.COMMAND,ABI.TAG,ABI.VERSION)
    return bytes(out)


def verify_header(header,packet,fields):
    if len(header)!=256 or len(packet)<256:raise ValueError('cluster native return header size')
    for start,end in ((4,0x48),(0x88,0x90),(0xA0,0xB8),(ABI.XYZ,0x100)):
        if header[start:end]!=packet[start:end]:raise ValueError('cluster native return immutable binding changed')
    d={name:struct.unpack_from('<I',header,offset)[0] for name,offset in fields.items()}
    if d['result_kind']!=ABI.KIND or d['state']!=5:raise ValueError('cluster native return result/state')
    if any(d[k] for k in ('adopted','consumed','released','terminal_consumed','node_count','tail','output_count','proof_error')):
        raise ValueError('cluster native return has adoption effects')
    if d['reject_reason'] not in (1,ABI.ACCEPTED,ABI.DUPLICATE):raise ValueError('cluster native return outcome')
    returned=d['reject_reason'] in (ABI.ACCEPTED,ABI.DUPLICATE)
    if returned and (d['result_after']!=d['result_before'] or (d['reject_reason']==ABI.ACCEPTED and d['terminal_observed_raw']!=1)):
        raise ValueError('cluster native return mutated native result/state')
    d.update(native_returned=returned,native_return_duplicate=d['reject_reason']==ABI.DUPLICATE,
             native_return_accepted=d['reject_reason']==ABI.ACCEPTED)
    return d
