"""BCAT2: lossless, flat, independently compressed catalog storage.

Only storage changes here. Every historical field and list order is retained.
No native image, config offset, accepted pattern, or migration rule is edited.
See docs/CATALOG_FORMAT.md for limits and wire layout.
"""
from __future__ import annotations
import base64, gzip, hashlib, io, json, struct, zlib
from collections import OrderedDict
from pathlib import Path

MAGIC = b'BCAT0002'
HEADER = struct.Struct('<8sII')
MAX_INDEX = 8 * 1024 * 1024
MAX_PACKAGE = 128 * 1024 * 1024
MAX_BLOCK = 16 * 1024 * 1024
MAX_VALUE = 32 * 1024 * 1024
MAX_NODES = 256
CHUNK = 16 * 1024
JSON_CUT = 1024

def json_bytes(value):
    return json.dumps(value, ensure_ascii=False, separators=(',', ':'), allow_nan=False).encode('utf-8')

def digest(data):
    return hashlib.sha256(data).hexdigest()

def bounded_gunzip(data, expected, maximum=MAX_BLOCK):
    if type(expected) is not int or not 0 <= expected <= maximum:
        raise ValueError('invalid decompressed length')
    try:
        with gzip.GzipFile(fileobj=io.BytesIO(data)) as stream:
            raw = stream.read(expected + 1)
            if len(raw) != expected or stream.read(1):
                raise ValueError('decompressed length mismatch')
    except zlib.error as exc:
        raise ValueError('corrupt compressed catalog block') from exc
    return raw

class Builder:
    def __init__(self):
        self.blocks = OrderedDict()
        self.built = False
        self.binary_values = 0
        self.binary_logical_bytes = 0

    def block(self, raw, kind):
        if len(raw) > MAX_BLOCK:
            raise ValueError('block exceeds format bound')
        key = digest(raw)
        if key not in self.blocks:
            if len(self.blocks) >= 100000:raise ValueError('block count exceeds bound')
            compressed = gzip.compress(raw, compresslevel=9, mtime=0)
            if len(compressed) > MAX_BLOCK:
                raise ValueError('compressed block exceeds bound')
            self.blocks[key] = (raw, compressed, kind)
        elif self.blocks[key][0] != raw:
            raise ValueError('content identity collision')
        return key

    def encode_value(self, value, depth=0):
        if depth > 96:
            raise ValueError('catalog depth exceeds bound')
        if isinstance(value, str) and len(value) >= 256:
            # Canonical base64 roundtrip ensures literal strings are never changed.
            try:
                raw = base64.b64decode(value, validate=True)
                binary = base64.b64encode(raw).decode('ascii') == value
            except (ValueError, UnicodeError):
                binary = False
            if binary:
                if len(raw) > MAX_VALUE:
                    raise ValueError('binary value exceeds bound')
                self.binary_values += 1
                self.binary_logical_bytes += len(raw)
                return {'$b64': [self.block(raw[i:i+CHUNK], 'binary') for i in range(0, len(raw), CHUNK)], 'length': len(raw)}
        if isinstance(value, dict):
            if any(key in value for key in ('$b64', '$json')):
                raise ValueError('reserved catalog encoding key')
            result = {k: self.encode_value(v, depth + 1) for k, v in value.items()}
        elif isinstance(value, list):
            result = [self.encode_value(v, depth + 1) for v in value]
        else:
            return value
        raw = json_bytes(result)
        if len(raw) >= JSON_CUT:
            return {'$json': self.block(raw, 'json')}
        return result

    def build(self, catalog):
        if self.built:raise ValueError('Builder is single-use; create a fresh builder for each catalog')
        self.built=True
        nodes, seen = [], set()
        node = catalog
        while node is not None:
            if not isinstance(node, dict) or id(node) in seen or len(nodes) >= MAX_NODES:
                raise ValueError('invalid/cyclic Previous chain')
            seen.add(id(node))
            # Keep absence vs explicit null and preserve all other values.
            own = {k: v for k, v in node.items() if k != 'Previous'}
            encoded = self.encode_value(own)
            nodes.append({'Root': encoded, 'HadPrevious': 'Previous' in node,
                          'ConfigVersion': node.get('ConfigVersion', 0),
                          'ConfigOffset': node.get('ConfigOffset', 0),
                          'TemplateSHA256': node.get('TemplateSHA256', ''),
                          'BaselineSHA256': node.get('BaselineSHA256', '')})
            node = node.get('Previous')
        if not nodes:
            raise ValueError('empty catalog')
        descriptors, parts, offset = [], [], 0
        for key, (raw, compressed, kind) in self.blocks.items():
            descriptors.append({'Id': key, 'Offset': offset, 'Size': len(compressed), 'RawSize': len(raw), 'Kind': kind})
            parts.append(compressed)
            offset += len(compressed)
        index = {'Format': 2, 'Nodes': nodes, 'Blocks': descriptors, 'DataLength': offset}
        index_raw = json_bytes(index)
        if len(index_raw) > MAX_INDEX:
            raise ValueError('index exceeds bound')
        index_gz = gzip.compress(index_raw, compresslevel=9, mtime=0)
        if len(index_gz)>MAX_INDEX:raise ValueError('compressed index exceeds bound')
        result = HEADER.pack(MAGIC, len(index_gz), len(index_raw)) + index_gz + b''.join(parts)
        if len(result) > MAX_PACKAGE:
            raise ValueError('package exceeds bound')
        return result, {'Format': 2, 'Nodes': len(nodes), 'Blocks': len(descriptors),
                        'PackageBytes': len(result), 'IndexCompressedBytes': len(index_gz),
                        'IndexDecodedBytes': len(index_raw),
                        'UniqueRawBlockBytes': sum(len(v[0]) for v in self.blocks.values()),
                        'CompressedBinaryBytes': sum(len(v[1]) for v in self.blocks.values() if v[2] == 'binary'),
                        'CompressedStructureBytes': sum(len(v[1]) for v in self.blocks.values() if v[2] == 'json'),
                        'BinaryValues': self.binary_values, 'BinaryLogicalBytes': self.binary_logical_bytes,
                        'PackageSHA256': digest(result)}

