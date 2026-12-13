"""Production preparation reader + publisher on an owned x86 ABI-v2 mapping."""
import argparse
import ctypes
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

SERVICE = Path(__file__).resolve().parents[1]
JOINT = SERVICE/'source/candidates/ai-joint-cancel-race-20261024'
sys.path.insert(0, str(JOINT))
import bridge_support
import publisher_connection
import runtime_components


class Backing:
    def __init__(self, allocation, process):
        self.creation_ticks = allocation['creation_ticks']
        self.process = process
        self.calls = []
    def read(self, address, size):
        self.calls.append((address, size))
        return b'R'*size
    def alive(self):
        return self.process.poll() is None


def run_lane(fixture, root, variant):
    process = subprocess.Popen([str(fixture), str(variant)], stdin=subprocess.PIPE,
        stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
        creationflags=subprocess.CREATE_NO_WINDOW)
    reader = connection = None
    checks = []
    try:
        line = process.stdout.readline()
        if not line:
            raise RuntimeError('mapping fixture failed: '+process.stderr.read())
        allocation = json.loads(line)
        path = root/f'allocated-{variant}.json'
        path.write_text(json.dumps(allocation), encoding='utf-8')
        backing = Backing(allocation, process)
        reader = bridge_support.shared_reader(backing, path)
        header = reader.read(allocation['allocation_base'], 0x54)
        assert header[:8] == b'BF2HSP01' and struct.unpack_from('<I', header, 32)[0] == variant
        checks.append('production-preparation-reader-attaches-current-mapping')
        view = reader.view
        formal = 0x490000 if variant == 26 else 0xA70000
        assert view.formal_size == formal and allocation['mapping_size'] == 0xA71000
        assert view.address != allocation['allocation_base']-0x1000
        assert reader.read(view.base+formal-4, 4) == bytes(4) and not backing.calls
        assert reader.read(0x10000, 4) == b'RRRR' and backing.calls == [(0x10000, 4)]
        checks.append('local-and-cluster-extents-and-remote-fallback')
        connection = publisher_connection.Connection(allocation, root/f'publisher-{variant}', variant=variant)
        assert connection.view.formal_size == formal
        checks.append('preparation-and-formal-publisher-share-one-current-component')
        bad = dict(allocation, mapping_size=0x491000)
        try:
            type(view)(bad)
        except ValueError:
            checks.append('old-mapping-size-rejected')
        else:
            raise AssertionError('old mapping size accepted')
        bad = dict(allocation, creation_ticks=allocation['creation_ticks']+1)
        try:
            type(view)(bad)
        except ValueError:
            checks.append('wrong-process-generation-rejected')
        else:
            raise AssertionError('wrong process generation accepted')
        # This is the test-owned writable view, never a game mapping.
        version = ctypes.c_uint32.from_address(connection.view.address+8)
        assert version.value == 2
        version.value = 1
        try:
            try:
                view.validate()
            except ValueError:
                checks.append('old-descriptor-version-rejected')
            else:
                raise AssertionError('old descriptor accepted')
        finally:
            version.value = 2
        view.validate()
        connection.finish()
        connection = None
        assert view.word(view.base+0x48) == 0
        checks.append('current-publisher-done-clears-owned-pin')
        return {'variant': variant, 'checks': checks, 'passed': True}
    finally:
        if connection is not None and not connection.closed:
            connection.abort_transport()
        if reader is not None:
            reader.close()
        if process.poll() is None:
            try:
                process.communicate('EXIT\n', timeout=5)
            except subprocess.TimeoutExpired:
                process.kill()
                process.communicate(timeout=5)
        if process.returncode != 0:
            raise RuntimeError('owned mapping fixture exit '+str(process.returncode))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--fixture-exe', type=Path, required=True)
    parser.add_argument('--temp-root', type=Path, required=True)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    assert ctypes.sizeof(ctypes.c_void_p) == 8
    assert bridge_support.SHARED == runtime_components.SHARED
    assert publisher_connection._path.parent == runtime_components.SHARED
    args.temp_root.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='ai-map-', dir=args.temp_root) as temporary:
        lanes = [run_lane(args.fixture_exe, Path(temporary), variant) for variant in (26, 30)]
    report = {'status': 'PASS', 'checks': sum(len(row['checks']) for row in lanes), 'lanes': lanes,
        'scope': 'actual x86 named mapping and current x64 production reader/publisher; no BF2 access'}
    args.report.write_text(json.dumps(report, indent=2), encoding='utf-8')
    print(json.dumps(report))


if __name__ == '__main__':
    main()
