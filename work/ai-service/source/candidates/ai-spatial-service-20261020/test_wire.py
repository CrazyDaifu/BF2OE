"""Focused malformed-wire and persistent-driver checks; synthetic, never BF2."""
import json
from pathlib import Path
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parent

def batch(epoch=1, seq=1, rows=None, scope=1, start=100, end=200):
    rows = rows if rows is not None else [(1, 1, 0., 0.), (2, 2, 3., 4.)]
    return struct.pack('<IIIIQQ', epoch, seq, len(rows), scope, start, end) + b''.join(struct.pack('<IIff', *r) for r in rows)

def wire(batches):
    return struct.pack('<8sII', b'B2STRM01', 1, len(batches)) + b''.join(batches)

def main():
    checked = []
    with tempfile.TemporaryDirectory(prefix='bf2-spatial-wire-') as directory:
        source = Path(directory) / 'input.bin'
        def run(data, mode='process'):
            source.write_bytes(data)
            return subprocess.run([str(ROOT / 'demo.exe'), '--stream', str(source), mode], capture_output=True, text=True, timeout=15)
        good = wire([batch(seq=i+1) for i in range(40)])
        for mode in ('thread', 'process'):
            result = run(good, mode)
            assert result.returncode == 0, result.stderr
            output = json.loads(result.stdout)
            assert output['submitted'] == output['completed'] + output['stale_discarded']
            assert output['completed'] > 0 and output['busy_dropped'] > 0
            done = [x['completed_result'] for x in output['batches'] if x['completed_result']]
            if output['drained_result']:
                done.append(output['drained_result'])
            assert all(x['same_batch_oracle'] and x['capture_start_ns'] == 100 and x['source_scope'] == 1 for x in done)
            checked.append(mode + '_persistent_stream')
        invalid = {
            'bad_magic': b'BADMAGIC' + good[8:],
            'bad_version': good[:8] + struct.pack('<I', 2) + good[12:],
            'zero_batches': wire([]),
            'truncated': wire([batch()])[:-1],
            'trailing': wire([batch()])+b'X',
            'scope': wire([batch(scope=3)]),
            'time_range': wire([batch(start=200, end=100)]),
            'duplicate': wire([batch(rows=[(1,1,0.,0.),(1,2,2.,3.)])]),
            'nan': wire([batch(rows=[(1,1,float('nan'),0.)])]),
            'bad_team': wire([batch(rows=[(1,3,0.,0.)])]),
            'sequence_repeat': wire([batch(),batch()]),
            'epoch_backwards': wire([batch(epoch=2),batch(epoch=1,seq=2)]),
        }
        for name, data in invalid.items():
            result = run(data)
            assert result.returncode != 0, name
            checked.append(name)
    report = {'scope': 'OFFLINE_SYNTHETIC_WIRE', 'passed': len(checked), 'cases': checked, 'native_integration': False}
    print(json.dumps(report))
    (ROOT / 'WIRE_TEST_RESULTS.json').write_text(json.dumps(report, indent=2)+'\n', encoding='utf-8')

if __name__ == '__main__':
    main()
