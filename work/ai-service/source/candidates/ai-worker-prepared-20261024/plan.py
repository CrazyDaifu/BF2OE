"""Relocate worker-prepared private nodes; never recompute numeric nodes live.

Fake nodes are only a proposed D9740 synchronous input, not native pooled
nodes. parent(+8) and previous(+C) deliberately coincide for simple new chains.
Native pool ownership, release, cancellation and hook lifetime remain external.
"""
from pathlib import Path
import json
import math
import struct
import time
from functools import lru_cache

STRIDE=0x2c
MAX_NODES=201
SCHEMA='BF2_D9740_EXPANDED_CHAIN_PLAN_V2'
_METRICS=dict(plan_calls=0,native_build_ns=0,geometry_loads=0,geometry_load_ns=0,context_cache_hits=0,context_cache_misses=0,worker_prepared_nodes=0,worker_prepared_relocations=0,compact_plan_inputs=0,compact_input_nodes=0)
def _prepare_compact(answer,path):
    # Compact carries RES4 numeric rows, or canonical rows from rich recorded
    # inputs. The existing native packer validates and constructs/relocates the
    # private nodes before producing a packet, without Python node expansion.
    if answer.get('prepared_status')!='ready' or answer.get('prepared_base')!=0x10000 or answer.get('prepared_node_count')!=len(path):
        raise ValueError('worker prepared nodes unavailable')
    numeric='prepared_numeric_wire_hex' in answer
    try:raw=bytes.fromhex(answer['prepared_numeric_wire_hex' if numeric else 'prepared_node_bytes_hex'])
    except (ValueError,TypeError,KeyError) as exc:raise ValueError('worker prepared node encoding') from exc
    if len(raw)!=len(path)*(20 if numeric else STRIDE):raise ValueError('worker prepared node byte count')
    # Input observations only: the native packer has not yet validated or
    # relocated these bytes. Rejected packets also contribute to these counts.
    _METRICS['compact_plan_inputs']+=1;_METRICS['compact_input_nodes']+=len(path)
    return raw,numeric


