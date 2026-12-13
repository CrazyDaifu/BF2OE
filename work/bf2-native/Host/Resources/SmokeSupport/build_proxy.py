"""Generate original collision geometry for an offline native-occluder experiment.

Uses the pinned MIT bf2-blender writer/reader; no PR mesh bytes are copied.
Raw collision type and material slot do not imply an AI-only engine category.
"""
from __future__ import annotations
import argparse
from collections import Counter
import json
import math
from pathlib import Path
import struct
import sys

HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[2]
DEFAULT_OUT=ROOT/'temp/ai-native-occluder-20261105/assets'
PARSER_COMMIT='edde65b9a8adee75ce7707dcc7ac36c5360b5942'
PARSER_CORE=HERE/'vendor/core'


def format_library(core=PARSER_CORE):
    core=Path(core).resolve()
    path=core/'bf2/bf2_collmesh.py'
    if not path.is_file():raise ValueError(f'pinned format library unavailable: {path}')
    sys.path.insert(0,str(core))
    from bf2 import bf2_collmesh as library
    if Path(library.__file__).resolve()!=path:raise ValueError('another bf2 format module is already loaded')
    return library


def dimensions(values):
    values=tuple(float(v) for v in values)
    if len(values)!=3 or not all(math.isfinite(v) and .01<=v<=100 for v in values):
        raise ValueError('half extents must be finite, positive, and within 0.01..100m')
    return values


def box(half_extents):
    x,y,z=dimensions(half_extents)
    vertices=[(-x,-y,-z),(x,-y,-z),(x,y,-z),(-x,y,-z),(-x,-y,z),(x,-y,z),(x,y,z),(-x,y,z)]
    faces=[(0,3,2),(0,2,1),(4,5,6),(4,6,7),(0,4,7),(0,7,3),
           (1,2,6),(1,6,5),(0,1,5),(0,5,4),(3,7,6),(3,6,2)]
    return vertices,faces


def prism(half_extents,sides=8):
    x,y,z=dimensions(half_extents)
    if not 3<=sides<=32:raise ValueError('prism sides outside 3..32')
    vertices=[(x*math.cos(2*math.pi*i/sides),h,z*math.sin(2*math.pi*i/sides)) for h in (-y,y) for i in range(sides)]
    vertices.extend([(0.,-y,0.),(0.,y,0.)]);bottom,top=2*sides,2*sides+1
    faces=[]
    for i in range(sides):
        j=(i+1)%sides
        faces.extend([(i,sides+j,j),(i,sides+i,sides+j),(bottom,i,j),(top,sides+j,sides+i)])
    return vertices,faces


def screens(half_extents):
    """Outer box plus six coarse internal planes, each explicitly front/back.

    These are triangle screens, not a continuous density volume. Keeping each
    face's opposite winding supplies geometric facing coverage from either side.
    """
    x,y,z=dimensions(half_extents);vertices,faces=box((x,y,z))
    def add_quad(points):
        start=len(vertices);vertices.extend(points)
        front=[(start,start+1,start+2),(start,start+2,start+3)]
        faces.extend(front);faces.extend(tuple(reversed(f)) for f in front)
    for at in (-.5*x,0.,.5*x):
        add_quad([(at,-y,-z),(at,y,-z),(at,y,z),(at,-y,z)])
    for at in (-.5*z,0.,.5*z):
        add_quad([(-x,-y,at),(x,-y,at),(x,y,at),(-x,y,at)])
    return vertices,faces


def sub(a,b):return tuple(x-y for x,y in zip(a,b))
def cross(a,b):return (a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0])
def dot(a,b):return sum(x*y for x,y in zip(a,b))


def geometry_report(vertices,faces,*,require_closed=True):
    """Validate triangles; optionally require a closed outward two-manifold."""
    if any(len(v)!=3 or not all(math.isfinite(x) for x in v) for v in vertices):raise ValueError('nonfinite vertex')
    edges=Counter();directions=Counter();volume=0.
    for face in faces:
        if len(set(face))!=3 or any(not 0<=i<len(vertices) for i in face):raise ValueError('invalid triangle index')
        a,b,c=(vertices[i] for i in face)
        if dot(cross(sub(b,a),sub(c,a)),cross(sub(b,a),sub(c,a)))<=1e-12:raise ValueError('degenerate triangle')
        volume+=dot(a,cross(b,c))/6
        for i,j in zip(face,face[1:]+face[:1]):
            edges[tuple(sorted((i,j)))]+=1;directions[(i,j)]+=1
    closed=all(n==2 for n in edges.values())
    consistent=all(directions[(a,b)]==directions[(b,a)] for a,b in directions)
    if require_closed and not closed:raise ValueError('mesh is not a closed two-manifold')
    if require_closed and not consistent:raise ValueError('inconsistent winding')
    if require_closed and volume<=0:raise ValueError('mesh winding is not outward')
    return dict(vertices=len(vertices),faces=len(faces),edges=len(edges),euler=len(vertices)-len(edges)+len(faces),signed_volume_m3=volume,
                closed_two_manifold=closed,outward_winding=(volume>0 and consistent) if closed else None,
                topology_scope='Closed-shell check' if require_closed else 'Outer shell plus deliberately coincident double-sided internal faces; no overall manifold claim')



