"""Actual selected worker processes plus optional normal-QUIT observation seam."""
import argparse
import copy
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import time
from types import SimpleNamespace
import unittest

SERVICE = Path(__file__).resolve().parents[1]
ROOT = SERVICE.parents[1]
JOINT = SERVICE/'source/candidates/ai-joint-cancel-race-20261024'
OUT = ROOT/'temp/ai-core-r15-20261029/worker-observation/tests'
OUT.mkdir(parents=True, exist_ok=True)
_FIXTURE_TOOLCHAIN = None
FIXTURE_FLAGS = ('/nologo', '/std:c++17', '/O2', '/W4', '/WX', '/EHsc', '/MT', '/fp:strict')


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec); spec.loader.exec_module(module)
    return module


components = load('_worker_observation_selected', JOINT/'runtime_components.py')
lifetime = load('_worker_observation_lifetime', JOINT/'worker_lifetime.py')
selected = {lane: load('_worker_observation_'+lane, components.path(lane, 'service'))
            for lane in ('local', 'cluster')}


def graph(lane):
    path = OUT/(lane+'.bin')
    if lane == 'local':
        data = struct.pack('<8s6IQ', b'PASTAR01', 3, 4, 9, 9, 1, 0, 7)
        data += b''.join(struct.pack('<BBHI3f', 3, 0, 10+i, i*3, 0., 1., 0.) for i in range(3))
        data += struct.pack('<12f', 0, 0, 0, 1, .1, .7, 2, 0, 1, 3, .2, 1.4)
        data += struct.pack('<9I', 0, 1, 2, 1, 2, 3, 1, 2, 3)
        data += struct.pack('<9I', 1, 0xffffffff, 0xffffffff, 2, 0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff)
        data += struct.pack('<f', 1.)
    else:
        data = struct.pack('<8s4IQ', b'CASTAR01', 3, 4, 1, 0, 7)
        data += b''.join(struct.pack('<IIHHHBB', 0xcdcdcdcd, 0xcccccccc, first, degree, 0, 1, 0xcd)
                         for first, degree in ((0, 1), (1, 2), (3, 1)))
        data += b''.join(struct.pack('<3fHHI', x, 0, 0, dst, 0xcdcd, poly)
                         for x, dst, poly in ((0, 1, 10), (0, 0, 10), (10, 2, 20), (10, 1, 20)))
        data += struct.pack('<f', 10.)
    path.write_bytes(data); return path


def job(lane, rid):
    value = dict(request_id=rid, generation=100+rid, start=0, goal=2,
                 xyz_bits=list(struct.unpack('<6I', struct.pack('<6f', 0, 0, 0, 2.8, .3, 1))))
    if lane == 'local':
        value.update(config2c=0, config30=0, flag34=0, slope_mode=1,
                     alternate_goals=[], allowed_regions=[], material_overrides=[])
    else:
        value.update(selector=0, max_iterations=0, max_depth=0xffffffff,
                     input_revision=rid, enabled_overlay=[1, 1, 1])
    return value


def batches(lane):
    return [[], [job(lane, 1)], [job(lane, i) for i in range(2, 130)], [], [job(lane, 130)]]


def frame_list(raw):
    values = []; offset = 0
    while offset < len(raw):
        count = struct.unpack_from('<I', raw, offset)[0]; offset += 4
        values.append(raw[offset:offset+count]); offset += count
    assert offset == len(raw) and all(len(v) >= 4 for v in values)
    return values


def stable_wire(raw):
    """Mask ONLY existing variable wall/TSC/AUX fields, preserving all other bytes."""
    value = bytearray(raw)
    if raw[:4] not in (b'RES4', b'RES5'):
        return bytes(value)
    value[28:48] = bytes(20)
    offset = 52; count = struct.unpack_from('<I', raw, 48)[0]
    def take(fmt):
        nonlocal offset
        out = struct.unpack_from(fmt, raw, offset); offset += struct.calcsize(fmt); return out
    def text():
        nonlocal offset
        n = take('<H')[0]; offset += n
    def vector(stride=4):
        nonlocal offset
        n = take('<I')[0]; offset += n*stride
    for _ in range(count):
        if raw[:4] == b'RES4':
            take('<QQ'); n = take('<I')[0]; offset += 12*n; text(); text()
            value[offset+44:offset+56] = bytes(12); take('<IdQQQQQI')
            vector(); vector(12); text(); vector()
        else:
            take('<QQI'); fields = take('<12I'); offset += fields[-1]; text()
            value[offset+24:offset+36] = bytes(12); take('<QQQQII')
            for _ in range(6): vector()
            vector(20); fields = take('<4I'); offset += fields[-1]
    assert offset == len(raw), (raw[:4], offset, len(raw))
    return bytes(value)