class _PreparedGeometry:
    def __init__(self,geometry,descriptor):
        start=time.perf_counter_ns()
        self.raw=tuple(geometry['raw'][k] for k in ('polygons','vertices','vertex_indices','neighbors','costs'))
        self.descriptor=descriptor;self.contexts={};self.span_seeds={};self.base_span_seed=None
        self.cost_bits=list(struct.unpack('<'+'I'*(len(self.raw[-1])//4),self.raw[-1]))
        self.costs=[number(x) for x in self.cost_bits]
        if len(self.costs)!=descriptor['cost_count'] or not all(map(math.isfinite,self.costs)):
            raise ValueError('invalid full cost table')
        _METRICS['geometry_loads']+=1;_METRICS['geometry_load_ns']+=time.perf_counter_ns()-start

    def context(self,geometry,polygon):
        if polygon not in self.contexts:
            self.contexts[polygon]=_context(geometry,polygon);_METRICS['context_cache_misses']+=1
        else:_METRICS['context_cache_hits']+=1
        return self.contexts[polygon]

    def span_seed(self,polygon):
        if polygon not in self.span_seeds:
            context=self.contexts[polygon];p=self.descriptor['pointers']
            spans=_context_spans(p['polygons'],p['vertex_indices'],p['neighbors'],p['vertices'],
                polygon,context['row_hex'],context['first'],context['vertex_index_bytes_hex'],context['neighbor_bytes_hex'],
                tuple((corner['vertex'],corner['row_hex']) for corner in context['corners']))
            if any(row[5] is None for row in spans):raise ValueError('unaligned validation word range')
            self.span_seeds[polygon]=(len(spans),b''.join(row[5] for row in spans))
        return self.span_seeds[polygon]

    def compact_seed(self,context_ids):
        # Owned immutable context bytes only. Repeated identical corner spans
        # may be present; pack_mailbox already deduplicates by address/value,
        # detects conflicts and enforces the final word/byte capacities.
        if self.base_span_seed is None:
            d=self.descriptor;p=d['pointers'];c=d['counts'];base=[]
            for key,index in (('polygons',1),('vertices',3),('vertex_indices',4),('neighbors',5)):
                for address,value in ((d['tree']+0x64+index*4,c[key]),(d['tree']+0x7c+index*4,p[key])):
                    if address%4 or not 0x10000<=address<=0xfffffffc:raise ValueError('validation address exceeds PE32 span')
                    base.append(struct.pack('<3I',address,4,value))
            self.base_span_seed=b''.join(base)
        parts=[self.base_span_seed];count=8
        for polygon in context_ids:
            n,blob=self.span_seed(polygon);count+=n;parts.append(blob)
        return count,b''.join(parts)


def _owned_geometry(geometry):
    descriptor=_descriptor(geometry);state=geometry.get('_worker_prepared_state')
    raw=tuple(geometry['raw'][k] for k in ('polygons','vertices','vertex_indices','neighbors','costs'))
    if state is None or state.descriptor!=descriptor or any(a is not b for a,b in zip(raw,state.raw)):
        state=geometry['_worker_prepared_state']=_PreparedGeometry(geometry,descriptor)
    return state


def metrics():
    info=_context_spans.cache_info()
    return dict(_METRICS,span_cache_hits=info.hits,span_cache_misses=info.misses,span_cache_entries=info.currsize)


def close(geometries=None):
    """Release owned host context caches; no native DLL/game process access."""
    if geometries is None:return
    values=geometries.values() if isinstance(geometries,dict) else geometries
    for geometry in values:
        geometry.pop('_worker_prepared_state',None)


def _prepared_nodes(answer,echo,path,base):
    """Validate canonical private node structure, then relocate integers only."""
    if answer.get('prepared_status')!='ready' or answer.get('prepared_base')!=0x10000 or answer.get('prepared_node_count')!=len(path):
        raise ValueError('worker prepared nodes unavailable')
    try:raw=bytearray.fromhex(answer['prepared_node_bytes_hex'])
    except (ValueError,TypeError,KeyError) as exc:raise ValueError('worker prepared node encoding') from exc
    if len(raw)!=len(path)*STRIDE:raise ValueError('worker prepared node byte count')
    nodes=[]
    for i,v in enumerate(struct.iter_unpack('<11I',raw)):
        expected=0 if i==0 else 0x10000+(i-1)*STRIDE
        if v[:2]!=(0,0) or v[2]!=expected or v[3]!=expected or v[4]!=path[i] or v[7]!=i:
            raise ValueError('worker prepared node structure')
        # These words were unpacked as uint32. IEEE754 exponent 255 is the
        # exact NaN/Inf test, without creating five Python floats per node.
        if any((x & 0x7f800000) == 0x7f800000 for x in (v[5],v[6],*v[8:11])):
            raise ValueError('worker prepared node nonfinite')
        if i==0 and (v[5:7]!=(0,0) or list(v[8:11])!=echo['xyz_bits'][:3]):
            raise ValueError('worker prepared start node')
        parent=0 if i==0 else base+(i-1)*STRIDE
        struct.pack_into('<2I',raw,i*STRIDE+8,parent,parent)
        nodes.append(dict(polygon=v[4],xyz_bits=list(v[8:11]),g_bits=v[5],f_bits=v[6],depth=v[7],address=base+i*STRIDE,parent=parent,previous=parent))
    _METRICS['worker_prepared_nodes']+=len(nodes);_METRICS['worker_prepared_relocations']+=1
    return nodes,bytes(raw)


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


def build_plan(request,answer,geometry,nodes_base,graph_generation,*,compact=False):
    """Return a rich JSON plan or compact publication input.

    A recorded retired request is valid historical input to this offline API.
    validate_current() separately rejects cancelled/retired/current echo drift.
    Compact holds owned numeric/canonical bytes and a tail-cost receipt field,
    not rich nodes. pack_mailbox validates and builds them before publication.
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
    # The path is already simple. An alternate terminal can leave the original
    # goal outside the path, but its material and ready row still need validation.
    goal=echo['goal']
    context_ids=path
    if path[-1]==goal:
        goal_index=len(path)-1
    elif goal in path:
        goal_index=path.index(goal)
    else:
        goal_index=len(path)
        context_ids=path+[goal]
    contexts=[state.context(geometry,p) for p in context_ids]
    for c in contexts:
        if c['material']>=len(costs):raise ValueError('material exceeds cost table')
    if any(costs[c['material']]<0 for c in contexts[1:len(path)]):raise ValueError('blocked candidate material')
    if echo['config30'] and any(c['region'] not in echo['allowed_regions'] for c in contexts[1:len(path)]):raise ValueError('candidate region not allowed')
    ready=request.get('ready_event')
    if ready is None:raise ValueError('original request ready event missing')
    if [ready[f'w{i}'] for i in range(7)]!=[echo['resource'],echo['tree'],descriptor['counts']['polygons'],
            descriptor['pointers']['polygons'],descriptor['pointers']['neighbors'],echo['start'],echo['goal']]:
        raise ValueError('ready map/request descriptor differs')
    for c,word in ((contexts[0],7),(contexts[goal_index],9)):
        row=c['degree']|c['material']<<8|c['region']<<16
        if (ready[f'w{word}'],ready[f'w{word+1}'])!=(row,c['first']):raise ValueError('ready endpoint row differs')
    if ready['w11']!=cost_bits[contexts[0]['material']] or ready['w12']!=cost_bits[contexts[goal_index]['material']] or ready['w13']!=echo['cost_object']:
        raise ValueError('ready cost selection differs')
    for i,step in enumerate(steps):
        current=contexts[i]
        if not isinstance(step['ordinal'],int) or not 0<=step['ordinal']<current['degree']:raise ValueError('portal ordinal out of range')
        if (len(step)!=3 or step.get('polygon')!=path[i] or step.get('destination')!=path[i+1]
                or current['neighbors'][step['ordinal']]!=path[i+1]):
            raise ValueError('portal topology mismatch')
    if compact:
        images,numeric=_prepare_compact(answer,path)
        final_bits=struct.unpack_from('<I',images,(len(path)-1)*(20 if numeric else STRIDE)+(4 if numeric else 24))[0]
        nodes=[dict(f_bits=final_bits)] # Only normal receipt's tail-cost field.
    else:nodes,images=_prepared_nodes(answer,echo,path,nodes_base)
    final_cost=number(nodes[-1]['f_bits'])
    if not compact and not math.isclose(final_cost,answer['cost'],rel_tol=1e-4,abs_tol=1e-3):
        raise ValueError('reconstructed simple-chain cost differs from worker')
    result=dict(schema=SCHEMA,request_echo=echo,graph_generation=graph_generation,map_descriptor=dict(descriptor,
                counts=dict(descriptor['counts']),pointers=dict(descriptor['pointers'])),
                node_stride=STRIDE,node_count=len(path),nodes_base=nodes_base,result_node=nodes_base+(len(path)-1)*STRIDE,
                nodes=nodes,polygon_path=list(path),portal_steps=steps,
                full_cost_bits=list(cost_bits),path_contexts=(contexts if compact else
                    [dict(c,vertex_ids=list(c['vertex_ids']),neighbors=list(c['neighbors']),
                        corners=[dict(corner) for corner in c['corners']]) for c in contexts]),
                reconstructed_final_cost=final_cost,worker_final_cost=answer['cost'],cost_delta=abs(final_cost-answer['cost']),
                scope='WORKER_PREPARED_SIMPLE_CHAIN_D9740_INPUT_PLAN_NO_LIVE_ADOPTION',
                limitations=['Numeric preparation executes in the worker; the host relocates integer pointers only.',
                    'parent and previous coincide only by this simple-new-chain restriction.',
                    'Float32 stores with double expressions approximate native x87, not byte equivalence.',
                    'Used path rows/corners/neighbors and full costs do not prove whole-map epoch or optimality.',
                    'Opaque +0/+4 are zero; fake nodes must never enter native pools/free lists or asynchronous lifetimes.'])
    if compact:
        # The controller owns these cache entries; no game pointer or current
        # value is cached. Retain contexts for the rare exact capacity-error
        # reconstruction, while avoiding normal publication deep copies.
        result['_numeric_node_bytes' if numeric else '_canonical_node_bytes']=images
        result['_worker_cost']=answer['cost']
        result['_validation_span_seed']=state.compact_seed(context_ids)
    else:result['node_bytes_hex']=images.hex()
    return result


def validate_current(plan,current_echo,geometry,graph_generation,*,canceled,retired,debug_recompute=False):
    """Explicit expensive offline debug oracle; never called by live build_plan.

    The caller supplies a fresh native-owner observation, not an old request
    dict copied from the plan. This pure function cannot prove its freshness.
    """
    if not debug_recompute:raise ValueError('offline oracle requires explicit debug_recompute=True')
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
    import importlib.util
    spec=importlib.util.spec_from_file_location('_prepared_debug_oracle',Path(__file__).with_name('debug_oracle.py'))
    oracle=importlib.util.module_from_spec(spec);spec.loader.exec_module(oracle)
    nodes,images=oracle._nodes(plan['request_echo'],plan['polygon_path'],plan['portal_steps'],contexts,[number(x) for x in plan['full_cost_bits']],plan['nodes_base'])
    if nodes!=plan['nodes'] or images.hex()!=plan['node_bytes_hex'] or nodes[-1]['address']!=plan['result_node']:
        raise ValueError('plan node image modified')
    return True


@lru_cache(maxsize=4096)
def _context_spans(polygon_pointer,index_pointer,neighbor_pointer,vertex_pointer,polygon,row_hex,first,index_hex,neighbor_hex,corners):
    result=[]
    def add(address,hex_value,kind):
        raw=bytes.fromhex(hex_value)
        if not 0x10000<=address or address+len(raw)>0x100000000:raise ValueError('validation address exceeds PE32 span')
        # One bounded context cache serves both public dictionary spans and
        # the selected product's binary seed projection.
        seed=None if (address|len(raw))&3 else struct.pack('<2I',address,len(raw))+raw
        result.append((address,len(raw),raw.hex(),kind,raw,seed))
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
        for address,size,hex_value,kind,raw,seed in _context_spans(p['polygons'],p['vertex_indices'],p['neighbors'],p['vertices'],
            context['polygon'],context['row_hex'],context['first'],context['vertex_index_bytes_hex'],context['neighbor_bytes_hex'],
            tuple((corner['vertex'],corner['row_hex']) for corner in context['corners'])):
            add_hex(address,size,hex_value,kind)
    return dict(spans=spans,cost_table=dict(object=d['cost_object'],begin_offset=4,end_offset=8,capacity_offset=12,
                pointer_stride=4,record_value_offset=0,expected_count=d['cost_count'],expected_bits=plan['full_cost_bits'],
                contract='Read begin/end/cap, validate ordered aligned size, then each nonnull DWORD record pointer and its float bits; do not use capacity as count.'),
                request_echo=plan['request_echo'],graph_generation=plan['graph_generation'],strict_whole_map_epoch=False)


def validation_span_seed(plan):
    """Ordered/deduplicated typed spans without per-publication dict/hex work.

    Actual read freshness, overlapping-word conflicts and representation limits
    remain the native packer's responsibility. No live state is cached.
    """
    d=plan['map_descriptor'];p=d['pointers'];c=d['counts'];parts=[];seen=set()
    def add(address,raw):
        size=len(raw)
        if not 0x10000<=address or address+size>0x100000000:raise ValueError('validation address exceeds PE32 span')
        if address%4 or size%4:raise ValueError('unaligned validation word range')
        key=(address,size,raw)
        if key not in seen:seen.add(key);parts.append(struct.pack('<2I',address,size)+raw)
    for key,index in (('polygons',1),('vertices',3),('vertex_indices',4),('neighbors',5)):
        for address,value in ((d['tree']+0x64+index*4,c[key]),(d['tree']+0x7c+index*4,p[key])):
            add(address,struct.pack('<I',value))
    for context in plan['path_contexts']:
        for address,size,hex_value,kind,raw,seed in _context_spans(p['polygons'],p['vertex_indices'],p['neighbors'],p['vertices'],
            context['polygon'],context['row_hex'],context['first'],context['vertex_index_bytes_hex'],context['neighbor_bytes_hex'],
            tuple((corner['vertex'],corner['row_hex']) for corner in context['corners'])):
            if seed is None:raise ValueError('unaligned validation word range')
            key=(address,size,raw)
            if key not in seen:seen.add(key);parts.append(seed)
    return len(parts),b''.join(parts)
