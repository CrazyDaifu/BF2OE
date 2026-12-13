"""Native freeze fault injection against a private, identity-checked AIL2 host."""
import ctypes as C
from ctypes import wintypes as W
import json
import os
from pathlib import Path
import runpy
import struct
import subprocess
import sys
import tempfile
import threading
import time
import unittest
from types import SimpleNamespace

HERE = Path(__file__).resolve().parent
JOINT = HERE.parent/'ai-joint-cancel-race-20261024'
SERVICE = HERE.parents[2]
BUILD_HELPER = SERVICE/'temp'/'g3-retirement-test'/'build_native_suspend_fixture.py'
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(JOINT))
sys.path.insert(0, str(BUILD_HELPER.parent))
import test_native as fixture
import bridge_support
import runtime_components
from session_mode import payload_debug
build_native_suspend_fixture = SimpleNamespace(**runpy.run_path(str(BUILD_HELPER)))

TEMP_ROOT = Path(os.environ.get('BF2OE_TEST_TEMP',
    str(SERVICE/'temp'/'g3-retirement-test'/'python-temp'/'native-suspend-test'))).resolve()
TEMP_ROOT.mkdir(parents=True, exist_ok=True)

TH32CS_SNAPTHREAD = 0x00000004
THREAD_SUSPEND_RESUME = 0x0002
INVALID_HANDLE_VALUE = C.c_void_p(-1).value
k = C.WinDLL('kernel32', use_last_error=True)


class THREADENTRY32(C.Structure):
    _fields_ = [('dwSize', W.DWORD), ('cntUsage', W.DWORD), ('th32ThreadID', W.DWORD),
        ('th32OwnerProcessID', W.DWORD), ('tpBasePri', W.LONG), ('tpDeltaPri', W.LONG),
        ('dwFlags', W.DWORD)]


k.CreateToolhelp32Snapshot.argtypes = (W.DWORD, W.DWORD)
k.CreateToolhelp32Snapshot.restype = W.HANDLE
k.Thread32First.argtypes = (W.HANDLE, C.POINTER(THREADENTRY32))
k.Thread32First.restype = W.BOOL
k.Thread32Next.argtypes = (W.HANDLE, C.POINTER(THREADENTRY32))
k.Thread32Next.restype = W.BOOL
k.OpenThread.argtypes = (W.DWORD, W.BOOL, W.DWORD)
k.OpenThread.restype = W.HANDLE
k.SuspendThread.argtypes = (W.HANDLE,)
k.SuspendThread.restype = W.DWORD
k.ResumeThread.argtypes = (W.HANDLE,)
k.ResumeThread.restype = W.DWORD
k.CloseHandle.argtypes = (W.HANDLE,)
k.CloseHandle.restype = W.BOOL


def _stop(process):
    if process is None:
        return
    if process.poll() is None:
        process.terminate()
        process.wait(5)
    for stream in (process.stdout, process.stderr):
        if stream is not None:
            stream.close()


def _read_line_with_timeout(stream, timeout=8):
    result = []
    reader = threading.Thread(target=lambda: result.append(stream.readline()), daemon=True)
    reader.start(); reader.join(timeout)
    if reader.is_alive():
        raise TimeoutError('fixture host did not publish ready metadata')
    if not result or not result[0]:
        raise RuntimeError('fixture host exited before ready metadata')
    return result[0]


def _host_suspend_counts(pid):
    """Probe every live host thread and restore all counts to zero afterward."""
    snapshot = k.CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0)
    if snapshot in (None, INVALID_HANDLE_VALUE):
        raise C.WinError(C.get_last_error())
    observed = []
    try:
        entry = THREADENTRY32(); entry.dwSize = C.sizeof(entry)
        ok = k.Thread32First(snapshot, C.byref(entry))
        while ok:
            if entry.th32OwnerProcessID == pid:
                handle = k.OpenThread(THREAD_SUSPEND_RESUME, False, entry.th32ThreadID)
                if handle:
                    try:
                        previous = k.SuspendThread(handle)
                        if previous == 0xffffffff:
                            error = C.get_last_error()
                            if error != 87:
                                raise C.WinError(error)
                        else:
                            observed.append((entry.th32ThreadID, previous))
                            # The probe adds one count. Drain any unexpected old
                            # count too, so a failing test cannot strand its host.
                            remaining = previous + 1
                            while remaining:
                                before = k.ResumeThread(handle)
                                if before == 0xffffffff:
                                    raise C.WinError(C.get_last_error())
                                remaining = before - 1
                    finally:
                        k.CloseHandle(handle)
            ok = k.Thread32Next(snapshot, C.byref(entry))
        if C.get_last_error() not in (0, 18):  # ERROR_NO_MORE_FILES
            raise C.WinError(C.get_last_error())
    finally:
        k.CloseHandle(snapshot)
    return observed


class NativeSuspendFailureTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.built = build_native_suspend_fixture.build(TEMP_ROOT/'native-suspend-fixture')
        cls.owner_exe = cls.built['owner']
        cls.target_fixture = cls.built['fixture']
        payload = bridge_support.load('native_suspend_product_payload',
            runtime_components.path('local', 'payload'))
        payload.DEBUG_ENABLED = payload_debug(dict(service_mode=True, resident=True, debug=False))
        cls.local = vars(payload)

    def invoke(self, *args, env=None, timeout=15):
        return subprocess.run([str(self.owner_exe), *map(str, args)], capture_output=True,
            text=True, timeout=timeout, creationflags=fixture.FLAGS,
            env=os.environ.copy() if env is None else env)

    def launch_host(self):
        host = subprocess.Popen([str(self.target_fixture)], stdout=subprocess.PIPE,
            stderr=subprocess.PIPE, text=True, encoding='utf-8', errors='replace',
            creationflags=fixture.FLAGS,
            cwd=str(self.built['root']))
        try:
            metadata = json.loads(_read_line_with_timeout(host.stdout))
            binding = json.loads(self.built['binding'].read_text(encoding='utf-8'))
            if metadata['product_base'] != binding['product']['preferredBase']:
                raise RuntimeError('synthetic host mapped base does not match its freshly generated binding: '
                    f"{metadata['product_base']:#x} != {binding['product']['preferredBase']:#x}")
            return host, metadata
        except BaseException as exc:
            if host.poll() is None:
                host.terminate()
            try:
                _stdout, stderr = host.communicate(timeout=5)
            except BaseException:
                stderr = ''
            raise RuntimeError(f'fixture host readiness failed; exit={host.returncode}; stderr={stderr}') from exc

    def launch_watcher(self):
        return subprocess.Popen([sys.executable, '-c', 'import time;time.sleep(120)'],
            creationflags=fixture.FLAGS)

    def ail2_env(self, metadata, lane_owner, generation, fail_stage=None, fail_after=None,
                 fail_tid=None):
        env = os.environ.copy()
        session = [0x10000000+generation, 0x20000000+generation,
                   0x30000000+generation, 0x40000000+generation]
        lease = [0x50000000+generation, 0x60000000+generation]
        env.update(BF2OE_AIL2_PIPE=(r'\\.\pipe\BF2OE_AI_'+str(metadata['pid'])+
                    '_'+str(metadata['creation_ticks'])+'_Commands'),
            BF2OE_AIL2_SESSION=','.join(map(str, session)),
            BF2OE_AIL2_LEASE=','.join(map(str, lease)),
            BF2OE_AIL2_LANE='0', BF2OE_AIL2_LANE_PID=str(lane_owner.pid),
            BF2OE_AIL2_LANE_CREATION=str(fixture.ticks(lane_owner.pid)))
        for key in ('BF2OE_TEST_FAIL_SUSPEND_STAGE','BF2OE_TEST_FAIL_SUSPEND_AFTER',
                    'BF2OE_TEST_FAIL_SUSPEND_TID','BF2OE_TEST_EXIT_THREAD_EVENT'):
            env.pop(key, None)
        if fail_stage:
            env['BF2OE_TEST_FAIL_SUSPEND_STAGE'] = fail_stage
        if fail_after is not None:
            env['BF2OE_TEST_FAIL_SUSPEND_AFTER'] = str(fail_after)
        if fail_tid is not None:
            env['BF2OE_TEST_FAIL_SUSPEND_TID'] = str(fail_tid)
            env['BF2OE_TEST_EXIT_THREAD_EVENT'] = metadata['exit_event']
        return env

    def allocate(self, metadata, env, out):
        out.mkdir(parents=True, exist_ok=True)
        result = self.invoke('--allocate', metadata['pid'], metadata['creation_ticks'],
            self.local['SIZE'], metadata['module_base'], env=env)
        if result.returncode:
            raise AssertionError(f'--allocate failed: {result.stderr} {result.stdout}')
        allocation = json.loads(result.stdout)
        image = bytearray(self.local['build'](allocation['allocation_base'], metadata['module_base']))
        struct.pack_into('<I', image, 0x58, 1)  # Same joint-start barrier as product local_capture.
        payload = out/'payload.bin'; payload.write_bytes(image)
        return allocation, payload

    def assert_unreserved(self, metadata):
        control = fixture.memory(metadata['pid'], metadata['module_base']+0x191000, 176)
        self.assertEqual(int.from_bytes(control[28:32], 'little'), 0, 'failed allocation left lane reserved')

    def test_retire_failure_keeps_diagnostic_and_same_generation_recovery(self):
        temp = tempfile.TemporaryDirectory(dir=TEMP_ROOT); self.addCleanup(temp.cleanup)
        session = Path(temp.name); lane_out = session/'local'; out = lane_out/'preparation'; out.mkdir(parents=True)
        host = supervisor = owner = None
        publisher = SimpleNamespace(pid=os.getpid())
        try:
            host, target = self.launch_host()
            supervisor = self.launch_watcher()
            publisher_identity = dict(pid=publisher.pid, creation_ticks=fixture.ticks(publisher.pid))
            env = self.ail2_env(target, publisher, 11)
            allocation, binary = self.allocate(target, env, out)
            pid, birth, module, base = target['pid'], target['creation_ticks'], target['module_base'], allocation['allocation_base']
            (out/'ALLOCATED.json').write_text(json.dumps(allocation), encoding='utf-8')
            command = [str(self.owner_exe), '--capture-resident', *map(str, (
                pid, birth, module, base, self.local['ENTRY_RVA'], self.local['EXIT_RVA_ARGUMENT'],
                self.local['ENTRY_ORIGINAL'].hex(), self.local['EXIT_HEX_ARGUMENT'], binary, out,
                supervisor.pid, fixture.ticks(supervisor.pid), publisher.pid, publisher_identity['creation_ticks']))]
            owner_env = self.ail2_env(target, publisher, 11, fail_stage='retire')
            owner = subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                text=True, creationflags=fixture.FLAGS, env=owner_env)
            fixture.wait(out/'JOINT_ARMED.json', owner)
            self.invoke('--start', pid, birth, base, fixture.qpc_target())
            fixture.wait(out/'JOINT_START.json', owner)
            time.sleep(.15)
            self.invoke('--request-stop', pid, birth, base)
            stdout, stderr = owner.communicate(timeout=10)
            capture_path = out/'CAPTURE.json'; original_capture = capture_path.read_text(encoding='utf-8')
            capture = json.loads(original_capture)
            self.assertEqual(owner.returncode, 2, (stdout, stderr, capture))
            self.assertEqual(capture['stop_reason'], 'explicit_stop')
            self.assertEqual(capture['installation_state'], 'installed_cleanup_failed')
            self.assertTrue(capture['install_confirmed'])
            self.assertFalse(capture['restored']); self.assertFalse(capture['freed'])
            self.assertIn('SuspendThread failed (stage=retire, thread_id=', capture['cleanup_error'])
            self.assertIn('thread_owner_pid=', capture['cleanup_error'])
            self.assertIn('requested_access=THREAD_SUSPEND_RESUME|THREAD_GET_CONTEXT|THREAD_QUERY_INFORMATION|SYNCHRONIZE', capture['cleanup_error'])
            self.assertIn('thread_state=running, win32=5', capture['cleanup_error'])
            stop = json.loads((out/'STOP_REQUESTED.json').read_text(encoding='utf-8'))
            self.assertEqual((stop['pid'], stop['creation_ticks'], stop['allocation_base']), (pid, birth, base))
            self.assertFalse(stop['any_adopted'])
            config = dict(service_mode=True, pid=pid, creation_ticks=birth,
                native_lifecycle=dict(session=[11, 12, 13, 14], lease=[15, 16]))

            class Discovery:
                def __init__(self):
                    self.config=config; self.out=lane_out; self.session=session
                    self.publisher=publisher_identity; self.stop_requested=False
                def stopped(self): self.stop_requested=True

            discovery = Discovery()
            def invoke_native(*args):
                result = self.invoke(*args)
                if result.returncode:
                    raise RuntimeError(result.stderr.strip() or result.stdout.strip())
                return json.loads(result.stdout)

            native = SimpleNamespace(NATIVE=self.owner_exe, invoke=invoke_native,
                payload=SimpleNamespace(**self.local))
            designated, generation = bridge_support._observer_recovery_identity(
                native, pid, birth, base, out, owner, discovery, capture)
            self.assertEqual(designated, publisher_identity)
            self.assertEqual(generation, dict(session=[11, 12, 13, 14], lease=[15, 16]))
            discovery.stopped()
            description_path = out/'recovery.json'
            original_description = description_path.read_bytes()
            self.assertIn('patches', json.loads(original_description))
            self.assertFalse((out/'RECOVERY_RESULT.json').exists())
            recovery = bridge_support._recover_stopped_preparation(native, pid, birth, base, out, designated)
            self.assertTrue(recovery['publisher_done']['publisher_done'])
            self.assertTrue(recovery['recovery']['restored'])
            self.assertTrue(recovery['recovery']['freed'])
            self.assertTrue(recovery['recovery']['static_dispatch_inactive'])
            self.assertTrue(recovery['recovery']['mapping_unmapped'])
            self.assertEqual(capture_path.read_text(encoding='utf-8'), original_capture,
                'the initial failure receipt remains intact after recovery')
            self.assertEqual(description_path.read_bytes(), original_description,
                'recovery must not replace the original patch description on Windows')
            result_path = out/'RECOVERY_RESULT.json'
            self.assertTrue(result_path.is_file())
            self.assertEqual(json.loads(result_path.read_text(encoding='utf-8')), recovery['recovery'])
            evidence = TEMP_ROOT/'recovery-result-files'
            evidence.mkdir(exist_ok=True)
            for name in ('recovery.json', 'CAPTURE.json', 'RECOVERY_RESULT.json'):
                (evidence/name).write_bytes((out/name).read_bytes())
            self.assertEqual(int.from_bytes(fixture.memory(pid, module+0x191000, 176)[28:32], 'little'), 0)
            counts = _host_suspend_counts(pid)
            self.assertTrue(counts, 'fixture host has no live threads to inspect')
            self.assertTrue(all(previous == 0 for _, previous in counts), counts)
        finally:
            for process in (owner, supervisor, host): _stop(process)

    def test_exited_target_thread_is_skipped_only_after_same_handle_signals(self):
        temp = tempfile.TemporaryDirectory(dir=TEMP_ROOT); self.addCleanup(temp.cleanup)
        host = publisher = None
        try:
            host, target = self.launch_host(); publisher = self.launch_watcher()
            env = self.ail2_env(target, publisher, 21, fail_stage='allocate', fail_tid=target['exit_tid'])
            out = Path(temp.name)/'exit-thread'; allocation, _payload = self.allocate(target, env, out)
            self.assertGreater(allocation['allocation_base'], 0)
            self.assertIsNone(host.poll(), 'host exited after its worker signaled termination')
            self.assert_unreserved_after_free(target, allocation['allocation_base'])
            counts = _host_suspend_counts(target['pid'])
            self.assertTrue(counts); self.assertTrue(all(previous == 0 for _, previous in counts), counts)
        finally:
            for process in (publisher, host): _stop(process)

    def assert_unreserved_after_free(self, metadata, base):
        result = self.invoke('--free', metadata['pid'], metadata['creation_ticks'], base)
        self.assertEqual(result.returncode, 0, (result.stderr, result.stdout))
        self.assertTrue(json.loads(result.stdout)['freed'])
        self.assert_unreserved(metadata)

    def test_live_thread_access_denied_fails_closed_before_reservation(self):
        temp = tempfile.TemporaryDirectory(dir=TEMP_ROOT); self.addCleanup(temp.cleanup)
        host = publisher = None
        try:
            host, target = self.launch_host(); publisher = self.launch_watcher()
            env = self.ail2_env(target, publisher, 31, fail_stage='allocate')
            result = self.invoke('--allocate', target['pid'], target['creation_ticks'],
                self.local['SIZE'], target['module_base'], env=env)
            self.assertEqual(result.returncode, 1, (result.stdout, result.stderr))
            self.assertIn('SuspendThread failed (stage=allocate, thread_id=', result.stderr)
            self.assertIn('thread_state=running, win32=5', result.stderr)
            self.assert_unreserved(target)
            counts = _host_suspend_counts(target['pid'])
            self.assertTrue(counts); self.assertTrue(all(previous == 0 for _, previous in counts), counts)
        finally:
            for process in (publisher, host): _stop(process)

    def test_partial_freeze_failure_resumes_every_thread_already_suspended(self):
        temp = tempfile.TemporaryDirectory(dir=TEMP_ROOT); self.addCleanup(temp.cleanup)
        host = publisher = None
        try:
            host, target = self.launch_host(); publisher = self.launch_watcher()
            env = self.ail2_env(target, publisher, 41, fail_stage='allocate', fail_after=1)
            result = self.invoke('--allocate', target['pid'], target['creation_ticks'],
                self.local['SIZE'], target['module_base'], env=env)
            self.assertEqual(result.returncode, 1, (result.stdout, result.stderr))
            self.assertIn('SuspendThread failed (stage=allocate, thread_id=', result.stderr)
            self.assertIn('thread_state=running, win32=5', result.stderr)
            self.assert_unreserved(target)
            counts = _host_suspend_counts(target['pid'])
            self.assertGreaterEqual(len(counts), 2, counts)
            self.assertTrue(all(previous == 0 for _, previous in counts), counts)
        finally:
            for process in (publisher, host): _stop(process)

    def test_three_same_process_generations_retire_and_recover_without_hanging(self):
        temp = tempfile.TemporaryDirectory(dir=TEMP_ROOT); self.addCleanup(temp.cleanup)
        host = None; watchers = []; owners = []
        try:
            host, target = self.launch_host()
            for generation in range(3):
                supervisor = self.launch_watcher(); publisher = self.launch_watcher()
                watchers.extend((supervisor, publisher))
                root = Path(temp.name)/f'g{generation+1}'/'local'; out = root/'preparation'; out.mkdir(parents=True)
                env = self.ail2_env(target, publisher, 51+generation)
                allocation, binary = self.allocate(target, env, out)
                pid, birth, module, base = target['pid'], target['creation_ticks'], target['module_base'], allocation['allocation_base']
                command = [str(self.owner_exe), '--capture-resident', *map(str, (
                    pid, birth, module, base, self.local['ENTRY_RVA'], self.local['EXIT_RVA_ARGUMENT'],
                    self.local['ENTRY_ORIGINAL'].hex(), self.local['EXIT_HEX_ARGUMENT'], binary, out,
                    supervisor.pid, fixture.ticks(supervisor.pid), publisher.pid, fixture.ticks(publisher.pid)))]
                owner_env = self.ail2_env(target, publisher, 51+generation, fail_stage='retire')
                owner = subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                    text=True, creationflags=fixture.FLAGS, env=owner_env); owners.append(owner)
                fixture.wait(out/'JOINT_ARMED.json', owner)
                self.invoke('--start', pid, birth, base, fixture.qpc_target())
                fixture.wait(out/'JOINT_START.json', owner); time.sleep(.05)
                self.invoke('--request-stop', pid, birth, base)
                stdout, stderr = owner.communicate(timeout=10)
                capture_path = out/'CAPTURE.json'
                original_capture = capture_path.read_bytes()
                capture = json.loads(original_capture)
                self.assertEqual(owner.returncode, 2, (generation, stdout, stderr, capture))
                self.assertIn('SuspendThread failed (stage=retire, thread_id=', capture['cleanup_error'])
                self.assertIn('thread_state=running, win32=5', capture['cleanup_error'])
                self.assertFalse(capture['freed']); self.assertFalse(capture['restored'])
                counts = _host_suspend_counts(pid)
                self.assertTrue(counts); self.assertTrue(all(previous == 0 for _, previous in counts), counts)
                original_description = (out/'recovery.json').read_bytes()
                self.assertFalse((out/'RECOVERY_RESULT.json').exists())
                done = self.invoke('--publisher-done', pid, birth, base)
                self.assertEqual(done.returncode, 0, (done.stdout, done.stderr))
                recovered = self.invoke('--recover', pid, birth, module, base, self.local['ENTRY_RVA'],
                    self.local['EXIT_RVA_ARGUMENT'], self.local['ENTRY_ORIGINAL'].hex(),
                    self.local['EXIT_HEX_ARGUMENT'], out, timeout=15)
                self.assertEqual(recovered.returncode, 0, (recovered.stdout, recovered.stderr))
                receipt = json.loads((out/'RECOVERY_RESULT.json').read_text(encoding='utf-8'))
                self.assertTrue(receipt['restored'] and receipt['freed'], receipt)
                self.assertEqual((out/'recovery.json').read_bytes(), original_description)
                self.assertEqual(capture_path.read_bytes(), original_capture)
                self.assert_unreserved(target)
        finally:
            for process in (*owners, *watchers, host): _stop(process)


if __name__ == '__main__':
    unittest.main(verbosity=2)
