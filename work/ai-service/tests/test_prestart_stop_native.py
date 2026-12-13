"""Real x86 owner pre-start STOP/activation races on an owned AIL2 host only."""
import ctypes as C
from ctypes import wintypes as W
import importlib.util
import json
import os
from pathlib import Path
import struct
import subprocess
import time
from types import SimpleNamespace
import unittest

SERVICE = Path(__file__).resolve().parents[1]
OWNER = SERVICE/'source/candidates/ai-resident-owner-20261024'
spec = importlib.util.spec_from_file_location('_prestart_native_support', OWNER/'test_native_suspend_failure.py')
support = importlib.util.module_from_spec(spec); spec.loader.exec_module(support)
TEMP = Path(os.environ['BF2OE_TEST_TEMP']).resolve()
TEMP.mkdir(parents=True, exist_ok=True)
k = C.WinDLL('kernel32', use_last_error=True)
k.CreateEventW.argtypes = (C.c_void_p, W.BOOL, W.BOOL, W.LPCWSTR); k.CreateEventW.restype = W.HANDLE
k.SetEvent.argtypes = (W.HANDLE,); k.SetEvent.restype = W.BOOL
k.WaitForSingleObject.argtypes = (W.HANDLE, W.DWORD); k.WaitForSingleObject.restype = W.DWORD
k.CloseHandle.argtypes = (W.HANDLE,); k.CloseHandle.restype = W.BOOL


class NativePrestartStopTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.run_root = TEMP/('run-'+str(time.time_ns())); cls.run_root.mkdir()
        production = os.environ.get('BF2OE_TEST_NATIVE_OWNER_MODE') == 'production'
        cls.built = support.build_native_suspend_fixture.build(TEMP/('build-production' if production else 'build'))
        cls.target_fixture = cls.built['fixture']
        cls.executables = dict(local=cls.built['owner'])
        folder = cls.built['root']; wrapper = folder/'cluster_owner_fixture.cpp'
        wrapper.write_text('#define PUBLISHER_VARIANT_VALUE 30\n'
            '#define BF2OE_MAILBOX_ALLOC_SIZE 0xA70000\n'
            '#define BF2OE_MAILBOX_SLOT_STRIDE 0xCC000\n'
            f'#include "{(OWNER/"owner_main.cpp").as_posix()}"\n', encoding='utf-8')
        header = folder/'live_binding.generated.hpp'
        flags = '' if production else '/DBF2OE_TEST_HOOKS '
        support.build_native_suspend_fixture._run_batch(folder, 'build_cluster_owner', [
            'cl /nologo /std:c++17 /utf-8 /O2 /W4 /WX /EHsc /MT '+flags+
            f'/DBF2OE_AI_BINDING_HEADER=\\"{header.as_posix()}\\" '
            f'"{wrapper}" /Fe:cluster_owner_test.exe /Fo:cluster_owner_test.obj '
            '/link /LARGEADDRESSAWARE bcrypt.lib'])
        cls.executables['cluster'] = folder/'cluster_owner_test.exe'
        if production:
            support.build_native_suspend_fixture._run_batch(folder, 'build_local_owner_production', [
                'cl /nologo /std:c++17 /utf-8 /O2 /W4 /WX /EHsc /MT '
                f'/DBF2OE_AI_BINDING_HEADER=\\"{header.as_posix()}\\" '
                f'"{folder/"owner_fixture.cpp"}" /Fe:local_owner_production.exe /Fo:local_owner_production.obj '
                '/link /LARGEADDRESSAWARE bcrypt.lib'])
            cls.executables['local'] = folder/'local_owner_production.exe'
        cls.payloads = {}
        for lane in ('local', 'cluster'):
            payload = support.bridge_support.load('prestart_payload_'+lane,
                support.runtime_components.path(lane, 'payload'))
            payload.DEBUG_ENABLED = support.payload_debug(dict(service_mode=True, resident=True, debug=False))
            cls.payloads[lane] = vars(payload)

    launch_host = support.NativeSuspendFailureTests.launch_host
    ail2_env = support.NativeSuspendFailureTests.ail2_env

    def invoke(self, *args, env=None):
        result = subprocess.run([str(self.owner_exe), *map(str, args)], capture_output=True,
            text=True, timeout=15, creationflags=support.fixture.FLAGS,
            env=os.environ.copy() if env is None else env)
        self.assertEqual(result.returncode, 0, (args, result.stdout, result.stderr))
        return result

    def scenario(self, lane, mode):
        self.owner_exe = self.executables[lane]; p = self.payloads[lane]
        out = self.run_root/(lane+'-'+mode); out.mkdir()
        host = owner = watcher = publisher_process = None; events = []
        try:
            host, m = self.launch_host()
            pid, birth, module = m['pid'], m['creation_ticks'], m['module_base']
            if mode == 'publisher_death':
                publisher_process = subprocess.Popen([support.sys.executable, '-c', 'import time; time.sleep(60)'],
                    creationflags=support.fixture.FLAGS)
            publisher = publisher_process or SimpleNamespace(pid=os.getpid())
            env = self.ail2_env(m, publisher, 71)
            env['BF2OE_AIL2_LANE'] = '0' if lane == 'local' else '1'
            allocated = json.loads(self.invoke('--allocate', pid, birth, p['SIZE'], module, env=env).stdout)
            base = allocated['allocation_base']
            image = bytearray(p['build'](base, module)); struct.pack_into('<I', image, 0x58, 1)
            binary = out/'payload.bin'; binary.write_bytes(image)
            # Permanent bridge instruction windows must remain byte-identical.
            rvas = [p['ENTRY_RVA'], *map(int, p['EXIT_RVA_ARGUMENT'].split(','))]
            lengths = [len(p['ENTRY_ORIGINAL']), *[len(bytes.fromhex(x)) for x in p['EXIT_HEX_ARGUMENT'].split(',')]]
            before = [support.fixture.memory(pid, module+rva, size) for rva, size in zip(rvas, lengths)]
            owner_env = env.copy()
            if mode == 'late_stop':
                token = 'Local\\BF2OE_Prestart_'+str(os.getpid())+'_'+lane
                for suffix in ('ready', 'resume'):
                    event = k.CreateEventW(None, True, False, token+'_'+suffix)
                    if not event: raise C.WinError(C.get_last_error())
                    events.append(event)
                owner_env.update(BF2OE_TEST_JOINT_ACTIVATION_READY=token+'_ready',
                    BF2OE_TEST_JOINT_ACTIVATION_RESUME=token+'_resume')
            if mode == 'cleanup_failure': owner_env['BF2OE_TEST_FAIL_SUSPEND_STAGE'] = 'retire'
            watcher = subprocess.Popen([support.sys.executable, '-c', 'import time; time.sleep(60)'],
                creationflags=support.fixture.FLAGS)
            command = [str(self.owner_exe), '--capture-resident', *map(str, (
                pid, birth, module, base, p['ENTRY_RVA'], p['EXIT_RVA_ARGUMENT'],
                p['ENTRY_ORIGINAL'].hex(), p['EXIT_HEX_ARGUMENT'], binary, out,
                watcher.pid, support.fixture.ticks(watcher.pid), publisher.pid, support.fixture.ticks(publisher.pid)))]
            owner = subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                text=True, creationflags=support.fixture.FLAGS, env=owner_env)
            support.fixture.wait(out/'JOINT_ARMED.json', owner)
            self.assertEqual(struct.unpack('<I', support.fixture.memory(pid, base+12, 4))[0], 0)
            if mode in ('late_stop', 'normal_start'):
                self.invoke('--start', pid, birth, base, support.fixture.qpc_target(), env=env)
            if mode == 'late_stop':
                self.assertEqual(k.WaitForSingleObject(events[0], 5000), 0)
                self.assertFalse((out/'JOINT_START.json').exists())
                self.invoke('--request-stop', pid, birth, base, env=env)
                self.assertEqual(struct.unpack('<I', support.fixture.memory(pid, base+12, 4))[0], 0)
                self.assertTrue(k.SetEvent(events[1]))
            elif mode == 'normal_start':
                support.fixture.wait(out/'JOINT_START.json', owner)
                self.assertEqual(struct.unpack('<I', support.fixture.memory(pid, base+12, 4))[0], 1)
                self.invoke('--request-stop', pid, birth, base, env=env)
            elif mode == 'supervisor_death':
                watcher.terminate(); watcher.wait(5)
            elif mode == 'publisher_death':
                publisher_process.terminate(); publisher_process.wait(5)
            elif mode == 'target_exit':
                host.terminate(); host.wait(5)
            else:
                self.invoke('--request-stop', pid, birth, base, env=env)
            if mode != 'target_exit':
                support.fixture.wait(out/'STOP_REQUESTED.json', owner)
                self.invoke('--publisher-done', pid, birth, base, env=env)
            stdout, stderr = owner.communicate(timeout=15)
            cap = json.loads((out/'CAPTURE.json').read_text(encoding='utf-8'))
            (out/'process.json').write_text(json.dumps(dict(exit=owner.returncode,
                stdout=stdout, stderr=stderr), indent=2), encoding='utf-8')
            cancelled = mode in ('stop', 'late_stop', 'cleanup_failure')
            self.assertEqual(cap['cancelled_before_start'], cancelled, cap)
            self.assertEqual((out/'JOINT_START.json').exists(), mode == 'normal_start')
            self.assertEqual((out/'JOINT_END.json').exists(), mode == 'normal_start')
            if mode == 'target_exit':
                self.assertEqual(owner.returncode, 2, cap)
                self.assertEqual(cap['stop_reason'], 'target_exited')
                self.assertIn('exited before joint start', cap['error'])
                return
            expected_error = mode in ('supervisor_death', 'publisher_death', 'cleanup_failure')
            self.assertEqual(owner.returncode, 2 if expected_error else 0, cap)
            reason = {'supervisor_death':'supervisor_exited', 'publisher_death':'publisher_exited'}.get(mode, 'explicit_stop')
            self.assertEqual(cap['stop_reason'], reason)
            if mode == 'cleanup_failure':
                self.assertFalse(cap['freed']); self.assertFalse(cap['restored'])
                self.assertIn('SuspendThread failed (stage=retire', cap['cleanup_error'])
                self.invoke('--recover', pid, birth, module, base, p['ENTRY_RVA'],
                    p['EXIT_RVA_ARGUMENT'], p['ENTRY_ORIGINAL'].hex(), p['EXIT_HEX_ARGUMENT'], out, env=env)
                final = json.loads((out/'RECOVERY_RESULT.json').read_text(encoding='utf-8'))
            else:
                final = cap
                self.assertEqual(cap['error'], reason+' before joint start' if expected_error else '')
                self.assertEqual(cap['cleanup_error'], '')
            for key in ('restored', 'freed', 'static_dispatch_inactive', 'mapping_unmapped'):
                self.assertTrue(final[key], final)
            control = struct.unpack('<44I', support.fixture.memory(pid, module+0x191000, 176))
            self.assertEqual(control[4:9], (0, 0, 0, 0, 0))
            self.assertEqual(control[10:27], control[27:44])
            after = [support.fixture.memory(pid, module+rva, size) for rva, size in zip(rvas, lengths)]
            self.assertEqual(before, after)
            self.assertIsNone(host.poll())
        finally:
            for process in (owner, watcher, publisher_process, host): support._stop(process)
            for event in events: k.CloseHandle(event)
            for name in ('payload.bin', 'events.bin', 'paths.bin', 'SLOTS.bin', 'GENERATIONS.bin'):
                (out/name).unlink(missing_ok=True)

    def test_local_prestart_stop(self): self.scenario('local', 'stop')
    def test_cluster_prestart_stop(self): self.scenario('cluster', 'stop')
    def test_local_stop_after_start_deadline(self): self.scenario('local', 'late_stop')
    def test_cluster_stop_after_start_deadline(self): self.scenario('cluster', 'late_stop')
    def test_local_normal_start(self): self.scenario('local', 'normal_start')
    def test_cluster_normal_start(self): self.scenario('cluster', 'normal_start')
    def test_supervisor_death_stays_error(self): self.scenario('local', 'supervisor_death')
    def test_publisher_death_stays_error(self): self.scenario('local', 'publisher_death')
    def test_target_exit_stays_error(self): self.scenario('local', 'target_exit')
    def test_cancel_cleanup_failure_stays_error(self): self.scenario('local', 'cleanup_failure')


if __name__ == '__main__': unittest.main(verbosity=2)
