"""Owned V022 cluster inputs. All indices are derived from actual native reads."""
import json
import math
from pathlib import Path
import struct

STRIDES = dict(polygons=20, cluster_polygons=4, clusters=16, portals=20, weights=4, costs=4)
MAX_BYTES = 64 * 1024 * 1024


class Graph:
    def __init__(self, metadata, arrays):
        self.metadata = dict(metadata)
        self.counts = dict(metadata['counts'])
        self.selector = int(metadata['selector'])
        if not 0 <= self.selector <= 65535: raise ValueError('selector range')
        if any(len(arrays[k]) != self.counts[k] * stride for k, stride in STRIDES.items()):
            raise ValueError('owned array size mismatch')
        if sum(map(len, arrays.values())) > MAX_BYTES: raise ValueError('owned graph exceeds bound')
        self.polygons = bytes(arrays['polygons'])
        self.cluster_polygons = tuple(v[0] for v in struct.iter_unpack('<I', arrays['cluster_polygons']))
        self.clusters = tuple(dict(first_polygon=v[0], polygon_count=v[1], first_portal=v[2],
                                   degree=v[3], first_cost=v[4], enabled=v[5], opaque=v[6])
                              for v in struct.iter_unpack('<IIHHHBB', arrays['clusters']))
        self.portals = tuple(dict(xyz=tuple(v[:3]), destination=v[3], opaque=v[4], polygon_id=v[5])
                             for v in struct.iter_unpack('<3fHHI', arrays['portals']))
        self.weights = tuple(v[0] for v in struct.iter_unpack('<f', arrays['weights']))
        self.costs = tuple(v[0] for v in struct.iter_unpack('<f', arrays['costs']))
        self.validate()

    @classmethod
    def from_snapshot(cls, snapshot_json, map_index=0):
        path = Path(snapshot_json)
        document = json.loads(path.read_text(encoding='utf-8'))
        if document.get('schema') != 'BF2CLUSTER_OWNED_V1': raise ValueError('cluster snapshot schema')
        metadata = document['maps'][map_index]
        arrays = {}
        for key in STRIDES:
            file = path.parent / metadata['files'][key]
            if file.resolve().parent != path.parent.resolve(): raise ValueError('snapshot file escapes directory')
            arrays[key] = file.read_bytes()
        return cls(metadata, arrays)

    def validate(self):
        if not self.clusters or len(self.clusters) > 65535: raise ValueError('cluster count bound')
        if any(p >= self.counts['polygons'] for p in self.cluster_polygons): raise ValueError('cluster polygon ID')
        if not all(math.isfinite(v) for v in self.weights + self.costs): raise ValueError('nonfinite owned cost')
        for i, row in enumerate(self.clusters):
            if row['first_polygon'] + row['polygon_count'] > len(self.cluster_polygons): raise ValueError('cluster polygon span')
            n = row['degree']
            if n > 512 or n * (n - 1) // 2 > 65535: raise ValueError('unsupported native triangular overflow')
            if row['first_portal'] + n * (self.selector + 1) > len(self.portals): raise ValueError('selector portal span')
            for ordinal in range(n):
                portal = self.portal(i, ordinal)
                if portal['destination'] != 65535 and portal['destination'] >= len(self.clusters): raise ValueError('portal destination')
                if not all(math.isfinite(v) for v in portal['xyz']): raise ValueError('nonfinite portal XYZ')
            if n >= 2:
                tri = n * (n - 1) // 2
                if row['first_cost'] + tri * (self.selector + 1) > len(self.weights): raise ValueError('selector paircost span')

    def portal(self, cluster, ordinal, selector=None):
        row = self.clusters[cluster]
        if not 0 <= ordinal < row['degree']: raise ValueError('portal ordinal')
        selector = self.selector if selector is None else selector
        if not 0 <= selector <= 65535: raise ValueError('selector range')
        index = row['first_portal'] + row['degree'] * selector + ordinal
        if not 0 <= index < len(self.portals): raise ValueError('portal index')
        return self.portals[index]

    def pair_cost(self, cluster, incoming, outgoing, selector=None):
        row = self.clusters[cluster]
        n = row['degree']
        if not 0 <= incoming < n or not 0 <= outgoing < n: raise ValueError('paircost ordinal')
        selector = self.selector if selector is None else selector
        if not 0 <= selector <= 65535: raise ValueError('selector range')
        lo, hi = sorted((incoming, outgoing))
        tri = n * (n - 1) // 2
        tail_n = (n - lo) & 65535
        relative = (tri - tail_n * (tail_n - 1) // 2 - lo + hi) & 65535
        index = row['first_cost'] + (tri & 65535) * selector + relative - 1
        if not 0 <= index < len(self.weights): raise ValueError('paircost index')
        return self.weights[index]

    def reverse_ordinal(self, source_portal, selector=None):
        destination = source_portal['destination']
        if destination == 65535: return 65535
        if not 0 <= destination < len(self.clusters): raise ValueError('reverse destination')
        for ordinal in range(self.clusters[destination]['degree']):
            candidate = self.portal(destination, ordinal, selector)
            if candidate['polygon_id'] != source_portal['polygon_id']: continue
            distance2 = sum((a - b) ** 2 for a, b in zip(candidate['xyz'], source_portal['xyz']))
            if distance2 < 0.009999999776482582: return ordinal
        return 65535


def load_map(snapshot_json, map_index=0):
    return Graph.from_snapshot(snapshot_json, map_index)
