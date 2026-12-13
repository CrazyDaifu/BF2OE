"""Bounded endpoint-only material observations from an existing ready event."""
import struct

class MaterialError(ValueError):pass

def canonical(values,start,goal,rows,cost_count):
    if not isinstance(values,list) or len(values)>2:raise MaterialError('material_override_shape')
    result=[];previous=-1
    for value in values:
        if not isinstance(value,dict) or set(value)!={'polygon','before','after'}:
            raise MaterialError('material_override_shape')
        polygon,before,after=(value[k] for k in ('polygon','before','after'))
        if any(type(v) is not int for v in (polygon,before,after)) or polygon<=previous or polygon not in (start,goal):
            raise MaterialError('material_override_order_or_endpoint')
        if not 0<=polygon<len(rows) or before!=rows[polygon][1] or not 0<=after<cost_count or before==after:
            raise MaterialError('material_override_baseline_or_value')
        result.append(dict(polygon=polygon,before=before,after=after));previous=polygon
    return result

def from_ready(request,event,map_data):
    if map_data is None:raise MaterialError('unprepared_map_or_cost')
    entry=map_data['entry'];rows=map_data['rows'];costs=map_data['cost_bits']
    if (request['tree'],request['start'],request['goal'],request['cost_object'])!=(event['w1'],event['w5'],event['w6'],event['w13']):
        raise MaterialError('ready_identity_changed')
    if (event['w2'],event['w3'],event['w4'])!=(entry['counts']['polygons'],entry['polygon_array'],entry['neighbor_array']):
        raise MaterialError('map_descriptor_changed')
    observed={};patches=[]
    for polygon,row,first,cost in ((request['start'],event['w7'],event['w8'],event['w11']),
            (request['goal'],event['w9'],event['w10'],event['w12'])):
        if type(polygon) is not int or not 0<=polygon<len(rows):raise MaterialError('endpoint_outside_map')
        if type(row) is not int or not 0<=row<=0xffffffff:raise MaterialError('endpoint_row_changed')
        degree,before,region,offset=rows[polygon];after=(row>>8)&255
        if (row&0xffff00ff,first)!=(degree|(region<<16),offset):raise MaterialError('endpoint_row_changed')
        if after>=len(costs):raise MaterialError('endpoint_material_outside_cost')
        if cost!=costs[after]:raise MaterialError('endpoint_cost_changed')
        if polygon in observed and observed[polygon]!=after:raise MaterialError('endpoint_material_conflict')
        observed[polygon]=after
        if after!=before and not any(p['polygon']==polygon for p in patches):
            patches.append(dict(polygon=polygon,before=before,after=after))
    patches.sort(key=lambda p:p['polygon'])
    return canonical(patches,request['start'],request['goal'],rows,len(costs))

class PatchedRows:
    def __init__(self,rows,patches):self.rows=rows;self.materials={p['polygon']:p['after'] for p in patches}
    def __len__(self):return len(self.rows)
    def __getitem__(self,index):
        row=self.rows[index]
        if index not in self.materials:return row
        return row[0],self.materials[index],row[2],row[3]

class PackedRows:
    def __init__(self,raw):
        if len(raw)%20:raise MaterialError('owned_polygon_byte_count')
        self.raw=raw
    def __len__(self):return len(self.raw)//20
    def __getitem__(self,index):
        if not 0<=index<len(self):raise IndexError(index)
        return struct.unpack_from('<BBHI',self.raw,index*20)

def bound_overrides(request,geometry,answer=None):
    entry=geometry['entry'];rows=PackedRows(geometry['raw']['polygons']);raw=geometry['raw']['costs']
    if len(raw)%4:raise MaterialError('owned_cost_byte_count')
    costs=struct.unpack('<'+'I'*(len(raw)//4),raw)
    values=canonical(request.get('material_overrides'),request['start'],request['goal'],rows,len(costs))
    expected=from_ready(request,request['ready_event'],dict(entry=entry,rows=rows,cost_bits=costs))
    if values!=expected:raise MaterialError('request_material_ready_binding')
    if answer is not None:
        returned=canonical(answer.get('material_overrides'),request['start'],request['goal'],rows,len(costs))
        if returned!=values:raise MaterialError('worker_material_echo')
    return values

def geometry_view(request,geometry,answer=None,*,immutable=False):
    patches=bound_overrides(request,geometry,answer)
    if not patches:return geometry,patches
    polygons=bytearray(geometry['raw']['polygons']) # One hot full-array copy, no variant cache.
    for patch in patches:polygons[patch['polygon']*20+1]=patch['after']
    if immutable:polygons=bytes(polygons) # Offline native oracle needs immutable ctypes input.
    raw=dict(geometry['raw']);raw['polygons']=polygons
    return dict(entry=geometry['entry'],raw=raw),patches
