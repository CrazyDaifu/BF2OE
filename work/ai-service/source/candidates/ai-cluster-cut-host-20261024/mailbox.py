"""Found/disabled-goal legacy packets plus independently checked CUT1 terminals."""
import importlib.util
from pathlib import Path
import struct
import sys

HERE=Path(__file__).resolve().parent
def _load(name,path):
    spec=importlib.util.spec_from_file_location(name,path)
    module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module);return module

payload=_load('_cut_host_owner_payload',HERE.parent/'ai-cluster-cut-20261024/payload.py')
_prior=sys.modules.get('payload');sys.modules['payload']=payload
try:_legacy=_load('_cut_host_legacy_mailbox',HERE.parent/'ai-cluster-goal-terminal-20261024/mailbox.py')
finally:
    if _prior is None:sys.modules.pop('payload',None)
    else:sys.modules['payload']=_prior
certificate=_load('_cut_host_certificate',HERE/'cut_certificate.py')
native_return=_load('_cut_host_native_return',HERE/'return_mailbox.py')
layout=certificate.layout
overlay=_legacy.overlay
SIZE,NODES,OUTPUT,FIELDS=_legacy.SIZE,_legacy.NODES,_legacy.OUTPUT,_legacy.FIELDS
projection,encode_checks,decode_checks=_legacy.projection,_legacy.encode_checks,_legacy.decode_checks
verify_cut_certificate=certificate.verify

def pack(request,answer,snapshot,reader,allocation,slot,cookie):
    if answer.get('status')=='disconnected':
        if type(slot) is not int or not 0<=slot<payload.SLOT_COUNT:raise ValueError('return slot bounds')
        return native_return.pack(request,answer,SIZE,cookie)
    if answer.get('status')!='unreachable_cut':return _legacy.pack(request,answer,snapshot,reader,allocation,slot,cookie)
    c=verify_cut_certificate(request,answer,snapshot)
    if type(slot) is not int or not 0<=slot<payload.SLOT_COUNT:raise ValueError('cut slot bounds')
    if type(cookie) is not int or not 0<cookie<=0xFFFFFFFF:raise ValueError('cut cookie bounds')
    out=bytearray(SIZE);e=snapshot['entry'];required={}
    def words(address,values):
        for index,value in enumerate(values):
            key=(address+4*index,0)
            if key in required and required[key]!=value:raise ValueError('conflicting cut minimal identity')
            required[key]=value
    for key,co,po in (('cluster_polygons',4,0),('clusters',12,8),('portals',16,20),('weights',40,44)):
        words(request['graph']+co,[e['counts'][key]]);words(request['graph']+po,[e['pointers'][key]])
    words(request['manager']+8,request['xyz_bits'])
    words(request['resource']+8,[request['max_iterations'],request['max_depth']])
    for pointer,cid in ((request['start_pointer'],request['start']),(request['goal_pointer'],request['goal'])):
        value=reader.read(pointer+20,4)
        if value is None or len(value)!=4:raise ValueError('cluster endpoint no longer readable')
        word=struct.unpack('<I',value)[0]
        if word&65535!=cid:raise ValueError('cluster endpoint identity changed')
        words(pointer+20,[word])
    checks=encode_checks(required)
    values=dict(cookie=cookie,resource=request['resource'],tid=request['tid'],ready_sequence=request['ready_sequence'],
        owner=request['owner'],manager=request['manager'],graph=request['graph'],tree=request['tree'],cost_object=0,
        selector=request['selector'],node_count=0,start=request['start'],goal=request['goal'],tail=0,
        start_pointer=request['start_pointer'],goal_pointer=request['goal_pointer'],result_kind=2,terminal_status=3,
        input_revision=request['input_revision'],check_format=payload.CHECK_FORMAT,
        overlay_address=overlay.address(allocation,request['ready_sequence']),overlay_pointer=c['cluster_pointer'],
        overlay_size=c['total_nodes'],check_count=len(required),check_bytes=len(checks))
    for name,value in values.items():
        certificate.uint(value,'packet '+name);struct.pack_into('<I',out,FIELDS[name],value)
    out[256:256+len(checks)]=checks
    out[layout.BITMAP:layout.BITMAP+c['bitmap_bytes']]=c['bitmap']
    descriptor=[layout.MAGIC,layout.VERSION]+[c[k] for k in layout.DESCRIPTOR_FIELDS[2:]]+[0]*6
    struct.pack_into('<16I',out,layout.DESCRIPTOR,*descriptor)
    return bytes(out)

def decode(proof):
    d=_legacy.decode(proof)
    if d['result_kind']==2:
        raw=struct.unpack_from('<32I',proof,layout.WITNESS)
        d['cut_witness']=dict(zip(layout.WITNESS_FIELDS,raw[:27]))
        d['cut_witness']['reserved']=raw[27:]
    return d

