"""Owned-data consumer mailbox planning. Never reads/writes a game process.

Fake nodes are only a proposed D9740 synchronous input, not native pooled
nodes. parent(+8) and previous(+C) deliberately coincide for simple new chains.
Native pool ownership, release, cancellation and hook lifetime remain external.
"""
from pathlib import Path
import json
import math
import struct
import ctypes
import time
from functools import lru_cache

STRIDE=0x2c
MAX_NODES=201
SCHEMA='BF2_D9740_EXPANDED_CHAIN_PLAN_V2'
_METRICS=dict(plan_calls=0,native_build_ns=0,geometry_loads=0,geometry_load_ns=0,context_cache_hits=0,context_cache_misses=0)
_LIB=None


def _library():
    global _LIB
    if _LIB is None:
        lib=ctypes.CDLL(str(Path(__file__).resolve().parent/'native_plan.dll'))
        lib.create_geometry.argtypes=[ctypes.c_void_p,ctypes.c_size_t]*5+[ctypes.c_uint32]*4+[ctypes.c_char_p,ctypes.c_size_t]
        lib.create_geometry.restype=ctypes.c_void_p
        lib.destroy_geometry.argtypes=[ctypes.c_void_p];lib.destroy_geometry.restype=None
        lib.build_nodes.argtypes=[ctypes.c_void_p,ctypes.POINTER(ctypes.c_uint32),ctypes.c_uint32,
            ctypes.POINTER(ctypes.c_uint32),ctypes.POINTER(ctypes.c_uint32),ctypes.c_uint32,ctypes.c_uint32,
            ctypes.c_uint32,ctypes.POINTER(ctypes.c_uint32),ctypes.c_size_t,ctypes.c_char_p,ctypes.c_size_t]
        lib.build_nodes.restype=ctypes.c_int
        _LIB=lib
    return _LIB


