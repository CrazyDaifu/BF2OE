"""Bounded owned copies of the V022 unsigned config trees.

Reads current objects only. A successful copy is not a lifetime pin or epoch;
callers need the owner capture window and adoption-time current membership gate.
"""
import struct

MAX_KEYS = 512
ALT_KEYS, REGION_KEYS = 0x8000, 0x8800


def _layout(kind):
    if kind in (0x2C, '2c', '2C', 'alt', 'terminal_polygons'):
        return 'alt', 20, 17, '<I'
    if kind in (0x30, '30', 'region', 'allowed_clusters'):
        return 'region', 16, 15, '<H'
    raise ValueError('unknown V022 config kind')


def capture(reader, pointer, kind):
    name, stride, niloff, keyfmt = _layout(kind)
    def read(address, size):
        if address % 4 or not 0x10000 <= address <= 0x100000000-size:
            raise ValueError('config pointer range/alignment')
        blob = reader.read(address, size)
        if len(blob) != size: raise ValueError('short config read')
        return blob
    result = dict(kind=name, tree_pointer=pointer, size=0, keys=[], is_null=not pointer,
                  head=0, node_size=stride)
    if not pointer: return result
    header = read(pointer, 12)
    head, count = struct.unpack_from('<II', header, 4)
    if count > MAX_KEYS: raise ValueError('config size exceeds owned capacity')
    sentinel = read(head, stride)
    if sentinel[niloff] == 0: raise ValueError('config head is not nil')
    leftmost, root, rightmost = struct.unpack_from('<III', sentinel)
    if count == 0:
        if (leftmost, root, rightmost) != (head, head, head):
            raise ValueError('empty config head is not self linked')
    elif head in (leftmost, root, rightmost):
        raise ValueError('nonempty config contains nil extremum/root')
    seen = set()
    rows = {}
    stack = [(root, head, -1, 1 << (16 if name == 'region' else 32))]
    while stack:
        node, parent, low, high = stack.pop()
        if node == head: continue
        if node in seen: raise ValueError('config tree cycle/shared child')
        if len(seen) >= MAX_KEYS: raise ValueError('config traversal bound exceeded')
        seen.add(node)
        row = read(node, stride)
        if row[niloff]: raise ValueError('config leaf uses a foreign nil node')
        left, actual_parent, right = struct.unpack_from('<III', row)
        key = struct.unpack_from(keyfmt, row, 12)[0]
        if actual_parent != parent or not low < key < high:
            raise ValueError('config parent/BST ordering mismatch')
        rows[node] = (left, right, key)
        stack.extend(((right, node, key, high), (left, node, low, key)))
    if len(rows) != count: raise ValueError('config count/traversal mismatch')
    if rows:
        node = root
        while rows[node][0] != head: node = rows[node][0]
        if node != leftmost: raise ValueError('config leftmost mismatch')
        node = root
        while rows[node][1] != head: node = rows[node][1]
        if node != rightmost: raise ValueError('config rightmost mismatch')
    # Diagnose common mutations; this reread is not an ABA-proof snapshot.
    if read(pointer, 12) != header or read(head, stride) != sentinel:
        raise ValueError('config changed during capture')
    result.update(head=head, size=count, keys=sorted(row[2] for row in rows.values()))
    return result