def _descriptor(proof,answer,d):
    n,m,edges,bits,_=certificate.bitmap(answer)
    for key in ('nodes','cluster_path','incoming_portals','node_words'):
        if answer.get(key)!=[]:raise ValueError('cut proof answer has successful '+key)
    if not (0<=d['start']<n and 0<=d['goal']<n) or not (bits[d['start']//8]>>(d['start']%8)&1) or bits[d['goal']//8]>>(d['goal']%8)&1:
        raise ValueError('cut proof endpoint membership')
    raw=struct.unpack_from('<16I',proof,layout.DESCRIPTOR)
    desc=dict(zip(layout.DESCRIPTOR_FIELDS,raw[:10]))
    if raw[10:]!=(0,)*6:raise ValueError('cut descriptor reserved changed')
    expected=(layout.MAGIC,layout.VERSION,n,m,edges,len(bits),d['overlay_pointer'],desc['portal_pointer'],desc['portal_count'],d['selector']&65535)
    if raw[:10]!=expected or n!=d['overlay_size']:raise ValueError('cut descriptor identity')
    certificate.array_bounds(desc['cluster_pointer'],n,16,'cluster')
    certificate.array_bounds(desc['portal_pointer'],desc['portal_count'],20,'portal')
    if proof[layout.BITMAP:layout.BITMAP+len(bits)]!=bits or any(proof[layout.BITMAP+len(bits):layout.BITMAP+layout.BITMAP_CAPACITY]):
        raise ValueError('cut proof bitmap changed')
    checks=decode_checks(proof);exact={(a,v) for a,k,v in checks if k==0}
    required={(d['graph']+8,desc['cluster_pointer']),(d['graph']+12,n),
              (d['graph']+16,desc['portal_count']),(d['graph']+20,desc['portal_pointer'])}
    if not required.issubset(exact):raise ValueError('cut descriptor not bound to minimal checks')
    if any(kind for _,kind,_ in checks):raise ValueError('cut minimal checks must be exact')
    expected_addresses={d['graph']+off for off in (0,4,8,12,16,20,40,44)}
    expected_addresses.update(d['manager']+8+i*4 for i in range(6))
    expected_addresses.update((d['resource']+8,d['resource']+12,d['start_pointer']+20,d['goal_pointer']+20))
    if len(checks)!=18 or len(expected_addresses)!=18 or {a for a,_,_ in checks}!=expected_addresses:
        raise ValueError('cut minimal identity check set')
    values={a:v for a,_,v in checks}
    if ([values[d['manager']+8+i*4] for i in range(6)]!=answer['xyz_bits'] or
        [values[d['resource']+8],values[d['resource']+12]]!=[answer['max_iterations'],answer['max_depth']] or
        values[d['start_pointer']+20]&65535!=d['start'] or values[d['goal_pointer']+20]&65535!=d['goal']):
        raise ValueError('cut minimal request echo')
    return desc

def verify(proof,answer):
    if answer.get('status')=='disconnected':
        raise ValueError('cluster native return verification requires its exact command packet')
    if answer.get('status')!='unreachable_cut':return _legacy.verify(proof,answer)
    d=decode(proof)
    if d['adopted'] not in (0,1):raise ValueError('cut adoption flag bounds')
    if (d['result_kind'],d['terminal_status'],d['node_count'],d['tail'],d['consumed'],d['output_count'])!=(2,3,0,0,0,0):
        raise ValueError('cut terminal shape')
    if d['check_format']!=payload.CHECK_FORMAT or d['input_revision']!=answer['input_revision']:
        raise ValueError('cut proof revision/check format')
    if (d['start'],d['goal'],d['selector'])!=(answer['start'],answer['goal'],answer['selector']):raise ValueError('cut proof echo')
    desc=_descriptor(proof,answer,d);w=d['cut_witness']
    if any(w['reserved']):raise ValueError('cut witness reserved changed')
    raw=[w[k] for k in layout.WITNESS_FIELDS]
    attempted=any(raw)
    if attempted:
        if (w['magic'],w['version'])!=(layout.MAGIC,layout.VERSION):raise ValueError('cut witness protocol')
        if any(w[k]!=d[k] for k in ('cookie','resource','tid','ready_sequence','owner','manager','graph','tree','input_revision')):
            raise ValueError('cut witness request identity')
        if w['status'] not in layout.STATUSES or w['complete'] not in (0,1) or not 1<=w['phase']<=4 or w['seh_active']:
            raise ValueError('cut witness status/phase')
        if (w['rows_checked']>desc['total_nodes'] or w['edges_checked']>layout.MAX_EDGES or
            w['boundary_edges']>w['edges_checked'] or w['enabled_pre']>desc['total_nodes'] or w['enabled_post']>desc['total_nodes']):
            raise ValueError('cut witness counter bounds')
    if d['adopted']:
        if d['state']!=4 or d['released']!=1 or d['proof_error'] or not attempted:raise ValueError('cut adoption/release proof')
        if (w['complete'],w['status'],w['phase'],w['rows_checked'],w['edges_checked'],w['enabled_pre'],w['enabled_post'])!=(1,1,4,desc['member_count'],desc['edge_count'],desc['total_nodes'],desc['total_nodes']):
            raise ValueError('cut adoption incomplete witness')
        if any(w[k] for k in ('fault_code','fault_address','fault_eip','bad_cluster','bad_portal','bad_destination','actual_enabled')):
            raise ValueError('cut successful witness diagnostics')
        if d['terminal_consumed']!=1 or d['terminal_observed_raw']!=3 or d['result_after']!=d['result_before']:
            raise ValueError('cut native terminal consumption')
    else:
        if d['state']!=5 or w['complete'] or w['status']==1:raise ValueError('cut rejected proof shape')
        if d['released'] or d['terminal_consumed'] or d['proof_error']:raise ValueError('cut rejected proof has consumer effects')
        if attempted and w['status']==4:
            if w['fault_code'] not in (0xC0000005,0xC0000006,0x80000001) or not w['fault_eip']:
                raise ValueError('cut guarded fault diagnostics')
        elif any(w[k] for k in ('fault_code','fault_address','fault_eip')):raise ValueError('cut unexpected fault diagnostics')
    w['status_name']=layout.STATUSES[w['status']] if attempted else 'not_attempted'
    w['verified']=bool(d['adopted']);w['attempted']=attempted
    return d


def verify_return_header(header,packet):
    return native_return.verify_header(header,packet,FIELDS)

