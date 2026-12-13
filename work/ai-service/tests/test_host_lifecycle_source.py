"""Prepared offline contract tests. This file was not executed in source-only work.

The tests never instantiate WindowsAPI, open a process or import a runtime DLL.
"""
from pathlib import Path
import ast
import os
import sys
import unittest

S=Path(__file__).resolve().parents[1]
J=S/'source/candidates/ai-joint-cancel-race-20261024'
sys.path.insert(0,str(J))
from product_controller import start_service


class HostLifecycle(unittest.TestCase):
    def test_missing_invalid_or_target_as_host_refused_before_runtime_import(self):
        cases=(None,{},dict(pid=42),dict(pid=os.getpid(),creation_ticks=123),
               dict(pid=43,creation_ticks=0),dict(pid=True,creation_ticks=123),
               dict(pid=43,creation_ticks=123,force=True))
        event=dict(type='map_ready',abi=2,pid=42,creation_ticks=123,generation=1,
                   module_token=dict(low=1,high=2),session_nonce=dict(low=3,high=4),
                   lease_id=dict(low=5,high=6),native_receipt='fixture-receipt')
        for identity in cases:
            with self.subTest(identity=identity),self.assertRaises(ValueError):
                start_service(pid=42,creation_ticks=123,session=S/'tests/never-created',
                              native_event=event,host_identity=identity)
        self.assertFalse((S/'tests/never-created').exists())

    def test_structural_host_identity_still_requires_authenticated_lease(self):
        event=dict(type='map_ready',abi=2,pid=42,creation_ticks=123,generation=1,
                   module_token=dict(low=1,high=2),session_nonce=dict(low=3,high=4),
                   lease_id=dict(low=5,high=6),native_receipt='fixture-receipt')
        with self.assertRaisesRegex(RuntimeError,'authenticated native AIL2 lease'):
            start_service(pid=42,creation_ticks=123,session=S/'tests/never-created',
                          native_event=event,host_identity=dict(pid=42,creation_ticks=123))
        self.assertFalse((S/'tests/never-created').exists())

    def test_service_admission_requires_retained_host_before_adapter_or_files(self):
        tree=ast.parse((J/'run.py').read_text(encoding='utf-8'))
        function=next(node for node in tree.body if isinstance(node,ast.FunctionDef) and node.name=='execute')
        namespace={}
        exec(compile(ast.Module(body=[function],type_ignores=[]),'offline_execute_contract','exec'),namespace)
        class Adapter:
            def reconcile_previous(self,*args):raise AssertionError('must not reach admission')
        class Guard:
            def __init__(self,identity,alive):self.value=identity;self.live=alive
            def identity(self):return self.value
            def alive(self):return self.live
        config=dict(service_mode=True,host_identity=dict(pid=43,creation_ticks=456))
        for guard in (None,Guard(dict(pid=43,creation_ticks=999),True),Guard(config['host_identity'],False)):
            with self.subTest(guard=guard),self.assertRaises(RuntimeError):
                namespace['execute'](None,config,product_adapter=Adapter(),host_guard=guard)

if __name__=='__main__':unittest.main(verbosity=2)
