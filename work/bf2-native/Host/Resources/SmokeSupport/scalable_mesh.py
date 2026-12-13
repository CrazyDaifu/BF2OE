"""Build a smoke shell with distance-spaced internal screens, offline only.

Lengths are local BF2 units; the project treats one unit as approximately one
metre. This module derives no dimensions from particle-system fields and does
not install or register a resource. The geometry is a box with internal
double-sided screens, not an opaque continuous volume.
"""
from __future__ import annotations

import importlib.util
import math
import struct
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent
MAKER_PATH = ROOT / 'build_proxy.py'


def _maker():
    spec = importlib.util.spec_from_file_location('bf2_smoke_scalable_format_writer', MAKER_PATH)
    if spec is None or spec.loader is None:
        raise RuntimeError('BF2 collisionmesh writer is unavailable')
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


MAX_CELL_EDGE = 2.0


def _cuts(half_extent):
    cells = math.ceil(2 * half_extent / MAX_CELL_EDGE)
    return (half_extent * (2 * i / cells - 1) for i in range(1, cells))


def geometry(half_extents):
    """Use the fewest equally spaced cuts per axis for the cell edge limit."""
    maker = _maker()
    x, y, z = maker.dimensions(half_extents)
    vertices, faces = maker.box((x, y, z))

    def quad(points):
        i = len(vertices)
        vertices.extend(points)
        front = [(i, i + 1, i + 2), (i, i + 2, i + 3)]
        faces.extend(front)
        faces.extend(tuple(reversed(f)) for f in front)

    for at in _cuts(x):
        quad([(at, -y, -z), (at, y, -z), (at, y, z), (at, -y, z)])
    for at in _cuts(z):
        quad([(-x, -y, at), (x, -y, at), (x, y, at), (-x, y, at)])
    for at in _cuts(y):
        quad([(-x, at, -z), (x, at, -z), (x, at, z), (-x, at, z)])
    return vertices, faces


def generate_bytes(half_extents, scratch_root=ROOT, cache=None, *, center=(0.0, 0.0, 0.0)):
    """Rebuild binary data and validate vertices, bounds, BSP and adjacency.

    Uses the existing BF2 reader/writer dependency and writes only to a unique
    temporary directory under scratch_root, removed before return.
    """
    maker = _maker()
    extents = maker.dimensions(half_extents)
    center = tuple(float(value) for value in center)
    if len(center) != 3 or any(not math.isfinite(o) or abs(o) + h > 100.0001 for o, h in zip(center, extents)):
        raise ValueError('invalid smoke mesh center or bounds')
    key = (extents, center)
    if cache is not None and key in cache:
        return cache[key]
    vertices, faces = geometry(extents)
    if any(center):
        vertices = [tuple(x + o for x, o in zip(point, center)) for point in vertices]
    scratch_root = Path(scratch_root)
    scratch_root.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='mesh-', dir=scratch_root) as folder:
        path = Path(folder) / 'smoke.collisionmesh'
        maker.write_mesh(path, vertices, faces, allow_internal_screens=True)
        data = path.read_bytes()
        parsed = maker.format_library().BF2CollMesh(str(path))
        if len(parsed.geom_parts) != 1 or len(parsed.geom_parts[0].geoms) != 1:
            raise ValueError('unexpected geometry')
        cols = parsed.geom_parts[0].geoms[0].cols
        if len(cols) != 1 or cols[0].col_type != 0:
            raise ValueError('unexpected collision layer')
        col = cols[0]
        expected_min = [struct.unpack('<f', struct.pack('<f', o - h))[0] for o, h in zip(center, extents)]
        expected_max = [struct.unpack('<f', struct.pack('<f', o + h))[0] for o, h in zip(center, extents)]
        if list(col.min) != expected_min or list(col.max) != expected_max:
            raise ValueError('serialized bounds do not match extents')
        vv = [tuple(v) for v in col.verts]
        ff = [tuple(f.verts) for f in col.faces]
        if vv != [tuple(struct.unpack('<3f', struct.pack('<3f', *point))) for point in vertices] or ff != faces:
            raise ValueError('unexpected topology counts')
        if any(min(v[i] for v in vv) != col.min[i] or max(v[i] for v in vv) != col.max[i] for i in range(3)):
            raise ValueError('bounds do not enclose precisely the mesh vertices')
        if any(f.material != 0 for f in col.faces) or len(col.vert_materials) != len(vv) or any(col.vert_materials):
            raise ValueError('unexpected material slots')
        if col.bsp is None or len(col.face_adj) != 3 * len(ff):
            raise ValueError('missing BSP or adjacency')
        for i, face in enumerate(ff):
            edges = ((face[0], face[1]), (face[1], face[2]), (face[0], face[2]))
            for edge, neighbor in zip(edges, col.face_adj[3*i:3*i+3]):
                if neighbor < 0 or neighbor >= len(ff) or neighbor == i or not set(edge).issubset(ff[neighbor]):
                    raise ValueError('invalid face adjacency')
    if cache is not None and len(cache) < 32:
        cache[key] = data
    return data
