"""Explicit offline debug oracle; not imported by the live prepared-plan path."""
import math
import struct
STRIDE=0x2C
def f32(value):return struct.unpack('<f',struct.pack('<f',value))[0]
def bits(value):return struct.unpack('<I',struct.pack('<f',value))[0]
def number(value):return struct.unpack('<f',struct.pack('<I',value))[0]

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


