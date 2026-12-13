"""Bounded reads of the owner-owned local hold registration, no engine scan."""
import runpy
from pathlib import Path
import struct
globals().update({k:v for k,v in runpy.run_path(str(Path(__file__).with_name('hold_layout.py'))).items() if not k.startswith('_')})
RegistrationStatus=runpy.run_path(str(Path(__file__).resolve().parent.parent/'ai-local-pending-host-20261024/pending_policy.py'))['RegistrationStatus']

def configure_hold(data,entries):
    entries=list(entries)
    if not 1<=len(entries)<=MAX_MAPS:raise ValueError('local hold requires 1..4 owned maps')
    normalized=[]
    for entry in entries:
        values=tuple(entry[name] for name in MAP_FIELDS) if isinstance(entry,dict) else tuple(entry)
        if len(values)!=5 or any(type(x) is not int or not 0<=x<=0xFFFFFFFF for x in values):raise ValueError('local hold map descriptor')
        tree,cost,count,rows,neighbors=values
        if not count or count>0xFFFFFFFF//20 or any(p<0x10000 or p%4 for p in (tree,cost,rows,neighbors)) or rows+count*20>0x100000000:
            raise ValueError('local hold map bounds')
        if values in normalized:raise ValueError('duplicate local hold map')
        normalized.append(values)
    struct.pack_into('<I',data,ACTIVE,0)
    data[MAPS:MAPS+MAX_MAPS*MAP_STRIDE]=bytes(MAX_MAPS*MAP_STRIDE)
    for i,values in enumerate(normalized):struct.pack_into('<5I',data,MAPS+i*MAP_STRIDE,*values)
    struct.pack_into('<I',data,COUNT,len(normalized));struct.pack_into('<I',data,PROTOCOL,MAGIC)
    struct.pack_into('<I',data,ACTIVE,1)
    return data

def read_header(reader,allocation):
    if type(allocation) is not int or not 0x10000<=allocation<=0xFFFFFFFF-0x490000:raise ValueError('local hold allocation bounds')
    first=0x4C
    header=reader.read(allocation+first,PROTOCOL+4-first)
    if len(header)!=PROTOCOL+4-first:raise ValueError('local hold shared header truncated')
    word=lambda off:struct.unpack_from('<I',header,off-first)[0]
    protocol,active,count=word(PROTOCOL),word(ACTIVE),word(COUNT)
    uninstalled=protocol==active==count==0 and not word(FAULT)
    if (protocol!=MAGIC and not uninstalled) or active not in (0,1) or not 0<=count<=MAX_MAPS:raise ValueError('local hold protocol/configuration')
    return dict(protocol=protocol,magic=protocol,active=active,maps=count,count=count,
        installed=not uninstalled,stopping=bool(word(0x4C)),
        owned_maps=[dict(zip(MAP_FIELDS,struct.unpack_from('<5I',header,MAPS+i*MAP_STRIDE-first))) for i in range(count)],
        ready_count=word(READY_COUNT),skip_count=word(SKIP_COUNT),skips=word(SKIP_COUNT),
        fault=word(FAULT),fault_resource=word(FAULT_RESOURCE),fault_reason=word(FAULT_REASON))

def read_state(reader,allocation,request=None,ready=None):
    header=read_header(reader,allocation)
    raw=reader.read(allocation+GEN,GEN_COUNT*GEN_STRIDE+GEN_COUNT*HELD_STRIDE)
    if len(raw)!=GEN_COUNT*(GEN_STRIDE+HELD_STRIDE):raise ValueError('local hold shared registration truncated')
    rows=[]
    for i in range(GEN_COUNT):
        gen=dict(zip(GEN_FIELDS,struct.unpack_from('<8I',raw,i*GEN_STRIDE)))
        held=dict(zip(HELD_FIELDS,struct.unpack_from('<4I',raw,GEN_COUNT*GEN_STRIDE+i*HELD_STRIDE)))
        rows.append(dict(index=i,generation=gen,held=held))
    result=dict(header=header,rows=rows,**header)
    if request is not None:return match_state(result,request,ready)
    return result

def match_state(state,request,ready=None):
    e=ready if ready is not None else request['ready_event']
    resource=request['resource'];input_event=request.get('input_event',{})
    owner=request.get('owner',input_event.get('w1'));manager=request.get('manager',input_event.get('w2'))
    seq=e.get('sequence_extended',e.get('sequence'))
    if seq is None:raise ValueError('local hold ready ticket missing')
    seq&=0xFFFFFFFF
    expected=dict(resource=resource,tid=e['tid'],ready_sequence=seq,owner=owner,manager=manager)
    matching=[row for row in state['rows'] if row['generation']['resource']==resource]
    if len(matching)>1:raise ValueError('duplicate local hold generation resource')
    if not matching:return dict(held=False,status=RegistrationStatus.UNREGISTERED,ready_sequence=seq)
    row=matching[0];g,h=row['generation'],row['held']
    if not g['ready_sequence'] or any(g[k]!=v for k,v in expected.items()):
        # GEN is a live ring and may have advanced beyond an older ready event.
        # The immutable map table is the exact allowlist used by native ready().
        # Exclusion of the event's tree proves this request was never held;
        # a mismatched slot alone remains unresolved for any admitted tree.
        header=state.get('header',{})
        maps=header.get('owned_maps')
        tree=request.get('tree')
        if (header.get('protocol')==MAGIC and header.get('active')==1
                and header.get('fault')==0 and not header.get('stopping')
                and isinstance(maps,list) and 1<=len(maps)<=MAX_MAPS
                and header.get('maps')==len(maps)
                and type(tree) is int and tree>=0x10000 and tree%4==0
                and e.get('w0')==resource and e.get('w1')==tree
                and e.get('w13')==request.get('cost_object')
                and all(type(m.get('tree')) is int and m['tree']>=0x10000
                    and m['tree']%4==0 for m in maps)
                and all(m['tree']!=tree for m in maps)):
            return dict(held=False,status=RegistrationStatus.NATIVE_SCOPE,ready_sequence=seq,
                index=row['index'],basis='immutable_native_map_exclusion',
                observed_status=RegistrationStatus.RETIRED_OR_REUSED,tree=tree,
                owned_trees=[m['tree'] for m in maps])
        return dict(held=False,status=RegistrationStatus.RETIRED_OR_REUSED,ready_sequence=seq,index=row['index'])
    if h['ready_sequence']==0:return dict(held=False,status=RegistrationStatus.NATIVE_SCOPE,ready_sequence=seq,index=row['index'])
    if g['eligible']!=1 or any(h[k]!=expected[k] for k in HELD_FIELDS):raise ValueError('local held registration identity mismatch')
    for key in ('start_pointer','goal_pointer'):
        if not 0x10000<=g[key]<=0xFFFFFFFC or g[key]%4:raise ValueError('local held endpoint pointer bounds')
    return dict(held=True,status=RegistrationStatus.HELD,ready_sequence=seq,index=row['index'],generation=g,registration=h)
