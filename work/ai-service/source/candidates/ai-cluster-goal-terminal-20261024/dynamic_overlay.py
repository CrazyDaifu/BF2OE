"""Read one owner-published enabled overlay; never reads live cluster arrays."""
import struct

OVERLAYS, COUNT, STRIDE, HEADER, MAX_COUNT = 0x210000, 128, 0x4000, 64, 8192
MAGIC = 0x31564F43


def address(base, ready_sequence):
    if type(base) is not int or not 0x10000 <= base <= 0xFFFFFFFF-0xA70000:
        raise ValueError('overlay allocation bounds')
    if type(ready_sequence) is not int or not 1 <= ready_sequence <= 0xFFFFFFFF or not ready_sequence & 1:
        raise ValueError('overlay ready sequence must be an odd native ticket')
    return base+OVERLAYS+((ready_sequence >> 1) & (COUNT-1))*STRIDE


def _read(reader, pointer, size):
    data = reader.read(pointer, size)
    if data is None or len(data) != size:
        raise RuntimeError('owned enabled overlay read failed')
    return data


def read(reader, base, request):
    """Return input_revision/enabled_overlay/identity for this exact request.

    A repeated reason21 may return the same latest revision; the controller
    decides whether it is newer than its last submitted input. No live-array
    sampling, retry, stale-record fallback or revision manufacture happens here.
    """
    pointer = address(base, request['ready_sequence'])
    first = _read(reader, pointer, HEADER)
    h = struct.unpack('<16I', first)
    e = request['ready_event']
    expected = (request['ready_sequence'], MAGIC, request['resource'], request['tid'],
                request['owner'], request['manager'], request['graph'], e['w3'], e['w2'],
                request['selector'])
    if h[:10] != expected or h[11] != request['ready_sequence'] or h[12] != e['w2'] or h[13:] != (1, request['tree'], 0):
        raise ValueError('owned enabled overlay request identity/commit mismatch')
    revision, count = h[10], h[8]
    if not revision or not 1 <= count <= MAX_COUNT:
        raise ValueError('owned enabled overlay revision/count unsupported; maximum is 8192')
    if h[7] < 0x10000 or h[7] & 3 or h[7]+count*16 > 0x100000000:
        raise ValueError('owned enabled overlay cluster-array extent')
    values = b''.join(_read(reader, pointer+HEADER+offset, min(4096, count-offset))
                      for offset in range(0, count, 4096))
    if _read(reader, pointer, HEADER) != first:
        raise ValueError('owned enabled overlay changed while reading')
    if values.count(0) + values.count(1) != count:
        raise ValueError('owned enabled overlay is not normalized')
    identity = dict(ready_sequence=h[0], resource=h[2], tid=h[3], owner=h[4], manager=h[5],
                    graph=h[6], cluster_pointer=h[7], cluster_count=count, selector=h[9],
                    tree=h[14], overlay_address=pointer)
    return dict(input_revision=revision, enabled_overlay=list(values), identity=identity)