def fixture_toolchain():
    """Reuse the build's selected x86 environment, or discover installed MSVC."""
    global _FIXTURE_TOOLCHAIN
    if _FIXTURE_TOOLCHAIN is not None:return _FIXTURE_TOOLCHAIN
    environment = dict(os.environ)
    compiler = environment.get('BF2OE_CL')
    architecture = environment.get('VSCMD_ARG_TGT_ARCH', '').lower()
    include = next((value for key,value in environment.items() if key.upper() == 'INCLUDE'), '')
    if not (compiler and Path(compiler).is_file() and include and architecture == 'x86'):
        vswhere = Path(environment.get('ProgramFiles(x86)', 'C:/Program Files (x86)'))/'Microsoft Visual Studio/Installer/vswhere.exe'
        installation = subprocess.check_output([str(vswhere), '-latest', '-products', '*', '-requires',
            'Microsoft.VisualStudio.Component.VC.Tools.x86.x64', '-utf8', '-property', 'installationPath'],
            text=True, encoding='utf-8').strip()
        if not installation:raise RuntimeError('Installed MSVC x86 toolchain not found')
        sys.path.insert(0, str(ROOT/'build-tools'))
        try:
            from build import capture_vc_environment
        finally:sys.path.pop(0)
        environment = capture_vc_environment(Path(installation)/'VC/Auxiliary/Build/vcvarsall.bat')
        compiler = shutil.which('cl.exe', path=next(value for key,value in environment.items() if key.upper() == 'PATH'))
    if not compiler or not Path(compiler).is_file():raise RuntimeError('Selected x86 cl.exe not found')
    identity = dict(scheme='current-computation-noop-observation-v2', compiler=str(Path(compiler).resolve()),
        compilerSha256=hashlib.sha256(Path(compiler).read_bytes()).hexdigest(), flags=list(FIXTURE_FLAGS),
        target='x86', toolEnvironmentSha256=hashlib.sha256(json.dumps({key.upper():value for key,value in environment.items()
            if key.upper() in ('INCLUDE','LIB','LIBPATH','VSCMD_ARG_TGT_ARCH')}, sort_keys=True).encode()).hexdigest())
    _FIXTURE_TOOLCHAIN = str(compiler), environment, identity
    return _FIXTURE_TOOLCHAIN