def segment_hits(vertices,faces,start,end,*,front_faces_only=False):
    """Pure two-sided triangle check; not a native query or material predicate."""
    direction=sub(end,start);fractions=[]
    for ia,ib,ic in faces:
        a,b,c=(vertices[i] for i in (ia,ib,ic));e1,e2=sub(b,a),sub(c,a);p=cross(direction,e2);det=dot(e1,p)
        if abs(det)<1e-10 or (front_faces_only and det<0):continue
        tvec=sub(start,a);u=dot(tvec,p)/det
        if not -1e-9<=u<=1+1e-9:continue
        q=cross(tvec,e1);v=dot(direction,q)/det
        if v<-1e-9 or u+v>1+1e-9:continue
        t=dot(e2,q)/det
        if 0<=t<=1:fractions.append(t)
    # Shared triangle edges/vertices must not count as extra shell crossings.
    unique=[]
    for t in sorted(fractions):
        if not unique or abs(t-unique[-1])>1e-7:unique.append(t)
    return unique


def screen_bsp(lib, col, vertices):
    # Each screen lies in an axis plane. Split between screens; triangles
    # spanning the split must be reachable from both children. Leaf counts
    # in BF2's on-disk format use one byte.
    bounds = [tuple((min(vertices[i][a] for i in face.verts),
                     max(vertices[i][a] for i in face.verts)) for a in range(3)) for face in col.faces]
    leaf_limit = max(36, min(240, len(col.faces) // 4))
    def partition(indices):
        planes = [sorted({bounds[i][a][0] for i in indices if bounds[i][a][0] == bounds[i][a][1]})
                  for a in range(3)]
        axis = max(range(3), key=lambda a: len(planes[a]))
        values = planes[axis]
        if len(values) < 2:
            raise ValueError('cannot split smoke screens')
        middle = len(values) // 2
        split = (values[middle-1]+values[middle])/2
        node = lib.BSP.Node(split, axis)
        groups = ([i for i in indices if bounds[i][axis][0] <= split],
                  [i for i in indices if bounds[i][axis][1] >= split])
        for side, group in enumerate(groups):
            if len(group) > leaf_limit:
                node.children[side] = partition(group)
            else:
                node.faces[side] = [col.faces[i] for i in group]
        return node
    lo, hi = lib.calc_bounds(col.verts)
    return lib.BSP(lo, hi, partition(range(len(col.faces))))


def write_mesh(path,vertices,faces,*,collision_type=0,material_slot=0,core=PARSER_CORE,allow_internal_screens=False):
    if type(collision_type) is not int or not 0<=collision_type<=3:raise ValueError('raw collision type outside 0..3')
    if type(material_slot) is not int or not 0<=material_slot<=65535:raise ValueError('material slot outside uint16')
    topology=geometry_report(vertices,faces,require_closed=not allow_internal_screens);lib=format_library(core)
    col=lib.Col();col.col_type=collision_type
    col.verts=[lib.Vec3(*v) for v in vertices]
    col.faces=[lib.Face(tuple(f),material_slot) for f in faces];col.vert_materials=[material_slot]*len(vertices)
    geom=lib.Geom();geom.cols=[col];part=lib.GeomPart();part.geoms=[geom]
    mesh=lib.BF2CollMesh(name=Path(path).stem);mesh.geom_parts=[part]
    path=Path(path);path.parent.mkdir(parents=True,exist_ok=True)
    if allow_internal_screens and len(faces)>48:
        col.bsp=screen_bsp(lib,col,vertices)
    mesh.export(str(path),update_bsp=col.bsp is None)
    loaded=lib.BF2CollMesh(str(path)) # Reader rejects trailing data, not just header.
    actual=loaded.geom_parts[0].geoms[0].cols[0]
    assert len(loaded.geom_parts)==1 and len(loaded.geom_parts[0].geoms)==1 and len(loaded.geom_parts[0].geoms[0].cols)==1
    assert actual.col_type==collision_type and all(f.material==material_slot for f in actual.faces)
    assert len(actual.verts)==len(vertices) and len(actual.faces)==len(faces) and actual.bsp is not None
    av=[tuple(v) for v in actual.verts];af=[f.verts for f in actual.faces];geometry_report(av,af,require_closed=not allow_internal_screens)
    refs=[];nodes=0
    def visit(node):
        nonlocal nodes
        nodes+=1
        for i in range(2):
            if node.children[i] is not None:visit(node.children[i])
            else:refs.extend(id(f) for f in node.faces[i])
    visit(actual.bsp.root)
    assert set(refs)==set(id(f) for f in actual.faces)
    data=path.read_bytes();assert struct.unpack_from('<II',data)==(0,10)
    return dict(path=str(path),bytes=len(data),version=[0,10],collision_type_raw=collision_type,material_slot_raw=material_slot,
                parts=1,geometries=1,collision_channels=1,bsp_nodes=nodes,bsp_face_refs=len(refs),face_adjacency_entries=len(actual.face_adj),
                bounds=[tuple(actual.min),tuple(actual.max)],format_readback_exact_eof=True,topology=topology)


def template_draft(name):
    # No PR PCO/Armor/spawner parameters or source mesh bytes are copied.
    return f"""rem OFFLINE DRAFT: not loaded or gameplay-validated.
rem A runtime owner must create, position, register, and explicitly remove the object.
rem Raw collision type/material have not established AI-only or projectile behavior.
CollisionManager.createTemplate {name}
ObjectTemplate.create SimpleObject {name}
ObjectTemplate.collisionMesh {name}
ObjectTemplate.hasMobilePhysics 0
ObjectTemplate.hasCollisionPhysics 0
rem No geometry, Armor, network, spawner, or material mapping is assumed here.
rem In particular, hasCollisionPhysics 0 does NOT prove that only AI rays are blocked.
"""


def build(out=DEFAULT_OUT,*,half_extents=(6.,3.,6.),collision_type=0,material_slot=0,core=PARSER_CORE,include_screens=False):
    out=Path(out).resolve()
    if not (out.is_relative_to(ROOT/'temp') or out.is_relative_to(HERE)):
        raise ValueError('research output must remain in project temp or this candidate')
    out.mkdir(parents=True,exist_ok=True);profiles=[]
    makers=[('box',box),('octagonal_prism',prism)]
    if include_screens:makers.append(('screens',screens))
    for shape,maker in makers:
        vertices,faces=maker(half_extents);name='bf2ai_smoke_'+shape;folder=out/name
        item=write_mesh(folder/'meshes'/(name+'.collisionmesh'),vertices,faces,collision_type=collision_type,material_slot=material_slot,core=core,allow_internal_screens=shape=='screens')
        (folder/(name+'.con.draft')).write_text(template_draft(name),'utf-8')
        hx,hy,hz=dimensions(half_extents)
        probe_y=hy*.041
        examples=[('outside_through_center',(-hx-2,probe_y,0),(hx+2,probe_y,0)),
                  ('outside_clear',(-hx-2,hy+2,0),(hx+2,hy+2,0)),
                  ('outside_to_inside',(-hx-2,probe_y,0),(0,probe_y,0)),
                  ('inside_to_inside',(-hx*.1,probe_y,hz*.1),(hx*.1,probe_y,hz*.1))]
        if shape=='screens':examples.extend([('inside_across_screen',(-hx*.2,probe_y,hz*.1),(hx*.2,probe_y,hz*.1)),('inside_same_gap',(-hx*.3,probe_y,hz*.1),(-hx*.2,probe_y,hz*.2))])
        item.update(shape=shape,internal_double_sided_planes=6 if shape=='screens' else 0,template_draft=str(folder/(name+'.con.draft')),two_sided_geometry_probes=[dict(name=n,start=a,end=b,shell_crossings=segment_hits(vertices,faces,a,b)) for n,a,b in examples])
        if shape=='screens':
            item['front_facing_geometry_probes']=[dict(name=n,start=a,end=b,shell_crossings=segment_hits(vertices,faces,a,b,front_faces_only=True)) for n,a,b in examples]
        profiles.append(item)
    result=dict(scope='Original generated geometry; offline FORMAT/topology only. Not native registration, query-category, material, physics, cleanup, AI or gameplay acceptance.',
                third_party_reader_writer=str(Path(core)/'bf2/bf2_collmesh.py'),third_party_commit=PARSER_COMMIT,
                pr_asset_bytes_copied=False,default_type_reason='raw type0 matches the existing PR format example only; native role must be verified',
                required_runtime_contracts=['asset mount/load','template registration','owner-thread instance creation and transform','query-category and material mapping','explicit expiry/removal and map teardown'],
                shell_limitation='A closed shell has no triangle crossing for both endpoints inside. Optional internal screens cover crossings but rays wholly within the same gap can remain clear. Native material/facing behavior still requires testing.',profiles=profiles)
    (out/'ASSETS.json').write_text(json.dumps(result,ensure_ascii=False,indent=2)+'\n','utf-8')
    return result


def main(argv=None):
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--out',type=Path,default=DEFAULT_OUT)
    p.add_argument('--half-extents',type=float,nargs=3,default=(6.,3.,6.),metavar=('X','Y','Z'))
    p.add_argument('--collision-type',type=int,choices=range(4),default=0,help='Raw unproven category, not an AI-only label')
    p.add_argument('--material-slot',type=int,default=0);p.add_argument('--parser-core',type=Path,default=PARSER_CORE)
    p.add_argument('--include-screens',action='store_true',help='Add a separate outer-shell plus internal double-sided screens profile')
    a=p.parse_args(argv);r=build(a.out,half_extents=a.half_extents,collision_type=a.collision_type,material_slot=a.material_slot,core=a.parser_core,include_screens=a.include_screens)
    print(json.dumps(dict(status='offline_format_ready',profiles=[dict(shape=i['shape'],bytes=i['bytes'],faces=i['topology']['faces']) for i in r['profiles']],report=str(a.out/'ASSETS.json')),ensure_ascii=False))

if __name__=='__main__':main()
