"""Pure offline metadata/lifecycle tests. No native component is loaded/run."""
from pathlib import Path
import copy
import hashlib
import json
import struct
import sys
import tempfile
import unittest

SERVICE=Path(__file__).resolve().parents[1]
JOINT=SERVICE/'source/candidates/ai-joint-cancel-race-20261024'
sys.path.insert(0,str(JOINT))
from product_live_adapter import (ProductAdapter,validate_metadata,
    _validate_private_bridge_identity,_validate_bridge_control)
from product_binding_identity import LIVE_BINDING_SHA256
from product_controller import request_stop,start_service
from product_validation_mode import ValidationMode,require_runtime_mode


class _ProcessIdentityFixture:
    simulated = True
    def open(self,pid): return {'pid':pid}
    def identity(self,handle): return (handle['pid'],123456789,True)
    def close(self,handle): pass


class _RuntimeAPI(_ProcessIdentityFixture):
    def __init__(self, config_bytes):
        self.config_bytes=config_bytes
        self.identity_calls=0;self.read_calls=0;self.module_calls=0
    def identity(self,handle):
        self.identity_calls+=1
        return (handle['pid'],123456789,True)
    def read(self,handle,base,module_size,rva,size):
        self.read_calls+=1
        if size!=len(self.config_bytes): raise AssertionError('unexpected light-path read size')
        return self.config_bytes
    def modules(self,pid):
        self.module_calls+=1
        raise AssertionError('light runtime check must not enumerate modules')


class _RuntimeLifecycle:
    pid=42;creation_ticks=123456789
    session=(1,2,3,4);lease=(5,6)
    acquire_confirmed=True;preflight_open=False;stop_token=None;released=False
    owners={'local':(101,11),'cluster':(202,22)};retired=set()


class _ControlAPI(_ProcessIdentityFixture):
    simulated=True
    def __init__(self,metadata,control):
        self.metadata=metadata;self.control=control;self.file_id=(1,2)
        self.bridge_path=r'C:\Game\BF2OE\bin\ai-async\AIDLL.dll'
    def image_path(self,handle): return r'C:\Game\BF2.exe'
    def canonical_path(self,path): return path
    def modules(self,pid):
        return [dict(base=0x400000,size=self.metadata['product']['imageBytes'],path=self.image_path(None)),
                dict(base=0x10000000,size=self.metadata['bridge']['imageBytes'],path=self.bridge_path)]
    def open_bridge(self,path,expected_size,expected_sha256): return object(),self.file_id
    def final_path(self,handle): return self.bridge_path
    def file_identity(self,handle): return self.file_id
    def path_identity(self,path): return self.file_id
    def read(self,handle,base,module_size,rva,size):
        if rva!=0x191000 or size!=176: raise AssertionError('unexpected read before Control validation')
        return self.control