def unobserved_current_worker(lane):
    """Compile the current computation with only Observation replaced by a no-op.

    A historical worker can include unrelated numeric fixes. Comparing against
    this same-source counterfactual isolates the observation seam while still
    checking every cost/path/wire byte; stable_wire masks only existing clocks.
    """
    current = components.path(lane, 'worker'); source = current.parent
    names = (('local_worker.cpp', 'local_model.cpp', 'prepared_core.hpp', 'binary.hpp')
             if lane == 'local' else ('cluster_worker.cpp', 'cluster_model.cpp', 'binary.hpp'))
    helper = SERVICE/'tests/fixtures/worker_execution_noop.hpp'
    registry = source.parent/'ai-worker-transport-20261024/graph_registry.hpp'
    inputs = {name: (source/name).read_bytes() for name in names}
    inputs['worker_execution_noop.hpp'] = helper.read_bytes()
    inputs['../ai-worker-transport-20261024/graph_registry.hpp'] = registry.read_bytes()
    identity = {name: hashlib.sha256(body).hexdigest() for name, body in inputs.items()}
    compiler, environment, compiler_identity = fixture_toolchain()
    fingerprint = hashlib.sha256(json.dumps(dict(source=identity, compiler=compiler_identity), sort_keys=True).encode()).hexdigest()
    # Keep native compiler include paths below the legacy MAX_PATH boundary.
    folder = OUT/'current-unobserved'/fingerprint[:16]/source.name
    target = folder/current.name; receipt = folder/'BUILD.json'
    if receipt.is_file() and target.is_file():
        saved = json.loads(receipt.read_text(encoding='utf-8'))
        if (saved.get('sourceSha256') == identity and saved.get('compilerIdentity') == compiler_identity and saved.get('exitCode') == 0 and
                saved.get('workerSha256') == hashlib.sha256(target.read_bytes()).hexdigest()):
            return target
    folder.mkdir(parents=True, exist_ok=True)
    model = lane+'_model.cpp'
    include = b'#include "../ai-worker-transport-20261024/worker_execution_observation.hpp"'
    assert inputs[model].count(include) == 1
    for name, body in inputs.items():
        path = folder/name; path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(body.replace(include, b'#include "worker_execution_noop.hpp"') if name == model else body)
    command = [compiler, *FIXTURE_FLAGS, lane+'_worker.cpp', '/Fe:'+current.name,
        '/Fo:'+lane+'_worker.obj', '/link', '/LARGEADDRESSAWARE']
    process = subprocess.run(command, cwd=folder, env=environment,
        capture_output=True, timeout=60, creationflags=subprocess.CREATE_NO_WINDOW)
    (folder/'build.log').write_bytes(process.stdout+process.stderr)
    process.check_returncode()
    image = target.read_bytes(); pe_offset = struct.unpack_from('<I', image, 60)[0]
    assert image[pe_offset:pe_offset+4] == b'PE\0\0' and struct.unpack_from('<H', image, pe_offset+4)[0] == 0x14c
    receipt.write_text(json.dumps(dict(exitCode=0, sourceSha256=identity, compilerIdentity=compiler_identity, command=command,
        workerSha256=hashlib.sha256(target.read_bytes()).hexdigest(),
        computation='current selected sources; observation include replaced by test-only no-op',
        wireComparison='all bytes except existing wall/TSC/AUX fields'), indent=2), encoding='utf-8')
    (folder/(lane+'_worker.obj')).unlink()
    return target


def fake(summary=None, *, tail=None, running=False):
    if tail is None:
        tail = lifetime.EXECUTION_PREFIX + json.dumps(summary).encode() + b'\n'
    return SimpleNamespace(process=SimpleNamespace(poll=lambda: None if running else 0),
        stderr_thread=SimpleNamespace(is_alive=lambda: False), stderr_tail=tail,
        lane=1, graph_generation=7, threads=1, completed=1, acknowledged=True)


def valid_summary():
    return dict(schema=1, samplePolicy='first-job-per-active-thread-per-batch', lane='local',
        graphGeneration=7, completedBatches=1, configuredThreads=1, untrackedThreadSlots=0,
        processorApiAvailable=True, process=dict(affinityAvailable=True, affinityError=0,
        processMask='0xffffff', systemMask='0xffffff', defaultCpuSetsAvailable=True,
        defaultCpuSetsError=0, defaultCpuSetsRequired=0, defaultCpuSetIds=[]),
        threads=[dict(slot=0, threadId=42, jobs=3, activeBatches=1, processorSamples=1,
        unavailable=0, overflow=0, logicalProcessors=[dict(group=0, number=2, samples=1)])])


