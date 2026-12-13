"""Independent owned-graph validation of a conservative directed cut."""
import importlib.util
from pathlib import Path
import struct

_spec=importlib.util.spec_from_file_location('_cluster_cut_layout',Path(__file__).with_name('cut_layout.py'))
layout=importlib.util.module_from_spec(_spec);_spec.loader.exec_module(layout)

class CertificateError(ValueError):pass

def uint(value,name,maximum=0xFFFFFFFF):
    if type(value) is not int or not 0<=value<=maximum:raise CertificateError('cut '+name+' integer bounds')
    return value

def array_bounds(pointer,count,stride,name):
    uint(pointer,name+' pointer');uint(count,name+' count')
    if not count:
        if pointer and (pointer<0x10000 or pointer%4):raise CertificateError('cut '+name+' empty pointer bounds')
        return
    if pointer<0x10000 or pointer%4 or pointer+count*stride>=0x100000000:
        raise CertificateError('cut '+name+' array bounds')

def bitmap(answer):
    n=uint(answer.get('cut_node_count'),'node count',layout.MAX_NODES)
    m=uint(answer.get('cut_member_count'),'member count',n)
    edges=uint(answer.get('cut_edge_count'),'edge count',layout.MAX_EDGES)
    if not n or not m:raise CertificateError('cut empty node/member set')
    value=answer.get('cut_bitmap_hex')
    if not isinstance(value,str) or len(value)!=2*((n+7)//8):raise CertificateError('cut bitmap length')
    try:data=bytes.fromhex(value)
    except ValueError as exc:raise CertificateError('cut bitmap hex') from exc
    if len(data)!=(n+7)//8 or (n%8 and data[-1]>>(n%8)):raise CertificateError('cut bitmap unused bits')
    members=[i for i in range(n) if data[i//8]>>(i%8)&1]
    if len(members)!=m:raise CertificateError('cut bitmap member count')
    return n,m,edges,data,members

def verify(request,answer,snapshot):
    if answer.get('status')!='unreachable_cut':raise CertificateError('cut result status')
    for key in ('request_id','generation','start','goal','xyz_bits','selector','max_iterations','max_depth','input_revision'):
        if answer.get(key)!=request.get(key):raise CertificateError('cut echo mismatch: '+key)
    for key in ('nodes','cluster_path','incoming_portals','node_words'):
        if answer.get(key)!=[]:raise CertificateError('cut must have empty '+key)
    n,m,edges,bits,members=bitmap(answer)
    e=snapshot['entry'];raw=snapshot['raw']
    if n!=e['counts']['clusters']:raise CertificateError('cut owned cluster count')
    pc=e['counts']['portals'];cp=e['pointers']['clusters'];pp=e['pointers']['portals']
    array_bounds(cp,n,16,'cluster');array_bounds(pp,pc,20,'portal')
    if len(raw['clusters'])!=n*16 or len(raw['portals'])!=pc*20:raise CertificateError('cut owned array length')
    if (request['graph'],request['tree'])!=(e['graph'],e['tree']):raise CertificateError('cut owned graph identity')
    enabled=request.get('enabled_overlay')
    if type(enabled) is not list or len(enabled)!=n or any(type(x) is not int or x not in (0,1) for x in enabled):
        raise CertificateError('cut enabled overlay values/count')
    uint(request.get('input_revision'),'input revision')
    if not request['input_revision']:raise CertificateError('cut zero input revision')
    start=uint(request.get('start'),'start',n-1);goal=uint(request.get('goal'),'goal',n-1)
    contains=lambda i:bool(bits[i//8]>>(i%8)&1)
    if start==goal or not contains(start) or contains(goal):raise CertificateError('cut endpoint membership')
    if not enabled[goal]:raise CertificateError('cut enabled goal required; use disabled_goal')
    selector=uint(request.get('selector'),'selector')&65535
    actual_edges=boundary=0
    for cid in members:
        first,degree=struct.unpack_from('<HH',raw['clusters'],cid*16+8)
        begin=first+degree*selector;end=begin+degree
        if end>pc or begin>0xFFFFFFFF or end>0xFFFFFFFF:raise CertificateError('cut selected portal span')
        actual_edges+=degree
        if actual_edges>layout.MAX_EDGES:raise CertificateError('cut actual edge limit')
        for index in range(begin,end):
            destination=struct.unpack_from('<H',raw['portals'],index*20+12)[0]
            if destination==65535:continue
            if destination>=n:raise CertificateError('cut portal destination bounds')
            if not contains(destination):
                boundary+=1
                if enabled[destination]:raise CertificateError('cut enabled destination outside certificate')
    if actual_edges!=edges:raise CertificateError('cut edge count')
    return dict(total_nodes=n,member_count=m,edge_count=edges,bitmap_bytes=len(bits),bitmap=bits,
        cluster_pointer=cp,portal_pointer=pp,portal_count=pc,selector_low16=selector,
        owned_boundary_edges=boundary,
        scope='Owned conservative closure; original owner must independently verify current live closure.')