class Reader:
    def __init__(self, data, cache_bytes=8 * 1024 * 1024):
        self.data = data
        if len(data) < HEADER.size or len(data) > MAX_PACKAGE:
            raise ValueError('package size out of range')
        magic, size, raw_size = HEADER.unpack_from(data)
        if magic != MAGIC or not 0 < size <= MAX_INDEX or HEADER.size + size > len(data):
            raise ValueError('invalid catalog header')
        raw = bounded_gunzip(data[HEADER.size:HEADER.size+size], raw_size, MAX_INDEX)
        self.index = json.loads(raw)
        self.data_start = HEADER.size + size
        ix = self.index
        if ix.get('Format') != 2 or not isinstance(ix.get('Nodes'), list) or not 1 <= len(ix['Nodes']) <= MAX_NODES:
            raise ValueError('invalid flat index')
        for i,n in enumerate(ix['Nodes']):
            if not isinstance(n,dict) or 'Root' not in n or type(n.get('HadPrevious')) is not bool or (i<len(ix['Nodes'])-1 and not n['HadPrevious']):
                raise ValueError('invalid flat predecessor link')
        if ix.get('DataLength') != len(data) - self.data_start:
            raise ValueError('catalog payload size mismatch')
        if not isinstance(ix.get('Blocks'), list) or len(ix['Blocks']) > 100000:
            raise ValueError('invalid block index')
        self.blocks = {}
        cursor = 0
        for d in ix['Blocks']:
            key = d['Id']
            if len(key) != 64 or any(c not in '0123456789abcdef' for c in key) or key in self.blocks:
                raise ValueError('invalid/duplicate block id')
            if any(type(d.get(k)) is not int for k in ('Offset','Size','RawSize')):raise ValueError('invalid block numeric type')
            if d.get('Kind') not in ('binary','json'):raise ValueError('unknown block kind')
            if d['Offset'] != cursor or not 0 < d['Size'] <= MAX_BLOCK or not 0 <= d['RawSize'] <= MAX_BLOCK:
                raise ValueError('invalid/overlapping block range')
            cursor += d['Size']
            if cursor > ix['DataLength']:
                raise ValueError('block exceeds payload')
            self.blocks[key] = d
        if cursor != ix['DataLength']:
            raise ValueError('unaccounted payload bytes')
        self.cache = OrderedDict()
        self.cache_size = 0
        self.cache_limit = cache_bytes
        self.read_blocks = set()

    def block(self, key):
        if key in self.cache:
            self.cache.move_to_end(key)
            return self.cache[key]
        d = self.blocks.get(key)
        if d is None:
            raise ValueError('missing block reference')
        begin = self.data_start + d['Offset']
        raw = bounded_gunzip(self.data[begin:begin+d['Size']], d['RawSize'])
        if digest(raw) != key:
            raise ValueError('block SHA256 mismatch')
        self.read_blocks.add(key)
        if len(raw) <= self.cache_limit:
            while self.cache and self.cache_size + len(raw) > self.cache_limit:
                _, old = self.cache.popitem(last=False)
                self.cache_size -= len(old)
            self.cache[key] = raw
            self.cache_size += len(raw)
        return raw

    def decode_value(self, value, active=None, depth=0):
        if depth > 96:
            raise ValueError('reference graph depth exceeded')
        if active is None: active = set()
        if isinstance(value, dict):
            if '$json' in value:
                if set(value) != {'$json'} or not isinstance(value['$json'], str):
                    raise ValueError('invalid json reference')
                key = value['$json']
                if key in active: raise ValueError('cyclic block reference')
                active.add(key)
                try: return self.decode_value(json.loads(self.block(key)), active, depth + 1)
                finally: active.remove(key)
            if '$b64' in value:
                if set(value) != {'$b64','length'} or not isinstance(value['$b64'], list):
                    raise ValueError('invalid binary reference')
                length = value['length']
                if type(length) is not int or not 0 <= length <= MAX_VALUE or len(value['$b64']) > 4096:
                    raise ValueError('invalid binary length')
                chunks, total = [], 0
                for key in value['$b64']:
                    raw = self.block(key); total += len(raw)
                    if total > length: raise ValueError('binary length overflow')
                    chunks.append(raw)
                if total != length: raise ValueError('binary length mismatch')
                return base64.b64encode(b''.join(chunks)).decode('ascii')
            return {k: self.decode_value(v,active,depth+1) for k,v in value.items()}
        if isinstance(value, list):
            return [self.decode_value(v,active,depth+1) for v in value]
        return value

    def node(self, index):
        n = self.decode_value(self.index['Nodes'][index]['Root'])
        if not isinstance(n, dict) or 'Previous' in n:
            raise ValueError('invalid node root')
        hint=self.index['Nodes'][index]
        for key,default in [('ConfigVersion',0),('ConfigOffset',0),('TemplateSHA256',''),('BaselineSHA256','')]:
            if n.get(key,default)!=hint[key]:raise ValueError('node/header identity mismatch')
        return n

    def expand(self):
        previous = None
        for i in range(len(self.index['Nodes'])-1,-1,-1):
            node = self.node(i)
            if i+1 < len(self.index['Nodes']) or self.index['Nodes'][i]['HadPrevious']:
                node['Previous'] = previous
            previous = node
        return previous
