"""Pure packaging tests: synthetic product PE, real bridge bytes read as data only."""
import ast, copy, hashlib, importlib.util, json, struct, tempfile, unittest
from pathlib import Path
import produce_binding as producer
HERE=Path(__file__).resolve().parent
class Packaging(unittest.TestCase):
 def setUp(self):
  temporary=HERE.parents[1]/'temp/ai-binding-fixtures';temporary.mkdir(parents=True,exist_ok=True)
  self.temp=tempfile.TemporaryDirectory(dir=temporary);self.root=Path(self.temp.name)
  abi=json.loads((HERE.parent/'bf2-native/native-config-generated.json').read_text(encoding='utf-8-sig'))
  self.flags=tuple(abi['Offsets'][k] for k in ('AiEnhancementEnabled','AiAsyncEnabled','AiAsyncDebugEnabled'))
  self.config_version=abi['ConfigVersion'];self.config_bytes=abi['ConfigBytes']
  b=bytearray(2048);b[:2]=b'MZ';struct.pack_into('<I',b,60,128);b[128:132]=b'PE\0\0';struct.pack_into('<HH',b,132,0x14c,2);struct.pack_into('<H',b,148,224)
  opt=152;struct.pack_into('<H',b,opt,0x10b);struct.pack_into('<I',b,opt+16,0x1000);struct.pack_into('<III',b,opt+28,0x400000,4096,512);struct.pack_into('<II',b,opt+56,0x3000,512);struct.pack_into('<I',b,136,0x12345678)
  sec=opt+224
  for index,(va,ro,rs,flags) in enumerate([(0x1000,512,512,0x60000020),(0x2000,1024,1024,0xc0000040)]):
   struct.pack_into('<IIII',b,sec+index*40+8,rs,va,rs,ro);struct.pack_into('<I',b,sec+index*40+36,flags)
  b[512:640]=bytes(range(128));struct.pack_into('<II',b,1024,0x32434642,self.config_version)
  record=1100;record_rva=0x2000+record-1024;b[record:record+16]=b'BF2OEAIHOOKMETA1';struct.pack_into('<12I',b,record+16,0x31484941,1,80,0x400000,0x3000,0x12345678,0x1000,0,2,512,224,record_rva);b[record+64:record+96]=bytes(range(1,33))
  self.raw=bytes(b);self.template=self.root/'synthetic-product.data';self.template.write_bytes(b)
  self.metadata=dict(template_sha256=hashlib.sha256(b).hexdigest(),
   aiSettingsQuery=dict(version=1,bytes=36,queryRva=4096,configRva=8192,configVersion=self.config_version,configBytes=self.config_bytes),
   aiSessionApi=dict(version=2,policy=2,snapshotBytes=96),
   exports=dict(BF2OEQueryAiSettings=0x401000,QueryEnd=0x401020,
    BF2OEAiSessionBindVerified=0x401040,BindEnd=0x401060,
    BF2OEAiSessionSnapshot=0x401080,Next=0x4010a0,RuntimeConfig=0x402000))
 def tearDown(self):self.temp.cleanup()
 def produce(self,m=None,link_map=None,bridge=None,abi=None):
  path=self.root/'metadata.json';path.write_text(json.dumps(m or self.metadata))
  return producer.produce(self.template,path,HERE.parent/'native/runtime_config.generated.hpp',bridge or HERE.parent/'bf2-native/Assets/BF2OE.AIDLL.Async004E.dll',abi or HERE.parent/'bf2-native/Assets/BF2OE.AIDLL.Async004E.ABI.json',link_map=link_map)
 def consumer(self):
  path=HERE.parent/'ai-service/source/candidates/ai-joint-cancel-race-20261024/product_live_adapter.py'
  spec=importlib.util.spec_from_file_location('live_consumer_ail2_test',path)
  module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
  return module
 def test_simulated_product_real_bridge_metadata(self):
  m=self.produce();self.assertEqual(m['schema'],'BF2OE_AI_LIVE_BINDING_V4');self.assertEqual(tuple(m['config'][x] for x in ('version','bytes','parentOffset','childOffset','debugOffset')),(self.config_version,self.config_bytes,*self.flags));self.assertEqual(len(m['bridge']['windows']),54);self.assertIn('PackagedBinding',producer.header(m));self.assertEqual(m['bridge']['sha256'],hashlib.sha256((HERE.parent/'bf2-native/Assets/BF2OE.AIDLL.Async004E.dll').read_bytes()).hexdigest())
  self.assertEqual(m['sessionApi'],dict(version=2,policy=2,snapshotBytes=96,queryRva=4096,anchorRva=0x241d0,bindRva=4160,snapshotRva=4224))
 def test_stale_provenance(self):
  m=copy.deepcopy(self.metadata);m['template_sha256']='0'*64
  with self.assertRaisesRegex(ValueError,'provenance'):self.produce(m)
 def test_missing_new_symbol(self):
  m=copy.deepcopy(self.metadata);del m['aiSettingsQuery']
  with self.assertRaises(KeyError):self.produce(m)
 def test_ail2_projection_required(self):
  m=copy.deepcopy(self.metadata);del m['aiSessionApi']
  with self.assertRaises(KeyError):self.produce(m)
 def test_old_ail1_export_rejected(self):
  m=copy.deepcopy(self.metadata);m['exports']['BF2OEAiModuleLifetime']=0x402328
  with self.assertRaisesRegex(ValueError,'legacy AIL1'):self.produce(m)
 def test_python_consumer_rejects_legacy_metadata(self):
  packaged=self.produce();legacy=copy.deepcopy(packaged)
  legacy['schema']='BF2OE_AI_LIVE_BINDING_V2';legacy['lifetime']=dict(rva=9000,bytes=16,magic=0x314c4941,policy=1)
  raw=(json.dumps(legacy,sort_keys=True,separators=(',',':'))+'\n').encode()
  with self.assertRaisesRegex(ValueError,'unsupported live metadata schema'):
   self.consumer().validate_metadata(raw,hashlib.sha256(raw).hexdigest())
 def test_python_consumer_requires_exact_mapready_token_set(self):
  consumer=self.consumer();config=dict(native_lifecycle_abi=2,native_generation=7,
   native_module_token={'low':1,'high':0},native_session_nonce={'low':2,'high':0},
   native_lease_id={'low':3,'high':0},native_receipt='MapReady:7')
  consumer.ProductAdapter._validate_native_session(config)
  bad=copy.deepcopy(config);bad['native_lifecycle_abi']=1
  with self.assertRaisesRegex(RuntimeError,'AIL2 MapReady'):consumer.ProductAdapter._validate_native_session(bad)
  bad=copy.deepcopy(config);bad['native_lease_id']={'low':0,'high':0}
  with self.assertRaisesRegex(RuntimeError,'native_lease_id'):consumer.ProductAdapter._validate_native_session(bad)
 def test_ail2_host_exports_required(self):
  for key in ('BF2OEAiSessionBindVerified','BF2OEAiSessionSnapshot'):
   m=copy.deepcopy(self.metadata);del m['exports'][key]
   with self.assertRaisesRegex(ValueError,'missing AIL2 host export'):self.produce(m)
 def test_invalid_ail2_wire_projection(self):
  m=copy.deepcopy(self.metadata);m['aiSessionApi']['snapshotBytes']=16
  with self.assertRaisesRegex(ValueError,'AIL2 session API'):self.produce(m)
 def test_out_of_image_host_export_rejected(self):
  m=copy.deepcopy(self.metadata);m['exports']['BF2OEAiSessionSnapshot']=0x500000
  with self.assertRaisesRegex(ValueError,'export bounds'):self.produce(m)
 def test_future_layout_bound_by_field_name(self):
  header=self.root/'future.hpp'
  header.write_text('struct Config { u32 magic, version, extra, AiAsyncDebugEnabled, AiAsyncEnabled, AiEnhancementEnabled; };\nRuntimeConfigVersion=9001;')
  image=bytearray(self.raw);struct.pack_into('<I',image,1028,9001);self.template.write_bytes(image)
  m=copy.deepcopy(self.metadata);m['aiSettingsQuery'].update(configVersion=9001,configBytes=24)
  m['template_sha256']=hashlib.sha256(image).hexdigest()
  path=self.root/'metadata.json';path.write_text(json.dumps(m))
  assets=HERE.parent/'bf2-native/Assets'
  def build():
   return producer.produce(self.template,path,header,assets/'BF2OE.AIDLL.Async004E.dll',assets/'BF2OE.AIDLL.Async004E.ABI.json')
  packaged=build()
  raw=json.dumps(packaged).encode()
  consumer=self.consumer()
  cfg=consumer.validate_metadata(raw,hashlib.sha256(raw).hexdigest())['config']
  self.assertEqual((cfg['parentOffset'],cfg['childOffset'],cfg['debugOffset']),(20,16,12))
  self.assertTrue(consumer._validate_runtime_config(struct.pack('<6I',cfg['magic'],9001,0,1,1,1),cfg))
  for key,bad in [('version',0),('bytes',23),('bytes',16),('childOffset',12),('parentOffset',24),('debugOffset',9)]:
   wrong=copy.deepcopy(packaged);wrong['config'][key]=bad
   raw=json.dumps(wrong).encode()
   with self.assertRaises(ValueError):consumer.validate_metadata(raw,hashlib.sha256(raw).hexdigest())
  header.write_text(header.read_text().replace('extra','AiAsyncEnabled'))
  with self.assertRaisesRegex(ValueError,'field ABI'):build()
 def test_wrong_config_size(self):
  m=copy.deepcopy(self.metadata);m['aiSettingsQuery']['configBytes']=self.config_bytes-4
  with self.assertRaisesRegex(ValueError,'config ABI'):self.produce(m)
 def test_wrong_config_version_in_query(self):
  m=copy.deepcopy(self.metadata);m['aiSettingsQuery']['configVersion']=self.config_version-1
  with self.assertRaisesRegex(ValueError,'config ABI'):self.produce(m)
 def test_wrong_config_version_in_image(self):
  b=bytearray(self.raw);struct.pack_into('<I',b,1028,self.config_version-1);self.template.write_bytes(b)
  m=copy.deepcopy(self.metadata);m['template_sha256']=hashlib.sha256(b).hexdigest()
  with self.assertRaisesRegex(ValueError,'config bytes'):self.produce(m)
 def test_wrong_symbol(self):
  m=copy.deepcopy(self.metadata);m['exports']['RuntimeConfig']+=4
  with self.assertRaisesRegex(ValueError,'symbol mismatch'):self.produce(m)
 def test_unbounded_query(self):
  m=copy.deepcopy(self.metadata);del m['exports']['QueryEnd']
  m['exports']['BF2OEAiSessionBindVerified']=0x402000
  m['exports']['BindEnd']=0x402020
  m['exports']['BF2OEAiSessionSnapshot']=0x402040
  m['exports']['Next']=0x402060
  # Query spans the rest of its executable section, so fail file-backed read.
  with self.assertRaises(ValueError):self.produce(m)
 def test_same_build_link_map_bounds_snapshot_by_next_code_symbol(self):
  m=copy.deepcopy(self.metadata);m['exports'].pop('Next')
  link_map=self.root/'payload.map'
  link_map.write_text(''' payload\n Preferred load address is 00400000\n Address Publics by Value Rva+Base Lib:Object\n 0001:00001000 _BF2OEQueryAiSettings 00401000 f runtime.obj\n 0001:00001020 ?query_tail@@YAXXZ 00401020 f runtime.obj\n 0001:00001040 _BF2OEAiSessionBindVerified 00401040 f ai.obj\n 0001:00001080 _BF2OEAiSessionSnapshot 00401080 f ai.obj\n 0001:000010c0 ?snapshot_tail@@YAXXZ 004010c0 f ai.obj\n 0002:00002000 _RuntimeConfig 00402000 runtime.obj\n''')
  packaged=self.produce(m,link_map)
  windows={window['rva']:window for window in packaged['product']['windows']}
  self.assertEqual(len(bytes.fromhex(windows[0x1080]['hex'])),0x40)
 def test_same_build_link_map_rejects_mismatched_export_projection(self):
  link_map=self.root/'payload.map'
  m=copy.deepcopy(self.metadata);m['exports']['BF2OEAiSessionSnapshot']+=4
  link_map.write_text(''' payload\n Address Publics by Value Rva+Base Lib:Object\n 0001:00001000 _BF2OEQueryAiSettings 00401000 f runtime.obj\n 0001:00001020 ?query_tail@@YAXXZ 00401020 f runtime.obj\n 0001:00001040 _BF2OEAiSessionBindVerified 00401040 f ai.obj\n 0001:00001080 _BF2OEAiSessionSnapshot 00401080 f ai.obj\n 0001:000010a0 ?snapshot_tail@@YAXXZ 004010a0 f ai.obj\n''')
  with self.assertRaisesRegex(ValueError,'relocation mismatch'):
   self.produce(m,link_map)
 def with_query_relocations(self,offsets,target):
  b=bytearray(self.template.read_bytes());entries=[0x3000+offset for offset in offsets]
  if len(entries)%2:entries.append(0) # IMAGE_REL_BASED_ABSOLUTE block padding
  block=struct.pack('<II',4096,8+2*len(entries))+struct.pack('<'+'H'*len(entries),*entries)
  b[1920:1920+len(block)]=block
  struct.pack_into('<II',b,152+96+5*8,8192+(1920-1024),len(block))
  struct.pack_into('<I',b,512+offsets[0],target)
  self.template.write_bytes(b);m=copy.deepcopy(self.metadata);m['template_sha256']=hashlib.sha256(b).hexdigest()
  return m
 def test_query_config_child_relocation_preserved(self):
  m=self.produce(self.with_query_relocations([8],0x402000+self.flags[1]))
  window=m['product']['windows'][0]
  self.assertEqual(window['relocations'],[8])
  self.assertEqual(struct.unpack_from('<I',bytes.fromhex(window['hex']),8)[0],0x402000+self.flags[1])
 def test_query_wrong_config_target_rejected(self):
  with self.assertRaisesRegex(ValueError,'unexpected query relocation target'):
   self.produce(self.with_query_relocations([8],0x402000+8))
 def test_query_partial_relocation_rejected(self):
  with self.assertRaisesRegex(ValueError,'partial relocation'):
   self.produce(self.with_query_relocations([126],0x402000+self.flags[1]))
 def test_query_overlapping_relocations_rejected(self):
  with self.assertRaisesRegex(ValueError,'overlapping query relocations'):
   self.produce(self.with_query_relocations([8,10],0x402000+self.flags[1]))
 def test_simulated_208_byte_six_relocation_producer_consumer_closure(self):
  # Real observed offsets/shape, SYNTHETIC bytes and memory only, no Windows API.
  offsets=[89,101,113,119,125,159];targets=[0,4,*self.flags,0]
  m=self.with_query_relocations(offsets,0x402000)
  m['exports']['QueryEnd']=0x401000+208
  m['exports']['BF2OEAiSessionBindVerified']=0x401000+224
  m['exports']['BindEnd']=0x401000+240
  m['exports']['BF2OEAiSessionSnapshot']=0x401000+256
  m['exports']['Next']=0x401000+272
  b=bytearray(self.template.read_bytes());b[512:512+208]=bytes(range(208))
  for offset,target in zip(offsets,targets):struct.pack_into('<I',b,512+offset,0x402000+target)
  self.template.write_bytes(b);m['template_sha256']=hashlib.sha256(b).hexdigest()
  packaged=self.produce(m);window=packaged['product']['windows'][0]
  self.assertEqual(len(bytes.fromhex(window['hex'])),208);self.assertEqual(window['relocations'],offsets)
  candidates=[HERE.parent/'ai-service/source/candidates/ai-joint-cancel-race-20261024/product_live_adapter.py',
              HERE.parents[2]/'ai-product-prototype/service/source_overlay/ai-joint-snapshot-20261024/product_live_adapter.py',
              HERE.parents[2]/'service-closure/ai-joint-snapshot-20261024/product_live_adapter.py']
  path=next((p for p in candidates if p.is_file()),None)
  self.assertIsNotNone(path,'matching service overlay or materialized service-closure required')
  spec=importlib.util.spec_from_file_location('live_consumer_packaging_test',path)
  consumer=importlib.util.module_from_spec(spec);spec.loader.exec_module(consumer)
  raw=(json.dumps(packaged,sort_keys=True,separators=(',',':'))+'\n').encode()
  self.assertEqual(consumer.validate_metadata(raw,hashlib.sha256(raw).hexdigest()),packaged)
 def test_invalid_pe(self):
  with self.assertRaises(ValueError):producer.PE(bytes(512))
 def bridge_output(self):return HERE.parent/'ai-service/source/candidates/ai-aidll-bridge-20261024/output'
 def preparation(self):
  path=HERE.parent/'ai-service/prepare_product_runtime.py';spec=importlib.util.spec_from_file_location('bridge_prepare_fixture',path)
  module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module);return module
 def closed_branch(self):
  branch=self.root/'branch';source=self.bridge_output();body=(source/'AIDLL.dll').read_bytes();raw=(source/'ABI.json').read_bytes()
  for name,value in {
   'work/ai-service/source/candidates/ai-aidll-bridge-20261024/output/AIDLL.dll':body,
   'work/ai-service/source/candidates/ai-aidll-bridge-20261024/output/ABI.json':raw,
   'work/bf2-native/Assets/BF2OE.AIDLL.Async004E.dll':body,
   'work/bf2-native/Assets/BF2OE.AIDLL.Async004E.ABI.json':raw,
   'work/ai-service/assets/ai-bridge/AIDLL.dll':body,
   'work/ai-service/assets/ai-bridge/ABI.json':raw,
   'work/bf2-native/Assets/BF2OE.AIDLL.V022.dll':(HERE.parent/'bf2-native/Assets/BF2OE.AIDLL.V022.dll').read_bytes()}.items():
   path=branch/name;path.parent.mkdir(parents=True,exist_ok=True);path.write_bytes(value)
  return branch
 def test_current_generated_bridge_accepted_without_fixed_digest(self):
  source=self.bridge_output();m=self.produce(bridge=source/'AIDLL.dll',abi=source/'ABI.json')
  a=json.loads((source/'ABI.json').read_text(encoding='utf-8-sig'))
  self.assertEqual(m['bridge']['sha256'],a['image_sha256'].lower());self.assertEqual(m['bridge']['fileBytes'],a['file_size'])
  producer.validate_bridge((source/'AIDLL.dll').read_bytes(),a,(HERE.parent/'bf2-native/Assets/BF2OE.AIDLL.V022.dll').read_bytes())
 def test_new_abi_rejects_old_asset_or_forged_manifest_hash(self):
  source=self.bridge_output();a=json.loads((source/'ABI.json').read_text(encoding='utf-8-sig'));body=(source/'AIDLL.dll').read_bytes()
  forged=copy.deepcopy(a);forged['image_sha256']='0'*64
  with self.assertRaisesRegex(ValueError,'identity/layout'):producer.validate_bridge(body,forged)
  old=(HERE.parent/'bf2-native/Assets/BF2OE.AIDLL.Async004E.dll').read_bytes()
  if old==body:
   stale=bytearray(body);stale[-1]^=1;old=bytes(stale) # Keep the rejection fixture active after synchronization.
  with self.assertRaisesRegex(ValueError,'identity/layout'):producer.validate_bridge(old,a)
  forged=copy.deepcopy(a);forged['dispatch_entries'][0]['patched_hex']='00'+forged['dispatch_entries'][0]['patched_hex'][2:]
  with self.assertRaisesRegex(ValueError,'ABI bytes'):producer.validate_bridge(body,forged)
 def test_preparation_requires_exact_source_product_service_pairs(self):
  branch=self.closed_branch();prepare=self.preparation();self.assertEqual(prepare.verify_bridge_inputs(branch,producer)['sha256'],hashlib.sha256((self.bridge_output()/'AIDLL.dll').read_bytes()).hexdigest())
  target=branch/'work/ai-service/assets/ai-bridge/AIDLL.dll';body=target.read_bytes();target.write_bytes(body[:-1])
  with self.assertRaisesRegex(ValueError,'source/product/service identity'):prepare.verify_bridge_inputs(branch,producer)
  target.write_bytes(body);abi=branch/'work/bf2-native/Assets/BF2OE.AIDLL.Async004E.ABI.json';abi.write_bytes(abi.read_bytes()+b' ')
  with self.assertRaisesRegex(ValueError,'source/product/service identity'):prepare.verify_bridge_inputs(branch,producer)
 def test_preparation_rejects_same_forged_manifest_in_every_copy(self):
  branch=self.closed_branch();raw=json.loads((self.bridge_output()/'ABI.json').read_text(encoding='utf-8-sig'));raw['image_sha256']='0'*64
  for relative in ('work/ai-service/source/candidates/ai-aidll-bridge-20261024/output/ABI.json','work/bf2-native/Assets/BF2OE.AIDLL.Async004E.ABI.json','work/ai-service/assets/ai-bridge/ABI.json'):
   (branch/relative).write_text(json.dumps(raw),encoding='utf-8')
  with self.assertRaisesRegex(ValueError,'identity/layout'):self.preparation().verify_bridge_inputs(branch,producer)
 def test_full_and_components_share_build_sync_identity_native_order(self):
  tree=ast.parse((HERE.parents[1]/'build-tools/build.py').read_text(encoding='utf-8-sig'))
  functions={n.name:n for n in tree.body if isinstance(n,ast.FunctionDef)};native=functions['build_native'];calls=[n for n in ast.walk(native) if isinstance(n,ast.Call)]
  bridge=next(n.lineno for n in calls if isinstance(n.func,ast.Name) and n.func.id=='run' and 'build_bridge.py' in ast.unparse(n))
  sync=next(n.lineno for n in calls if isinstance(n.func,ast.Name) and n.func.id=='sync_r5_ai_bridge_v2')
  identity=next(n.lineno for n in calls if isinstance(n.func,ast.Name) and n.func.id=='verify_native_ai_bridge_identity_fixture')
  affinity=next(n.lineno for n in calls if isinstance(n.func,ast.Name) and n.func.id=='stage' and 'affinity' in ast.unparse(n))
  compile_native=next(n.lineno for n in calls if isinstance(n.func,ast.Name) and n.func.id=='run' and 'build_current_native.py' in ast.unparse(n))
  self.assertLess(bridge,sync);self.assertLess(sync,identity);self.assertLess(identity,affinity);self.assertLess(affinity,compile_native)
  for name in ('worker','host_update'):
   self.assertTrue(any(isinstance(n,ast.Name) and n.id=='build_native' for n in ast.walk(functions[name])))
  self.assertFalse(any(isinstance(n,ast.Name) and n.id in ('sync_r5_ai_bridge_v2','verify_native_ai_bridge_identity_fixture') for n in ast.walk(functions['worker'])))
if __name__=='__main__':unittest.main()
