"""Check conservative static bounds and ordering against a mesh-order scan."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import sys
import tempfile
import zipfile

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[2] /
                       'work/bf2-native/Host/Resources/SmokeSupport/vendor/core'))
from bf2.bf2_collmesh import BF2CollMesh


def run(mesh):
    verts = np.array([list(v) for v in mesh.verts])
    faces = verts[[list(f.verts) for f in mesh.faces]]
    lo, hi = faces.min(axis=1), faces.max(axis=1)
    rng = np.random.default_rng(173)
    rays = []
    for _ in range(256):
        a = verts[rng.integers(len(verts))] + [0, 1.55, 0]
        for distance in (0, 2, 8, 16, 32, 64, 128, 256):
            rays.append((a, a + rng.uniform(-distance, distance, 3)))

    def query(a, b, ids):
        delta = b - a
        t0 = np.zeros(len(ids))
        t1 = np.ones(len(ids))
        for axis in range(3):
            if delta[axis] == 0:
                t0[(lo[ids, axis] > a[axis]) | (hi[ids, axis] < a[axis])] = 2
            else:
                u = (lo[ids, axis] - a[axis]) / delta[axis]
                v = (hi[ids, axis] - a[axis]) / delta[axis]
                t0 = np.maximum(t0, np.minimum(u, v))
                t1 = np.minimum(t1, np.maximum(u, v))
        return ids[t0 <= t1]

    def shadow():
        order = lo[:, 0].argsort(kind='stable')
        keys = lo[order, 0]
        results = []
        work = 0
        for a, b in rays:
            ids = order[:keys.searchsorted(max(a[0], b[0]), side='right')]
            keep = ids[np.all((hi[ids] >= np.minimum(a, b)) & (lo[ids] <= np.maximum(a, b)), axis=1)]
            work += len(keep)
            results.append(query(a, b, keep))
        return results, work

    with ThreadPoolExecutor(1) as pool:
        future = pool.submit(shadow)
        baseline = [query(a, b, np.arange(len(lo))) for a, b in rays]
        results, work = future.result()
    different = sum(not np.array_equal(x, y) for x, y in zip(results, baseline))
    print(len(lo), 'boxes', len(rays), 'rays', different, 'raw order differences',
          work, 'slab tests out of', len(rays) * len(lo))
    for i, expected in enumerate(baseline):
        if not np.array_equal(np.sort(results[i]), expected):
            raise ValueError(f'Candidate mismatch on ray {i}')
    print('Mesh-order comparison passed')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('game', type=Path)
    parser.add_argument('--scratch', type=Path, required=True)
    args = parser.parse_args()
    member = 'staticobjects/Castle/NavmeshFloor/Meshes/navmeshfloor.collisionmesh'
    with tempfile.TemporaryDirectory(dir=args.scratch) as tmp:
        path = Path(tmp) / 'floor.collisionmesh'
        with zipfile.ZipFile(args.game / 'mods/pw/levels/Aoppo/OS.zip') as z:
            path.write_bytes(z.read(member))
        run(next(c for c in BF2CollMesh(str(path)).geom_parts[0].geoms[0].cols if c.col_type == 2))
