"""Owned x86 mapping / x64 atomic pool polling; never attaches to BF2."""
import argparse
import ast
import ctypes as C
import importlib.util
import json
from pathlib import Path
import statistics
import struct
import subprocess
import time
from types import SimpleNamespace


def scan_contract(joint):
    """Exercise the actual two scan blocks without starting either runtime."""
    functions = {}
    local = ast.parse((joint/'publisher.py').read_text(encoding='utf-8-sig'))
    method = next(node for node in ast.walk(local) if isinstance(node, ast.FunctionDef) and node.name == 'harvest')
    local_body = method.body[:next(i for i, node in enumerate(method.body)
        if isinstance(node, ast.If) and isinstance(node.test, ast.UnaryOp)
        and isinstance(node.test.operand, ast.Name) and node.test.operand.id == 'ready')]
    cluster = ast.parse((joint/'cluster_runtime.py').read_text(encoding='utf-8-sig'))
    loop = next(node for node in ast.walk(cluster) if isinstance(node, ast.While)
        and any(isinstance(child, ast.Assign) and any(isinstance(t, ast.Name) and t.id == 'ready'
            for t in child.targets) for child in node.body))
    start = next(i for i, node in enumerate(loop.body) if isinstance(node, ast.Assign)
        and any(isinstance(t, ast.Name) and t.id == 'ready' for t in node.targets))
    end = next(i for i in range(start+1, len(loop.body)) if isinstance(loop.body[i], ast.If)
        and isinstance(loop.body[i].test, ast.Name) and loop.body[i].test.id == 'ready')
    for name, body, arguments in (('local', local_body, 'self'),
            ('cluster', loop.body[start:end], 'reader,base,pending,payload,mailbox')):
        wrapper = ast.parse('def scan('+arguments+'):\n pass\n')
        wrapper.body[0].body = body+[ast.Return(value=ast.Name(id='ready', ctx=ast.Load()))]
        namespace = dict(struct=struct, time=time)
        exec(compile(ast.fix_missing_locations(wrapper), str(joint), 'exec'), namespace)
        functions[name] = namespace['scan']

    checks = []
    for name, scan in functions.items():
        for count in (0, 1, 2, 3, 8):
            entries = {i: dict(cookie=100+i) for i in range(count)}
            pairs = tuple((4 if i % 2 else 2, 100+i) for i in range(8))
            calls = []
            def read(address, size):
                calls.append('scalar')
                return struct.pack('<2I', *pairs[(address-0x410000)//0x10000])
            def batch(base):
                calls.append('batch')
                return pairs
            reader = SimpleNamespace(read=read, slot_headers=batch)
            mailbox = SimpleNamespace(SIZE=0x10000, slot_address=lambda base, i: 0x410000+i*0x10000)
            publisher = SimpleNamespace(done=False, slots=entries, reader=reader, base=0, mailbox=mailbox,
                stopping=False)
            invoke = (lambda: scan(publisher)) if name == 'local' else (
                lambda: scan(reader, 0, entries, SimpleNamespace(SLOTS=0x410000), mailbox))
            assert [i for i, _ in invoke()] == [i for i in entries if i % 2]
            assert calls == (['batch'] if count >= 3 else ['scalar']*count)
            if count:
                entries[count-1]['cookie'] += 1
                try:
                    invoke()
                except ValueError as exc:
                    assert 'cookie changed' in str(exc)
                else:
                    raise AssertionError(name+' stale cookie accepted')
            checks.append(name+'-'+str(count)+'-slots-route-order-and-cookie')
    return checks


class Backing:
    def __init__(self, allocation):
        self.creation_ticks = allocation['creation_ticks']
    def read(self, *args):
        raise AssertionError('slot poll must not fall back to process memory')
    def alive(self):
        return True


def lane(mapping, fixture, variant, iterations):
    child = subprocess.Popen([str(fixture), str(variant)], stdin=subprocess.PIPE,
        stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
        creationflags=subprocess.CREATE_NO_WINDOW)
    view = reader = None
    checks = []
    try:
        allocation = json.loads(child.stdout.readline())
        view = mapping.SharedView(allocation, write=True)
        reader = mapping.SharedProcessReader(Backing(allocation), allocation)
        base = view.base
        slots = [base+0x410000+i*view.slot_size for i in range(8)]
        for i, address in enumerate(slots):
            pointer = view.pointer(address, 8)
            mapping.access.shared_store32(pointer, i % 6)
            mapping.access.shared_store32(pointer+4, 0xFEDC0000+i)
        expected = tuple((i % 6, 0xFEDC0000+i) for i in range(8))
        assert view.slot_headers() == reader.slot_headers(base) == expected
        checks.append('both-lane-strides-and-unsigned-atomic-pairs')
        before = dict(reader.metrics)
        assert reader.slot_headers(base) == expected
        assert reader.metrics['shared_read_calls']-before['shared_read_calls'] == 1
        assert reader.metrics['shared_read_bytes']-before['shared_read_bytes'] == 64
        assert reader.slot_headers(base+4) is None
        assert not reader.metrics['remote_read_calls']
        checks.append('one-logical-read-no-remote-fallback-wrong-base-rejected')
        mapping.access.shared_store32(view.pointer(slots[7]+4, 4), 0xFFFFFFFF)
        assert reader.slot_headers(base)[7] == (1, 0xFFFFFFFF)
        checks.append('no-poll-snapshot-reuse')

        output = (C.c_uint32*16)(*[0xDDDDDDDD]*16)
        args = [view.address, mapping.MAPPING_SIZE, view.pid, view.ticks,
            view.nonce, view.base, view.variant, output, 16]
        descriptor = view.read(base, 8)
        shared_before = [view.read(address, 8) for address in slots]
        for index, value in ((1, 0), (2, view.pid+1), (3, view.ticks+1),
                (4, view.nonce+1), (5, view.base+4), (6, 29)):
            invalid = list(args)
            invalid[index] = value
            assert mapping.access.shared_slot_headers_v1(*invalid) == 2
            assert tuple(output) == (0xDDDDDDDD,)*16
        invalid = list(args)
        invalid[-1] = 15
        assert mapping.access.shared_slot_headers_v1(*invalid) == 3
        assert tuple(output) == (0xDDDDDDDD,)*16
        assert [view.read(address, 8) for address in slots] == shared_before
        assert view.read(base, 8) == descriptor
        checks.append('identity-variant-capacity-refusal-no-partial-output-or-shared-write')
        nonce = C.c_uint64.from_address(view.address+56)
        nonce.value ^= 1
        try:
            try:
                reader.slot_headers(base)
            except ValueError as exc:
                assert str(exc) == 'shared mapping identity mismatch'
            else:
                raise AssertionError('changed descriptor identity accepted')
        finally:
            nonce.value ^= 1
        mapping.access.shared_store32(view.address+12, 0)
        try:
            try:
                reader.slot_headers(base)
            except ValueError as exc:
                assert str(exc) == 'shared mapping is not ready'
            else:
                raise AssertionError('closed descriptor accepted')
        finally:
            mapping.access.shared_store32(view.address+12, 1)
        checks.append('fresh-mapping-identity-and-ready-errors')

        def old(count):
            return tuple(struct.unpack('<2I', reader.read(address, 8))
                for address in slots[:count])
        def batch(count):
            return reader.slot_headers(base)[:count]
        timings = {}
        for count in (1, 2, 3, 8):
            assert old(count) == batch(count)
            samples = {'old': [], 'batch': []}
            # Alternate order so interpreter warmup and drift affect both paths.
            for trial in range(6):
                for name, action in ((('old', old), ('batch', batch))
                        if trial % 2 else (('batch', batch), ('old', old))):
                    start = time.perf_counter_ns()
                    for _ in range(iterations):
                        action(count)
                    samples[name].append((time.perf_counter_ns()-start)/iterations)
            timings[str(count)] = {name+'_median_ns': statistics.median(values)
                for name, values in samples.items()}
            timings[str(count)]['batch_over_old'] = (
                timings[str(count)]['batch_median_ns']/timings[str(count)]['old_median_ns'])
        checks.append('equivalent-old-and-batch-results-before-benchmark')
        reader.close()
        assert reader.slot_headers(base) is None
        view.close()
        try:
            view.slot_headers()
        except RuntimeError as exc:
            assert str(exc) == 'shared view closed'
        else:
            raise AssertionError('closed view polled')
        checks.append('closed-reader-and-view-contract')
        return dict(variant=variant, checks=checks, timings=timings)
    finally:
        if reader is not None:
            reader.close()
        if view is not None:
            view.close()
        if child.poll() is None:
            _, error = child.communicate('EXIT\n', timeout=5)
        else:
            error = child.stderr.read()
        if child.returncode:
            raise RuntimeError(f'owned mapping fixture exit {child.returncode}: {error}')


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--component-dir', type=Path, required=True)
    parser.add_argument('--fixture-exe', type=Path, required=True)
    parser.add_argument('--report', type=Path, required=True)
    parser.add_argument('--iterations', type=int, default=20000)
    args = parser.parse_args()
    spec = importlib.util.spec_from_file_location('test_slot_mapping', args.component_dir/'shared_mapping.py')
    mapping = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mapping)
    assert C.sizeof(C.c_void_p) == 8
    result = dict(status='PASS', scope='owned x86 mapping and x64 host helper only; no game or services',
        iterations_per_trial=args.iterations,
        production_scan_checks=scan_contract(Path(__file__).resolve().parents[1]/'source/candidates/ai-joint-cancel-race-20261024'),
        lanes=[lane(mapping, args.fixture_exe.resolve(), variant, args.iterations) for variant in (26, 30)])
    args.report.write_text(json.dumps(result, indent=2), encoding='utf-8')
    print(json.dumps(result))


if __name__ == '__main__':
    main()