class WorkerObservationTests(unittest.TestCase):
    @unittest.skipUnless(os.name == 'nt', 'Selected workers/clock require Windows x86 EXE and Windows clock DLL')
    def test_actual_selected_one_and_two_threads(self):
        records = []
        for lane in ('local', 'cluster'):
            module = selected[lane]; path = graph(lane); initial = path.read_bytes()
            for threads in (1, 2):
                with self.subTest(lane=lane, threads=threads):
                    worker = lifetime.wrap_service(module.Service)(components.path(lane, 'worker'), path, threads, 7, module.Clock())
                    try:
                        self.assertEqual(worker.metrics()['executionObservation']['status'], 'pending')
                        for index, jobs in enumerate(batches(lane), 1): self.assertTrue(worker.submit(index, jobs))
                        replies = []; until = time.monotonic()+15
                        while len(replies) < 5 and time.monotonic() < until:
                            replies.extend(worker.drain()); time.sleep(.001)
                        self.assertEqual(len(replies), 5); worker.finish()
                        metrics = worker.metrics(); observation = metrics['executionObservation']
                        self.assertEqual(observation['status'], 'available', observation)
                        self.assertTrue(worker.acknowledged); self.assertEqual(worker.process.returncode, 0)
                        self.assertEqual((metrics['sent_batches'], metrics['completed_batches'], metrics['pending_batches']), (5, 5, 0))
                        self.assertEqual(sum(t['jobs'] for t in observation['threads']), 130)
                        self.assertEqual(sum(len(r['result']['results']) for r in replies), 130)
                        for thread in observation['threads']:
                            self.assertLessEqual(thread['activeBatches'], 3)
                            self.assertEqual(thread['processorSamples']+thread['unavailable'], thread['activeBatches'])
                            self.assertEqual(sum(p['samples'] for p in thread['logicalProcessors'])+thread['overflow'], thread['processorSamples'])
                        if threads == 1: self.assertEqual(observation['threads'][0]['activeBatches'], 3)
                        self.assertEqual(path.read_bytes(), initial)
                        records.append(observation)
                    finally:
                        if not worker.closed: worker.abort()
        (OUT/'actual-selected-summaries.json').write_text(json.dumps(records, indent=2), encoding='utf-8')

    @unittest.skipUnless(os.name == 'nt', 'Selected wire process replay requires Windows')
    def test_actual_wire_bytes_equal_before_except_existing_clock_fields(self):
        for lane in ('local', 'cluster'):
            module = selected[lane]; path = graph(lane)
            encode = (lambda b, jobs: module.legacy.encode(b, 7, jobs, 1)) if lane == 'local' else (lambda b, jobs: module.encode(b, 7, jobs, 3))
            data = b''.join(encode(i, jobs) for i, jobs in enumerate(batches(lane), 1)) + struct.pack('<I4s', 4, b'QUIT')
            current = components.path(lane, 'worker'); old = unobserved_current_worker(lane)
            self.assertTrue(old.is_file(), old)
            previous = subprocess.run([str(old), '--serve-binary', str(path), '2'], input=data, capture_output=True, timeout=15, creationflags=subprocess.CREATE_NO_WINDOW)
            now = subprocess.run([str(current), '--serve-binary', str(path), '2'], input=data, capture_output=True, timeout=15, creationflags=subprocess.CREATE_NO_WINDOW)
            self.assertEqual(previous.returncode, 0, previous.stderr); self.assertEqual(now.returncode, 0, now.stderr)
            oldframes, frames = frame_list(previous.stdout), frame_list(now.stdout)
            self.assertEqual([stable_wire(v) for v in oldframes], [stable_wire(v) for v in frames])
            self.assertEqual(len(frames), 7); self.assertEqual(frames[0][:4], b'RDY1'); self.assertEqual(frames[-1][:4], b'BYE1')
            self.assertNotIn(lifetime.EXECUTION_PREFIX, previous.stderr)
            self.assertEqual(now.stderr.count(lifetime.EXECUTION_PREFIX), 1); self.assertLess(len(now.stderr), 32768)

    @unittest.skipUnless(os.name == 'nt', 'Selected workers require Windows')
    def test_empty_quit_and_malformed_request(self):
        for lane in ('local', 'cluster'):
            module = selected[lane]; worker = lifetime.wrap_service(module.Service)(components.path(lane, 'worker'), graph(lane), 2, 7, module.Clock())
            try:
                worker.finish(); value = worker.metrics()['executionObservation']
                self.assertEqual(value['status'], 'available'); self.assertEqual(value['completedBatches'], 0)
                self.assertTrue(all(t['jobs'] == t['activeBatches'] == t['processorSamples'] == 0 for t in value['threads']))
            finally:
                if not worker.closed: worker.abort()
            p = subprocess.run([str(components.path(lane, 'worker')), '--serve-binary', str(graph(lane)), '1'],
                input=struct.pack('<I4s', 4, b'BAD!'), capture_output=True, timeout=10, creationflags=subprocess.CREATE_NO_WINDOW)
            self.assertEqual(p.returncode, 1); self.assertNotIn(lifetime.EXECUTION_PREFIX, p.stderr)

    def test_parser_bounds_identity_and_missing_do_not_raise(self):
        self.assertEqual(lifetime.execution_observation(fake(valid_summary()))['status'], 'available')
        malformed = [b'', b'warning only\n', lifetime.EXECUTION_PREFIX+b'{bad}\n', lifetime.EXECUTION_PREFIX+b'x'*32769+b'\n']
        good = lifetime.EXECUTION_PREFIX+json.dumps(valid_summary()).encode()+b'\n'
        malformed.append(good+good)
        for tail in malformed: self.assertEqual(lifetime.execution_observation(fake(tail=tail))['status'], 'unavailable')
        for key, value in [('schema', True), ('graphGeneration', 8), ('completedBatches', 2), ('lane', 'cluster'), ('configuredThreads', 2)]:
            v = valid_summary(); v[key] = value
            self.assertEqual(lifetime.execution_observation(fake(v))['status'], 'unavailable', key)
        for mutate in (lambda v:v['threads'][0].update(jobs=True),
                       lambda v:v['threads'][0].update(activeBatches=2),
                       lambda v:v['threads'][0]['logicalProcessors'][0].update(number=64),
                       lambda v:v['threads'][0].update(logicalProcessors=[dict(group=0, number=0, samples=1)]*65),
                       lambda v:v['process'].update(defaultCpuSetIds=[1]*257)):
            v = valid_summary(); mutate(v)
            self.assertEqual(lifetime.execution_observation(fake(v))['status'], 'unavailable')
        self.assertEqual(lifetime.execution_observation(fake(tail=good, running=True))['status'], 'pending')
        failed = fake(tail=good); failed.process.poll = lambda: 1
        self.assertEqual(lifetime.execution_observation(failed)['status'], 'unavailable')
        failed = fake(tail=good); failed.acknowledged = False
        self.assertEqual(lifetime.execution_observation(failed)['status'], 'unavailable')

    def test_optional_api_unavailable_and_overflow_are_explicit(self):
        v = valid_summary(); v['processorApiAvailable'] = False
        v['threads'][0].update(processorSamples=0, unavailable=1, logicalProcessors=[])
        v['process'].update(affinityAvailable=False, affinityError=5, defaultCpuSetsAvailable=False,
                            defaultCpuSetsError=127, defaultCpuSetsRequired=0)
        self.assertEqual(lifetime.execution_observation(fake(v))['status'], 'available')
        v = valid_summary(); v['threads'][0].update(overflow=1, logicalProcessors=[])
        self.assertEqual(lifetime.execution_observation(fake(v))['status'], 'available')

    def test_managed_metrics_missing_or_broken_observation_preserves_counts(self):
        class Base:
            def __init__(self):
                self.graph_generation = 7
                self.ready_value = dict(ready=True, graph_generation=7)
                self.acknowledged = True
            def metrics(self): return dict(sent_batches=9, completed_batches=9, pending_batches=0)
        worker = lifetime.wrap_service(Base)(); worker.process = SimpleNamespace(poll=lambda: 0)
        worker.stderr_tail = b''; worker.stderr_thread = None
        self.assertEqual(worker.metrics(), dict(sent_batches=9, completed_batches=9, pending_batches=0,
            executionObservation=dict(status='unavailable', reason='missing_or_duplicate_normal_quit_summary')))
        worker.stderr_tail = object()
        self.assertEqual(worker.metrics()['completed_batches'], 9)
        self.assertEqual(worker.metrics()['executionObservation']['status'], 'unavailable')

    def test_header_dependency_is_in_qualifications_and_runtime_closure(self):
        name = 'ai-worker-transport-20261024/worker_execution_observation.hpp'
        self.assertIn(name, components.EXTRA_FILES)
        for lane in ('local', 'cluster'):
            q = load('_execution_qualification_'+lane, components.path(lane, 'worker').with_name('qualification.py'))
            self.assertIn('../'+name, q.FILES)
            self.assertIn('../'+name, q.identity())


if __name__ == '__main__':
    parser = argparse.ArgumentParser(); parser.add_argument('--result-json', type=Path)
    args = parser.parse_args()
    result = unittest.TextTestRunner(verbosity=2).run(unittest.defaultTestLoader.loadTestsFromTestCase(WorkerObservationTests))
    if args.result_json:
        args.result_json.parent.mkdir(parents=True, exist_ok=True)
        args.result_json.write_text(json.dumps(dict(passed=result.wasSuccessful(), testsRun=result.testsRun,
            failures=len(result.failures), errors=len(result.errors), skipped=len(result.skipped),
            scope='actual runtime-selected owned worker processes and bounded stderr metric seam; no game, CPU percentage or parallel-speedup claim'), indent=2), encoding='utf-8')
    raise SystemExit(not result.wasSuccessful())