class _OwnedGeometry:
    def __init__(self,geometry,descriptor):
        start=time.perf_counter_ns();self.lib=_library();self.handle=None
        self.raw=tuple(geometry['raw'][k] for k in ('polygons','vertices','vertex_indices','neighbors','costs'))
        self.descriptor=descriptor;self.contexts={}
        self.cost_bits=list(struct.unpack('<'+'I'*(len(self.raw[-1])//4),self.raw[-1]))
        self.costs=[number(x) for x in self.cost_bits]
        if len(self.costs)!=descriptor['cost_count'] or not all(map(math.isfinite,self.costs)):
            raise ValueError('invalid full cost table')
        args=[]
        for raw in self.raw:args.extend((ctypes.c_char_p(raw),len(raw)))
        error=ctypes.create_string_buffer(256)
        self.handle=self.lib.create_geometry(*args,*(descriptor['counts'][k] for k in ('polygons','vertices','vertex_indices','neighbors')),error,len(error))
        if not self.handle:raise ValueError('native geometry: '+error.value.decode())
        _METRICS['geometry_loads']+=1;_METRICS['geometry_load_ns']+=time.perf_counter_ns()-start

    def __del__(self):
        if self.handle:self.lib.destroy_geometry(self.handle);self.handle=None

    def context(self,geometry,polygon):
        if polygon not in self.contexts:
            self.contexts[polygon]=_context(geometry,polygon);_METRICS['context_cache_misses']+=1
        else:_METRICS['context_cache_hits']+=1
        return self.contexts[polygon]


def _owned_geometry(geometry):
    descriptor=_descriptor(geometry);state=geometry.get('_native_plan_state')
    raw=tuple(geometry['raw'][k] for k in ('polygons','vertices','vertex_indices','neighbors','costs'))
    if state is None or state.descriptor!=descriptor or any(a is not b for a,b in zip(raw,state.raw)):
        state=geometry['_native_plan_state']=_OwnedGeometry(geometry,descriptor)
    return state


def metrics():
    info=_context_spans.cache_info()
    return dict(_METRICS,span_cache_hits=info.hits,span_cache_misses=info.misses,span_cache_entries=info.currsize)


def close(geometries=None):
    """Release owned native geometry copies; no game process is accessed."""
    if geometries is None:return
    values=geometries.values() if isinstance(geometries,dict) else geometries
    for geometry in values:
        state=geometry.pop('_native_plan_state',None)
        if state is not None:state.__del__()


def _native_nodes(echo,path,steps,state,base):
    path_words=(ctypes.c_uint32*len(path))(*path)
    ordinals=(ctypes.c_uint32*len(steps))(*(s['ordinal'] for s in steps))
    xyz=(ctypes.c_uint32*6)(*echo['xyz_bits']);output=(ctypes.c_uint32*(len(path)*11))()
    error=ctypes.create_string_buffer(256);start=time.perf_counter_ns()
    ok=state.lib.build_nodes(state.handle,path_words,len(path),ordinals,xyz,echo['flag34'],echo['slope_mode'],base,output,len(output),error,len(error))
    _METRICS['native_build_ns']+=time.perf_counter_ns()-start
    if not ok:raise ValueError('native node reconstruction: '+error.value.decode())
    raw=bytes(output);nodes=[]
    for i,v in enumerate(struct.iter_unpack('<11I',raw)):
        nodes.append(dict(polygon=v[4],xyz_bits=list(v[8:]),g_bits=v[5],f_bits=v[6],depth=v[7],
            address=base+i*STRIDE,parent=v[2],previous=v[3]))
    return nodes,raw


def f32(value):
    return struct.unpack('<f',struct.pack('<f',value))[0]


def bits(value):
    return struct.unpack('<I',struct.pack('<f',value))[0]


def number(value):
    return struct.unpack('<f',struct.pack('<I',value))[0]


def load_geometry(folder,map_index=0):
    folder=Path(folder)
    snapshot=json.loads((folder/'SNAPSHOT.json').read_text(encoding='utf-8-sig'))
    entry=snapshot['maps'][map_index]
    raw={k:(folder/entry['files'][k]).read_bytes() for k in ('polygons','vertices','vertex_indices','neighbors','costs')}
    return dict(entry=entry,raw=raw)


def _echo(request):
    event=request.get('input_event',{})
    echo={key:request[key] for key in ('request_id','generation','resource','tree','cost_object','start','goal','xyz_bits','config2c','config30','flag34','slope_mode')}
    echo['manager']=request.get('manager',event.get('w2'))
    echo['owner']=request.get('owner',event.get('w1'))
    if echo['manager'] is None or echo['owner'] is None:
        raise ValueError('missing original manager/owner identity')
    echo['alternate_goals']=request.get('alternate_goals',[])
    echo['allowed_regions']=request.get('allowed_regions',[])
    if (not echo['config2c'] and echo['alternate_goals']) or (not echo['config30'] and echo['allowed_regions']):
        raise ValueError('configuration values without native configuration pointer')
    if len(echo['xyz_bits'])!=6 or not all(math.isfinite(number(v)) for v in echo['xyz_bits']):
        raise ValueError('invalid original XYZ')
    if event:
        observed=[event[f'w{i}'] for i in range(16)]
        expected=[echo['resource'],echo['owner'],echo['manager'],echo['tree'],echo['start'],echo['goal'],
                  *echo['xyz_bits'],echo['cost_object'],echo['config2c'],echo['config30'],echo['flag34']]
        if observed!=expected:raise ValueError('original input event differs from request echo')
    return echo


def _descriptor(geometry):
    e=geometry['entry'];p=e['pointers'];c=e['counts']
    return dict(tree=e['tree'],cost_object=e['cost_object'],
                counts={k:c[k] for k in ('polygons','vertices','vertex_indices','neighbors')},
                pointers={k:p[k] for k in ('polygons','vertices','vertex_indices','neighbors')},
                cost_count=e['cost_count'])


def _context(geometry,polygon):
    raw=geometry['raw'];entry=geometry['entry'];count=entry['counts']['polygons']
    if not 0<=polygon<count:
        raise ValueError('polygon outside owned snapshot')
    row=raw['polygons'][polygon*20:(polygon+1)*20]
    if len(row)!=20:
        raise ValueError('truncated polygon row')
    degree,material,region,first,nx,ny,nz=struct.unpack('<BBHIfff',row)
    if not degree or not all(map(math.isfinite,(nx,ny,nz))):
        raise ValueError('invalid polygon row')
    index_bytes=raw['vertex_indices'][first*4:(first+degree)*4]
    neighbor_bytes=raw['neighbors'][first*4:(first+degree)*4]
    if len(index_bytes)!=degree*4 or len(neighbor_bytes)!=degree*4:
        raise ValueError('polygon range exceeds owned arrays')
    vertex_ids=list(struct.unpack('<'+'I'*degree,index_bytes))
    neighbors=list(struct.unpack('<'+'I'*degree,neighbor_bytes))
    corners=[]
    for vertex in vertex_ids:
        xyz=raw['vertices'][vertex*12:(vertex+1)*12]
        if vertex>=entry['counts']['vertices'] or len(xyz)!=12 or not all(map(math.isfinite,struct.unpack('<fff',xyz))):
            raise ValueError('invalid corner')
        corners.append(dict(vertex=vertex,row_hex=xyz.hex()))
    return dict(polygon=polygon,row_hex=row.hex(),degree=degree,material=material,region=region,first=first,
                vertex_index_bytes_hex=index_bytes.hex(),neighbor_bytes_hex=neighbor_bytes.hex(),
                vertex_ids=vertex_ids,neighbors=neighbors,corners=corners)


def _point(context,ordinal):
    if not 0<=ordinal<context['degree']:
        raise ValueError('portal ordinal out of range')
    a=struct.unpack('<fff',bytes.fromhex(context['corners'][ordinal]['row_hex']))
    b=struct.unpack('<fff',bytes.fromhex(context['corners'][(ordinal+1)%context['degree']]['row_hex']))
    return [f32((x+y)*.5) for x,y in zip(a,b)]


def _cost(context,next_context,costs,flag,mode,a,b):
    distance=math.dist(a,b);c=costs[context['material']]
    if c<0:return -1.
    result=distance*c
    if mode==1 and flag&255 and distance>=.25:
        n=struct.unpack('<BBHIfff',bytes.fromhex(context['row_hex']))[4:]
        m=struct.unpack('<BBHIfff',bytes.fromhex(next_context['row_hex']))[4:]
        aa=max(0.,5*n[1]-4);dd=max(0.,5*sum(x*y for x,y in zip(n,m))-4)
        result=distance*c*(4-3*aa*aa)**2+(2-dd*dd)**2
    if not math.isfinite(result) or result<0:
        raise ValueError('negative/nonfinite path cost')
    return result


def _nodes(echo,path,steps,contexts,costs,base):
    xyz=[number(x) for x in echo['xyz_bits']];point=xyz[:3];goal=xyz[3:]
    nodes=[dict(polygon=path[0],xyz_bits=echo['xyz_bits'][:3],g_bits=bits(0),f_bits=bits(0),depth=0)]
    g=0.
    for i,step in enumerate(steps):
        current,next_context=contexts[path[i]],contexts[path[i+1]]
        if not isinstance(step['ordinal'],int) or not 0<=step['ordinal']<current['degree']:
            raise ValueError('portal ordinal out of range')
        if step!={'polygon':path[i],'ordinal':step['ordinal'],'destination':path[i+1]} or current['neighbors'][step['ordinal']]!=path[i+1]:
            raise ValueError('portal topology mismatch')
        midpoint=_point(current,step['ordinal'])
        edge=_cost(current,next_context,costs,echo['flag34'],echo['slope_mode'],point,midpoint)
        g=f32(g+edge if edge>0 else edge)
        f=f32(g+math.dist(midpoint,goal))
        if i==len(steps)-1:
            f=f32(g+_cost(current,next_context,costs,echo['flag34'],echo['slope_mode'],midpoint,goal))
        if not math.isfinite(g) or not math.isfinite(f):raise ValueError('nonfinite f32 node cost')
        nodes.append(dict(polygon=path[i+1],xyz_bits=[bits(x) for x in midpoint],g_bits=bits(g),f_bits=bits(f),depth=i+1))
        point=midpoint
    images=[]
    for i,n in enumerate(nodes):
        address=base+i*STRIDE;parent=0 if i==0 else address-STRIDE
        n.update(address=address,parent=parent,previous=parent)
        images.append(struct.pack('<11I',0,0,parent,parent,n['polygon'],n['g_bits'],n['f_bits'],n['depth'],*n['xyz_bits']))
    return nodes,b''.join(images)


def build_plan(request,answer,geometry,nodes_base,graph_generation):
    """Return a JSON-serializable plan; caller owns every eventual live gate.

    A recorded retired request is valid historical input to this offline API.
    validate_current() separately rejects cancelled/retired/current echo drift.
    """
    _METRICS['plan_calls']+=1
    echo=_echo(request)
    if request.get('map_generation')!=graph_generation:
        raise ValueError('request map generation differs')
    if echo['slope_mode'] not in (0,1):
        raise ValueError('unsupported config')
    for key in ('request_id','generation','start','goal','xyz_bits','config2c','config30','flag34','slope_mode'):
        if answer[key]!=echo[key]:raise ValueError(f'worker echo mismatch: {key}')
    if answer['status']!='found':raise ValueError('worker path not found')
    path=answer['polygon_path'];steps=answer['portal_steps']
    if not 1<=len(path)<=MAX_NODES or len(steps)!=len(path)-1:
        raise ValueError('node/path capacity')
    if len(set(path))!=len(path):raise ValueError('only simple new chains supported')
    if path[0]!=echo['start'] or (path[-1]!=echo['goal'] and path[-1] not in echo['alternate_goals']):
        raise ValueError('path endpoints differ')
    if answer.get('terminal_polygon',path[-1])!=path[-1]:raise ValueError('terminal polygon differs')
    for key in ('alternate_goals','allowed_regions'):
        if answer.get(key,[])!=echo[key]:raise ValueError('worker configuration values differ')
    if nodes_base%4 or not 0x10000<=nodes_base or nodes_base+len(path)*STRIDE>0x100000000:
        raise ValueError('invalid PE32 node storage span')
    state=_owned_geometry(geometry);descriptor=state.descriptor
    if (descriptor['tree'],descriptor['cost_object'])!=(echo['tree'],echo['cost_object']):
        raise ValueError('geometry identity differs')
    cost_bits=state.cost_bits;costs=state.costs
    context_ids=list(dict.fromkeys(path+[echo['goal']]))
    contexts={p:state.context(geometry,p) for p in context_ids}
    for c in contexts.values():
        if c['material']>=len(costs):raise ValueError('material exceeds cost table')
    if any(costs[contexts[p]['material']]<0 for p in path[1:]):raise ValueError('blocked candidate material')
    if echo['config30'] and any(contexts[p]['region'] not in echo['allowed_regions'] for p in path[1:]):raise ValueError('candidate region not allowed')
    ready=request.get('ready_event')
    if ready is None:raise ValueError('original request ready event missing')
    if [ready[f'w{i}'] for i in range(7)]!=[echo['resource'],echo['tree'],descriptor['counts']['polygons'],
            descriptor['pointers']['polygons'],descriptor['pointers']['neighbors'],echo['start'],echo['goal']]:
        raise ValueError('ready map/request descriptor differs')
    for polygon,word in ((echo['start'],7),(echo['goal'],9)):
        c=contexts[polygon];row=c['degree']|c['material']<<8|c['region']<<16
        if (ready[f'w{word}'],ready[f'w{word+1}'])!=(row,c['first']):raise ValueError('ready endpoint row differs')
    if ready['w11']!=cost_bits[contexts[echo['start']]['material']] or ready['w12']!=cost_bits[contexts[echo['goal']]['material']] or ready['w13']!=echo['cost_object']:
        raise ValueError('ready cost selection differs')
    for i,step in enumerate(steps):
        current=contexts[path[i]]
        if not isinstance(step['ordinal'],int) or not 0<=step['ordinal']<current['degree']:raise ValueError('portal ordinal out of range')
        if step!={'polygon':path[i],'ordinal':step['ordinal'],'destination':path[i+1]} or current['neighbors'][step['ordinal']]!=path[i+1]:raise ValueError('portal topology mismatch')
    nodes,images=_native_nodes(echo,path,steps,state,nodes_base)
    final_cost=number(nodes[-1]['f_bits'])
    if not math.isclose(final_cost,answer['cost'],rel_tol=1e-4,abs_tol=1e-3):
        raise ValueError('reconstructed simple-chain cost differs from worker')
    return dict(schema=SCHEMA,request_echo=echo,graph_generation=graph_generation,map_descriptor=dict(descriptor,
                counts=dict(descriptor['counts']),pointers=dict(descriptor['pointers'])),
                node_stride=STRIDE,node_count=len(nodes),nodes_base=nodes_base,result_node=nodes[-1]['address'],
                nodes=nodes,node_bytes_hex=images.hex(),polygon_path=list(path),portal_steps=steps,
                full_cost_bits=list(cost_bits),path_contexts=[dict(contexts[p],vertex_ids=list(contexts[p]['vertex_ids']),
                    neighbors=list(contexts[p]['neighbors']),corners=[dict(c) for c in contexts[p]['corners']]) for p in context_ids],
                reconstructed_final_cost=final_cost,worker_final_cost=answer['cost'],cost_delta=abs(final_cost-answer['cost']),
                scope='OFFLINE_SIMPLE_CHAIN_D9740_INPUT_PLAN_NO_LIVE_ADOPTION',
                limitations=['parent and previous coincide only by this simple-new-chain restriction.',
                    'Float32 stores with double expressions approximate native x87, not byte equivalence.',
                    'Used path rows/corners/neighbors and full costs do not prove whole-map epoch or optimality.',
                    'Opaque +0/+4 are zero; fake nodes must never enter native pools/free lists or asynchronous lifetimes.'])


def validate_current(plan,current_echo,geometry,graph_generation,*,canceled,retired):
    """Content and identity gate for a proposed owner mailbox, still no write.

    The caller supplies a fresh native-owner observation, not an old request
    dict copied from the plan. This pure function cannot prove its freshness.
    """
    if canceled or retired:raise ValueError('request canceled or retired')
    if plan['schema']!=SCHEMA:raise ValueError('unknown plan schema')
    if graph_generation!=plan['graph_generation']:raise ValueError('map generation changed')
    if current_echo!=plan['request_echo']:raise ValueError('current request identity/config changed')
    if _descriptor(geometry)!=plan['map_descriptor']:raise ValueError('map descriptor changed')
    raw=geometry['raw']['costs']
    bits_now=list(struct.unpack('<'+'I'*(len(raw)//4),raw))
    if bits_now!=plan['full_cost_bits']:raise ValueError('cost table changed')
    for expected in plan['path_contexts']:
        if _context(geometry,expected['polygon'])!=expected:raise ValueError('path geometry/material changed')
    contexts={p['polygon']:p for p in plan['path_contexts']}
    nodes,images=_nodes(plan['request_echo'],plan['polygon_path'],plan['portal_steps'],contexts,[number(x) for x in plan['full_cost_bits']],plan['nodes_base'])
    if nodes!=plan['nodes'] or images.hex()!=plan['node_bytes_hex'] or nodes[-1]['address']!=plan['result_node']:
        raise ValueError('plan node image modified')
    return True


@lru_cache(maxsize=4096)
def _context_spans(polygon_pointer,index_pointer,neighbor_pointer,vertex_pointer,polygon,row_hex,first,index_hex,neighbor_hex,corners):
    result=[]
    def add(address,hex_value,kind):
        raw=bytes.fromhex(hex_value)
        if not 0x10000<=address or address+len(raw)>0x100000000:raise ValueError('validation address exceeds PE32 span')
        result.append((address,len(raw),raw.hex(),kind))
    add(polygon_pointer+polygon*20,row_hex,'polygon_row')
    add(index_pointer+first*4,index_hex,'vertex_indices')
    add(neighbor_pointer+first*4,neighbor_hex,'neighbors')
    for vertex,raw_hex in corners:add(vertex_pointer+vertex*12,raw_hex,'corner')
    return tuple(result)


def validation_spans(plan):
    """Proposed original-owner byte comparison inputs, never performs a read.

    Cost records require dynamic owner-side traversal rather than treating the
    cost object as a contiguous float array. Request/manager identity and
    cancellation gates must be supplied separately using request_echo.
    """
    d=plan['map_descriptor'];p=d['pointers'];c=d['counts'];spans=[];seen=set()
    def add_hex(address,size,hex_value,kind):
        if not 0x10000<=address or address+size>0x100000000:raise ValueError('validation address exceeds PE32 span')
        key=(address,size,hex_value)
        if key not in seen:
            spans.append(dict(address=address,size=size,expected_hex=hex_value,kind=kind));seen.add(key)
    def add(address,raw,kind):add_hex(address,len(raw),raw.hex(),kind)
    for key,index in (('polygons',1),('vertices',3),('vertex_indices',4),('neighbors',5)):
        add(d['tree']+0x64+index*4,struct.pack('<I',c[key]),key+'_count')
        add(d['tree']+0x7c+index*4,struct.pack('<I',p[key]),key+'_pointer')
    for context in plan['path_contexts']:
        for address,size,hex_value,kind in _context_spans(p['polygons'],p['vertex_indices'],p['neighbors'],p['vertices'],
            context['polygon'],context['row_hex'],context['first'],context['vertex_index_bytes_hex'],context['neighbor_bytes_hex'],
            tuple((corner['vertex'],corner['row_hex']) for corner in context['corners'])):
            add_hex(address,size,hex_value,kind)
    return dict(spans=spans,cost_table=dict(object=d['cost_object'],begin_offset=4,end_offset=8,capacity_offset=12,
                pointer_stride=4,record_value_offset=0,expected_count=d['cost_count'],expected_bits=plan['full_cost_bits'],
                contract='Read begin/end/cap, validate ordered aligned size, then each nonnull DWORD record pointer and its float bits; do not use capacity as count.'),
                request_echo=plan['request_echo'],graph_generation=plan['graph_generation'],strict_whole_map_epoch=False)