class ProductSeam(unittest.TestCase):
    def embedded_control(self):
        # Read the actual shipped PE data, without loading the DLL or a process.
        import pefile
        bridge=SERVICE/'source/candidates/ai-aidll-bridge-20261024/output'
        abi=json.loads((bridge/'ABI.json').read_bytes())
        image=(SERVICE.parent/'bf2-native/Assets/BF2OE.AIDLL.Async004E.dll').read_bytes()
        metadata=validate_metadata((JOINT/'live_binding.json').read_bytes(),LIVE_BINDING_SHA256)
        self.assertEqual(hashlib.sha256(image).hexdigest(),metadata['bridge']['sha256'])
        self.assertEqual(abi['abi_version'],metadata['bridge']['abiVersion'])
        with pefile.PE(data=image,fast_load=True) as pe:
            control=pe.get_data(abi['data_rva'],abi['bridge_data_size'])
            base=pe.OPTIONAL_HEADER.ImageBase
        self.assertEqual(struct.unpack_from('<II',control,8),(abi['abi_version'],abi['bridge_data_size']))
        return control,base

    def test_embedded_bridge_control_is_accepted_by_product_consumer(self):
        control,base=self.embedded_control()
        words=_validate_bridge_control(control,base,admission=True,admitted=False)
        self.assertEqual(words[:2],(2,176))

    def test_embedded_bridge_control_relocation_preserves_admission(self):
        control,base=self.embedded_control()
        relocated=bytearray(control);delta=0x210000
        # Both dispatch tables consist of relocated DWORD game addresses.
        for offset in range(40,176,4):
            address=struct.unpack_from('<I',relocated,offset)[0]
            struct.pack_into('<I',relocated,offset,address+delta)
        _validate_bridge_control(bytes(relocated),base+delta,admission=True,admitted=False)

    def test_embedded_control_rejects_legacy_unknown_and_damaged_identity(self):
        control,base=self.embedded_control()
        for offset,value in ((8,1),(8,3),(12,172),(36,16),(108,base+0x190014),(16,2)):
            with self.subTest(offset=offset,value=value):
                damaged=bytearray(control);struct.pack_into('<I',damaged,offset,value)
                with self.assertRaisesRegex(RuntimeError,'Control identity mismatch'):
                    _validate_bridge_control(bytes(damaged),base,admission=False,admitted=False)
        damaged=bytearray(control);damaged[0]=0
        with self.assertRaisesRegex(RuntimeError,'Control identity mismatch'):
            _validate_bridge_control(bytes(damaged),base,admission=False,admitted=False)

    def test_embedded_control_admission_still_requires_retired_idle_state(self):
        control,base=self.embedded_control()
        for offset,value in ((16,1),(20,1),(28,0x20000000),(40,base+0x190050)):
            with self.subTest(offset=offset):
                active=bytearray(control);struct.pack_into('<I',active,offset,value)
                with self.assertRaisesRegex(RuntimeError,'RecoveryRequired'):
                    _validate_bridge_control(bytes(active),base,admission=True,admitted=False)

    def setUp(self):
        self.temp=tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.path=Path(self.temp.name)
        self.config=dict(pid=42,creation_ticks=123456789,service_mode=True,resident=True)

    def adapter(self):
        adapter=object.__new__(ProductAdapter)
        adapter.pid=42;adapter.creation_ticks=123456789
        adapter.admitted=True;adapter.recovery_root=self.path
        adapter.admission_record=dict(pid=42,creation_ticks='123456789',module_binding=[[4194304,100,'bf2.exe']])
        (self.path/'admission.pending').write_text(json.dumps(adapter.admission_record))
        return adapter

    def receipts(self):
        one=dict(capture=dict(pid=42,creation_ticks=123456789,restored=True,freed=True,
            static_dispatch_inactive=True,mapping_unmapped=True,error='',cleanup_error=''),
            done=dict(passed=True),worker=dict(exit_codes=[0,0],errors=[]),lane_exit=0)
        return dict(local=copy.deepcopy(one),cluster=copy.deepcopy(one))

    def test_real_generated_binding_query_relocations(self):
        body=(JOINT/'live_binding.json').read_bytes()
        metadata=validate_metadata(body,LIVE_BINDING_SHA256)
        query=metadata['product']['windows'][0]
        self.assertEqual(len(bytes.fromhex(query['hex'])),208)
        self.assertEqual(query['relocations'],[89,101,113,119,125,159])
        abi=json.loads((SERVICE.parent/'bf2-native/native-config-generated.json').read_text(encoding='utf-8-sig'))
        self.assertEqual(metadata['config']['bytes'],abi['ConfigBytes'])
        self.assertEqual(metadata['config']['version'],abi['ConfigVersion'])

    def test_active_adapter_constructor_accepts_pinned_abi2_binding(self):
        with ProductAdapter(JOINT/'live_binding.json',trusted_digest=LIVE_BINDING_SHA256,
                pid=42,creation_ticks=123456789,recovery_root=self.path,
                api=_ProcessIdentityFixture()) as adapter:
            self.assertEqual(adapter.metadata['bridge']['abiVersion'],2)
            self.assertEqual(adapter.metadata['bridge']['sha256'],
                json.loads((SERVICE/'source/candidates/ai-aidll-bridge-20261024/output/ABI.json').read_bytes())['image_sha256'].lower())
            self.assertEqual(adapter.metadata['sessionApi']['version'],2)

    def test_current_bridge_matches_binding_but_old_bridge_mix_is_rejected(self):
        metadata=validate_metadata((JOINT/'live_binding.json').read_bytes(),LIVE_BINDING_SHA256)
        bridge=metadata['bridge']
        image=SERVICE.parent/'bf2-native'/'Assets'/'BF2OE.AIDLL.Async004E.dll'
        digest=hashlib.sha256(image.read_bytes()).hexdigest()
        _validate_private_bridge_identity(image.stat().st_size,digest,bridge['fileBytes'],bridge['sha256'])
        with self.assertRaisesRegex(ValueError,'file identity mismatch'):
            _validate_private_bridge_identity(bridge['fileBytes'],
                '004e741d33c452be91eb0a2320c218b168013e0bbe07582012ad6a54fb48d291',
                bridge['fileBytes'],bridge['sha256'])

    def test_light_runtime_check_uses_cached_lease_and_one_config_read(self):
        import struct
        metadata=validate_metadata((JOINT/'live_binding.json').read_bytes(),LIVE_BINDING_SHA256)
        cfg=metadata['config'];block=bytearray(cfg['bytes'])
        struct.pack_into('<II',block,0,cfg['magic'],cfg['version'])
        for key,value in (('parentOffset',1),('childOffset',1),('debugOffset',0)):
            struct.pack_into('<I',block,cfg[key],value)
        adapter=object.__new__(ProductAdapter)
        adapter.pid=42;adapter.creation_ticks=123456789;adapter.handle={'pid':42}
        adapter.api=_RuntimeAPI(bytes(block));adapter.metadata=metadata
        adapter.reconciled=True;adapter.admitted=True;adapter.requested_debug=0
        adapter.module_binding=((0x400000,metadata['product']['imageBytes'],'bf2.exe'),
            (0x10000000,metadata['bridge']['imageBytes'],'aidll.dll'))
        adapter.mode_guard=None;adapter.native_lifecycle=_RuntimeLifecycle()
        config=dict(pid=42,creation_ticks=123456789,native_lifecycle_abi=2,
            native_generation=9,native_module_token={'low':1,'high':2},
            native_session_nonce={'low':3,'high':4},native_lease_id={'low':5,'high':6},
            native_receipt='fixture-receipt',native_lifecycle={'session':[1,2,3,4],'lease':[5,6]})
        adapter.native_config_key=adapter._native_config_identity(config)
        result=adapter.check_runtime_liveness(config)
        self.assertTrue(result['parent'] and result['child'])
        self.assertEqual(adapter.api.identity_calls,1)
        self.assertEqual(adapter.api.read_calls,1)
        self.assertEqual(adapter.api.module_calls,0)

    def test_light_runtime_check_honors_native_stop_and_generation(self):
        import struct
        metadata=validate_metadata((JOINT/'live_binding.json').read_bytes(),LIVE_BINDING_SHA256)
        cfg=metadata['config'];block=bytearray(cfg['bytes'])
        struct.pack_into('<II',block,0,cfg['magic'],cfg['version'])
        for key,value in (('parentOffset',1),('childOffset',1),('debugOffset',0)):
            struct.pack_into('<I',block,cfg[key],value)
        adapter=object.__new__(ProductAdapter)
        adapter.pid=42;adapter.creation_ticks=123456789;adapter.handle={'pid':42}
        adapter.api=_RuntimeAPI(bytes(block));adapter.metadata=metadata
        adapter.reconciled=True;adapter.admitted=True;adapter.requested_debug=0
        adapter.module_binding=((0x400000,metadata['product']['imageBytes'],'bf2.exe'),
            (0x10000000,metadata['bridge']['imageBytes'],'aidll.dll'))
        adapter.mode_guard=None;adapter.native_lifecycle=_RuntimeLifecycle()
        config=dict(pid=42,creation_ticks=123456789,native_lifecycle_abi=2,
            native_generation=9,native_module_token={'low':1,'high':2},
            native_session_nonce={'low':3,'high':4},native_lease_id={'low':5,'high':6},
            native_receipt='fixture-receipt',native_lifecycle={'session':[1,2,3,4],'lease':[5,6]})
        adapter.native_config_key=adapter._native_config_identity(config)
        with self.assertRaisesRegex(RuntimeError,'generation/session/lease'):
            adapter.check_runtime_liveness(dict(config,native_generation=10))
        off=bytearray(block);struct.pack_into('<I',off,cfg['parentOffset'],0)
        adapter.api.config_bytes=bytes(off)
        with self.assertRaisesRegex(RuntimeError,'parent or child is OFF'):
            adapter.check_runtime_liveness(config)
        adapter.api.config_bytes=bytes(block)
        adapter.native_lifecycle.stop_token=(7,8)
        self.assertTrue(adapter.check_runtime_liveness(config)['stopRequested'])

    def test_constructor_live_path_rejects_wrong_control_wire_abi(self):
        import struct
        from unittest.mock import patch
        metadata=validate_metadata((JOINT/'live_binding.json').read_bytes(),LIVE_BINDING_SHA256)
        base=0x10000000;words=[0]*42;words[0]=3;words[1]=176;words[7]=17
        words[25:42]=tuple(base+0x190010+0x40*i for i in range(17))
        control=bytearray(176);control[:8]=b'BF2BRG01';struct.pack_into('<42I',control,8,*words)
        api=_ControlAPI(metadata,bytes(control))
        adapter=ProductAdapter(JOINT/'live_binding.json',trusted_digest=LIVE_BINDING_SHA256,
            pid=42,creation_ticks=123456789,recovery_root=self.path,api=api)
        self.addCleanup(adapter.close)
        adapter.reconciled=True
        adapter._check_image=lambda module,meta:None
        config=dict(pid=42,creation_ticks=123456789,native_lifecycle_abi=2,
            native_generation=9,native_module_token={'low':1,'high':2},
            native_session_nonce={'low':3,'high':4},native_lease_id={'low':5,'high':6},
            native_receipt='fixture-receipt')
        words=[0]*24;words[4]=0x10000000;words[5]=metadata['bridge']['imageBytes']
        words[18]=words[4]
        snapshot=type('SnapshotFixture',(),{'words':tuple(words)})()
        with patch('ail2_command_pipe.synchronized_lifetime',return_value=snapshot):
            with self.assertRaisesRegex(RuntimeError,'Control identity mismatch'):
                adapter.check_live(config,admission=True)

    def test_adapter_constructor_rejects_wrong_export_and_bridge_abi(self):
        metadata=json.loads((JOINT/'live_binding.json').read_bytes())
        metadata['sessionApi']['queryRva'] += 4
        raw=json.dumps(metadata,separators=(',',':')).encode('utf-8')
        path=self.path/'wrong-export.json';path.write_bytes(raw)
        with self.assertRaisesRegex(ValueError,'same-build query/session export windows'):
            ProductAdapter(path,trusted_digest=hashlib.sha256(raw).hexdigest(),
                pid=42,creation_ticks=123456789,recovery_root=self.path,api=_ProcessIdentityFixture())
        metadata=json.loads((JOINT/'live_binding.json').read_bytes())
        metadata['bridge']['abiVersion']=1
        raw=json.dumps(metadata,separators=(',',':')).encode('utf-8')
        path=self.path/'wrong-bridge-abi.json';path.write_bytes(raw)
        with self.assertRaisesRegex(ValueError,'private bridge ABI version'):
            ProductAdapter(path,trusted_digest=hashlib.sha256(raw).hexdigest(),
                pid=42,creation_ticks=123456789,recovery_root=self.path,api=_ProcessIdentityFixture())

    def test_current_control_wire_abi_still_rejects_unknown_version(self):
        base=0x10000000
        words=[0]*42;words[0]=2;words[1]=176;words[7]=17
        inactive=tuple(base+0x190010+0x40*i for i in range(17))
        words[25:42]=inactive
        control=bytearray(176);control[:8]=b'BF2BRG01'
        import struct
        struct.pack_into('<42I',control,8,*words)
        _validate_bridge_control(bytes(control),base,admission=False,admitted=False)
        struct.pack_into('<I',control,8,3)
        with self.assertRaisesRegex(RuntimeError,'Control identity mismatch'):
            _validate_bridge_control(bytes(control),base,admission=False,admitted=False)

    def test_real_metadata_illegal_config_target_rejected(self):
        metadata=json.loads((JOINT/'live_binding.json').read_bytes())
        window=metadata['product']['windows'][0]
        body=bytearray.fromhex(window['hex'])
        import struct
        struct.pack_into('<I',body,89,metadata['product']['preferredBase']+metadata['config']['rva']+8)
        window['hex']=body.hex()
        raw=json.dumps(metadata).encode()
        with self.assertRaises(ValueError):validate_metadata(raw,hashlib.sha256(raw).hexdigest())

    def test_both_original_owner_receipts_discharge_owned_marker(self):
        adapter=self.adapter()
        adapter.confirm_retired(self.config,self.receipts())
        self.assertFalse((self.path/'admission.pending').exists())
        self.assertFalse(adapter.admitted)

    def test_each_missing_safety_receipt_retains_debt(self):
        for field in ('restored','freed','static_dispatch_inactive','mapping_unmapped'):
            with self.subTest(field=field):
                adapter=self.adapter();receipts=self.receipts()
                receipts['cluster']['capture'][field]=False
                with self.assertRaises(RuntimeError):adapter.confirm_retired(self.config,receipts)
                self.assertTrue((self.path/'admission.pending').exists())

    def test_nonzero_unknown_or_missing_worker_exit_retains_debt(self):
        for codes in ([0,1],[0,None],[]):
            adapter=self.adapter();receipts=self.receipts();receipts['local']['worker']['exit_codes']=codes
            with self.assertRaises(RuntimeError):adapter.confirm_retired(self.config,receipts)
            self.assertTrue((self.path/'admission.pending').exists())

    def test_reused_pid_receipt_retains_debt(self):
        adapter=self.adapter();receipts=self.receipts();receipts['cluster']['capture']['creation_ticks']+=1
        with self.assertRaises(RuntimeError):adapter.confirm_retired(self.config,receipts)
        self.assertTrue((self.path/'admission.pending').exists())

    def test_changed_or_additional_marker_retains_debt(self):
        adapter=self.adapter();(self.path/'unknown-mapping.json').write_text('{}')
        with self.assertRaises(RuntimeError):adapter.confirm_retired(self.config,self.receipts())
        self.assertTrue((self.path/'admission.pending').exists())

    def test_stop_is_request_only_and_idempotent(self):
        (self.path/'SESSION.json').write_text(json.dumps(self.config))
        for unused in range(2):
            result=request_stop(self.path,pid=42,creation_ticks=123456789)
            self.assertFalse(result['retirement_confirmed'])
        self.assertTrue((self.path/'STOP').exists())

    def test_wrong_stop_identity_never_writes_marker(self):
        (self.path/'SESSION.json').write_text(json.dumps(self.config))
        with self.assertRaises(ValueError):request_stop(self.path,pid=42,creation_ticks=9)
        self.assertFalse((self.path/'STOP').exists())

    def test_map_acknowledgement_required_before_runtime_import(self):
        with self.assertRaises(ValueError):start_service(pid=42,creation_ticks=123456789,
            session=self.path/'new',native_event=None)
        self.assertFalse((self.path/'new').exists())

    def test_unified_mode_and_unknown_abi_fail_closed(self):
        for debug in (False,True):
            mode=ValidationMode.from_loaded_flag(debug)
            self.assertEqual([mode.full_content_audit,mode.full_proof,mode.output_reconciliation,
                mode.numeric_oracle,mode.repeat_diagnostic_identity],[debug]*5)
        with self.assertRaises(ValueError):ValidationMode.from_loaded_flag(1)
        self.assertFalse(require_runtime_mode(False).debug)
        import product_validation_mode
        from unittest.mock import patch
        with patch.object(product_validation_mode,'COMPACT_RUNTIME_ABI',0):
            with self.assertRaises(RuntimeError):require_runtime_mode(False)
        self.assertTrue(require_runtime_mode(True).debug)


if __name__=='__main__':unittest.main(verbosity=2)
