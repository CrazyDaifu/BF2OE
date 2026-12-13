"""Execute the real owner against a private x86 host, never installed BF2."""
import ctypes as C
from ctypes import wintypes as W
import json
import os
from pathlib import Path
from types import SimpleNamespace
import unittest
import importlib.util

SERVICE=Path(__file__).resolve().parents[1]
OWNER=SERVICE/'source/candidates/ai-resident-owner-20261024'
spec=importlib.util.spec_from_file_location('_allocation_native_support',OWNER/'test_native_suspend_failure.py')
support=importlib.util.module_from_spec(spec);spec.loader.exec_module(support)
TEMP=Path(os.environ['BF2OE_TEST_TEMP']).resolve()
TEMP.mkdir(parents=True,exist_ok=True)
k=C.WinDLL('kernel32',use_last_error=True)
k.OpenEventW.argtypes=(W.DWORD,W.BOOL,W.LPCWSTR);k.OpenEventW.restype=W.HANDLE
k.SetEvent.argtypes=(W.HANDLE,);k.SetEvent.restype=W.BOOL
k.CloseHandle.argtypes=(W.HANDLE,);k.CloseHandle.restype=W.BOOL


class NativeAllocationStopTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        base=support.NativeSuspendFailureTests
        base.setUpClass()
        for key in ('built','owner_exe','target_fixture','local'):setattr(cls,key,getattr(base,key))

    invoke=support.NativeSuspendFailureTests.invoke
    launch_host=support.NativeSuspendFailureTests.launch_host
    ail2_env=support.NativeSuspendFailureTests.ail2_env
    assert_unreserved=support.NativeSuspendFailureTests.assert_unreserved

    def stopped(self,metadata):
        event=k.OpenEventW(2,False,metadata['stop_event'])
        if not event:raise C.WinError(C.get_last_error())
        try:
            if not k.SetEvent(event):raise C.WinError(C.get_last_error())
        finally:k.CloseHandle(event)

    def host(self):
        host,metadata=self.launch_host()
        self.addCleanup(support._stop,host)
        owner=SimpleNamespace(pid=os.getpid())
        return host,metadata,self.ail2_env(metadata,owner,42)

    def test_stop_before_create_returns_claimed_unallocated_proof(self):
        host,m,env=self.host();self.stopped(m)
        result=self.invoke('--allocate',m['pid'],m['creation_ticks'],self.local['SIZE'],
            m['module_base'],env=env)
        self.assertEqual(result.returncode,0,result.stderr)
        receipt=json.loads(result.stdout)
        self.assertEqual(receipt['scope'],'NATIVE_AIDLL_ALLOCATION_CANCELLED')
        self.assertEqual(receipt['state'],'stopped_before_create')
        self.assertEqual(receipt['phase'],5)
        self.assertEqual(receipt['stop_request'],[1,0])
        self.assertFalse(receipt['create_mapping_invoked'])
        self.assertFalse(receipt['allocation_created'])
        self.assertEqual(receipt['owner_pid'],os.getpid())
        self.assertIsNone(host.poll())
        self.assert_unreserved(m)
        (TEMP/'native-unallocated-proof.json').write_text(json.dumps(dict(
            target=m,target_alive=True,receipt=receipt,stderr=result.stderr),indent=2),encoding='utf-8')

    def test_stopped_capture_before_header_keeps_full_free_receipt(self):
        host,m,env=self.host()
        allocated=self.invoke('--allocate',m['pid'],m['creation_ticks'],self.local['SIZE'],
            m['module_base'],env=env)
        self.assertEqual(allocated.returncode,0,allocated.stderr)
        a=json.loads(allocated.stdout);base=a['allocation_base']
        out=TEMP/'native-preheader-stop';out.mkdir(exist_ok=True)
        (out/'ALLOCATED.json').write_text(json.dumps(a),encoding='utf-8')
        image=out/'payload.bin';image.write_bytes(self.local['build'](base,m['module_base']))
        self.stopped(m)
        captured=self.invoke('--capture',m['pid'],m['creation_ticks'],m['module_base'],base,
            self.local['ENTRY_RVA'],self.local['EXIT_RVA_ARGUMENT'],self.local['ENTRY_ORIGINAL'].hex(),
            self.local['EXIT_HEX_ARGUMENT'],image,out,1,env=env)
        self.assertNotEqual(captured.returncode,0)
        self.assertIn('AIL2 map stopped/not ready',captured.stderr)
        self.assertFalse((out/'CAPTURE.json').exists())
        self.assertEqual(support.fixture.memory(m['pid'],base,8),b'\0'*8)
        def invoke(*args):
            result=self.invoke(*args,env=env)
            if result.returncode:raise RuntimeError(result.stderr)
            return json.loads(result.stdout)
        def save(path,value):Path(path).write_text(json.dumps(value),encoding='utf-8')
        result=support.bridge_support.release_uninstalled_reservation(
            SimpleNamespace(invoke=invoke),m['pid'],m['creation_ticks'],base,
            SimpleNamespace(poll=lambda:captured.returncode,returncode=captured.returncode),out,save)
        self.assertTrue(result['cleanup_confirmed'])
        for key in ('freed','static_dispatch_inactive','mapping_unmapped'):
            self.assertTrue(result['free_receipt'][key])
        self.assertIn('remote_io',result['free_receipt'])
        self.assertIn('shared_io',result['free_receipt'])
        self.assert_unreserved(m)
        self.assertIsNone(host.poll())
        image.unlink()


if __name__=='__main__':unittest.main(verbosity=2)
