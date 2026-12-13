"""Synthetic pure-value checks. Serial/parallel agreement is not an oracle."""
import json
import math
import struct
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent
MAGIC = 0x424C4E44


def bits(value):
    return struct.unpack('<I', struct.pack('<f', value))[0]


def words(values):
    return [bits(x) for x in values]


def item(q=(0, 0, 0, 1), p=(0, 0, 0), weight=1):
    return words((*q, *p, weight))


def encode(nodes, threads):
    out = bytearray(struct.pack('<4I', MAGIC, 1, threads, len(nodes)))
    for n in nodes:
        out += struct.pack('<5I', n['id'], n['cw'], len(n['items']), n['base'] is not None, n['factor'])
        out += struct.pack('<7I', *(n['base'] or [0] * 7))
        for sample in n['items']:
            out += struct.pack('<8I', *sample)
    return out


def cases():
    result = []
    def add(items, factor=1, base=None, expected=None, cw=0x37f):
        result.append({'id': len(result), 'cw': cw, 'items': items, 'factor': bits(factor),
                       'base': base, 'expected': expected})
    single = item(p=(2, 4, 6))
    add([single], expected=single[:7])
    add([single, item(p=(8, 10, 12), weight=1)], expected=item(p=(8, 10, 12))[:7])
    add([single, item(p=(8, 10, 12), weight=2)], expected=item(p=(8, 10, 12))[:7])
    add([single, item(p=(10, 12, 14), weight=0.5)], expected=item(p=(6, 8, 10))[:7])
    add([single, item(p=(10, 12, 14), weight=0.5), item(p=(20, 24, 28), weight=0.5)],
        expected=item(p=(13, 16, 19))[:7])
    add([single], factor=0, base=item(p=(10, 12, 14))[:7], expected=item(p=(10, 12, 14))[:7])
    add([single], factor=0.5, base=item(p=(10, 12, 14))[:7], expected=item(p=(6, 8, 10))[:7])
    # Cover ordinal dependence, shortest arc, near/negative-dot spherical paths,
    # copy rules, final base blending, all legal precision and rounding modes.
    for cw in (0x7f, 0x27f, 0x37f, 0x47f, 0x67f, 0x77f, 0x87f, 0xa7f, 0xb7f, 0xc7f, 0xe7f, 0xf7f):
        for k in range(32):
            samples = []
            for j in range(1 + k % 8):
                angle = (k * 0.113 + j * 0.173)
                sign = -1 if (k + j) % 3 == 0 else 1
                q = (sign * math.sin(angle), 0, 0, sign * math.cos(angle))
                samples.append(item(q, (k + j / 3, -k + j / 7, j / 11),
                                    (0.0, 0.25, 0.73, 1.0, 1.1)[(k + j) % 5]))
            factor = 0.37 if k % 2 else 1
            add(samples, factor, item(p=(1.3, -7.1, 4.5))[:7] if factor < 1 else None, cw=cw)
    return result


def main():
    nodes = cases()
    threads_sequence = (1, 2, 4, 2, 1)
    data = b''.join(encode(nodes, t) for t in threads_sequence)
    run = subprocess.run([str(ROOT / 'blend_worker.exe')], input=data, capture_output=True, timeout=30)
    if run.returncode:
        raise RuntimeError(f'worker failed {run.returncode}: {run.stderr.decode(errors="replace")}')
    offset = 0; baseline = None; thread_counts = []
    for threads in threads_sequence:
        header = struct.unpack_from('<4I', run.stdout, offset); offset += 16
        assert header == (MAGIC, 1, threads, len(nodes)), header
        outputs = [struct.unpack_from('<9I', run.stdout, offset + i * 36) for i in range(len(nodes))]
        offset += len(nodes) * 36
        numeric = [o[:8] for o in outputs]
        if baseline is None: baseline = numeric
        else: assert numeric == baseline, 'serial/parallel or repeated output differs'
        ids = {o[8] for o in outputs}
        assert len(ids) == threads, (threads, ids)
        thread_counts.append(len(ids))
        for n, o in zip(nodes, outputs):
            assert o[0] == n['id']
            if n['expected'] is not None:
                assert list(o[1:8]) == n['expected'], (n['id'], o, n['expected'])
    assert offset == len(run.stdout)
    summary = {'status': 'pass', 'nodes_per_request': len(nodes), 'requests': len(threads_sequence),
               'thread_counts': thread_counts, 'hand_checked_nodes': 7,
               'scope': 'Synthetic native-byte replay; serial/parallel consistency is not an independent oracle or BF2 acceptance.'}
    print(json.dumps(summary, indent=2))
    return summary


if __name__ == '__main__':
    main()
