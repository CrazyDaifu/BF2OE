"""Local hook-window manifest checks; does not load game binaries."""
import copy,hashlib,importlib.util,json,os,pathlib,struct,sys,tempfile,unittest
import pefile
from unittest import mock
P=pathlib.Path(__file__).resolve().parents[1]
WORK=P.parent.parent
ARTIFACTS=pathlib.Path(os.environ.get('BF2OE_HUD_TEST_ARTIFACTS',WORK/'artifacts/bf2-native-v440'))
spec=importlib.util.spec_from_file_location('manifest',P/'generate_manifest.py')
m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)
binding_spec=importlib.util.spec_from_file_location('product_binding',P.parent/'produce_binding.py')
product_binding=importlib.util.module_from_spec(binding_spec);binding_spec.loader.exec_module(product_binding)
sys.path.insert(0,str(P.parent))
package_spec=importlib.util.spec_from_file_location('package_product',P.parent/'package_product.py')
package_product=importlib.util.module_from_spec(package_spec);package_spec.loader.exec_module(package_product)
class LocalHookManifest(unittest.TestCase):
 def test_actual_hook_windows_are_scoped(self):
  self.assertEqual([r for r,_,_ in m.WINDOWS[0]], [0x42d386,0x42d404,0x4358f0])
  for renderer in m.WINDOWS[1:]:
   self.assertEqual([r for r,_,_ in renderer],[0x57f9,0x8c1af,0x8cf9b,0x8d0f5])
 def test_split_hook_bytes_are_in_the_verified_body(self):
  rva,raw,_=m.WINDOWS[0][2];b=bytes.fromhex(raw)
  self.assertEqual(b[0x435904-rva:0x435904-rva+6],bytes.fromhex('8b 55 10 8b 4e 08'))
  self.assertEqual(b[0x43591a-rva:0x43591a-rva+6],bytes.fromhex('8b 45 10 8b 4d 0c'))
 def test_expected_bytes_are_nonempty_and_have_no_file_profile_fields(self):
  for profile in m.WINDOWS:
   for rva,raw,relocs in profile:
    self.assertGreater(rva,0);self.assertTrue(bytes.fromhex(raw));self.assertTrue(all(x+4<=len(bytes.fromhex(raw)) for x in relocs))
  generated=m.render()
  for forbidden in ('sha256','TimeDateStamp','timestamp','imageBytes','SizeOfImage=0x'):
   self.assertNotIn(forbidden,generated)
 def test_codegen_matches_checked_header(self):
  self.assertEqual((P/'src'/'manifest.hpp').read_text(encoding='utf-8'),m.render())
 def test_mode2_binding_matches_stock_canvas(self):
  template=ARTIFACTS/'runtime-template.exe'
  metadata=ARTIFACTS/'runtime.json'
  binding=product_binding.produce(template,metadata,WORK/'native/runtime_config.generated.hpp',P/'src/manifest.hpp')
  windows={w['rva']:bytes.fromhex(w['hex']) for w in binding['windows']}
  self.assertEqual(len(windows),len(binding['windows']))
  with pefile.PE(data=template.read_bytes()) as pe:
   for rva,encoded in product_binding.STOCK_CANVAS_WINDOWS:
    expected=bytes.fromhex(encoded)
    self.assertEqual(windows[rva],expected)
    self.assertEqual(pe.get_data(rva,len(expected)),expected)
  self.assertGreater(package_product.verify_current_binding(binding),0)

class CurrentBuildBinding(unittest.TestCase):
 @classmethod
 def setUpClass(cls):
  cls.template=ARTIFACTS/'runtime-template.exe'
  cls.metadata_path=ARTIFACTS/'runtime.json'
  cls.metadata=json.loads(cls.metadata_path.read_text(encoding='utf-8-sig'))
  cls.binding=product_binding.produce(cls.template,cls.metadata_path,WORK/'native/runtime_config.generated.hpp',P/'src/manifest.hpp')
 def test_current_query_can_move_without_changing_stock_calls(self):
  current=copy.deepcopy(self.binding)
  current['queryRva']+=0x1000;current['windows'][0]['rva']=current['queryRva'];current['configRva']+=0x1000
  query=current['windows'][0];data=bytearray.fromhex(query['hex'])
  for offset in query['relocations']:
   struct.pack_into('<I',data,offset,struct.unpack_from('<I',data,offset)[0]+0x1000)
  query['hex']=data.hex()
  self.assertEqual(package_product.verify_current_binding(current),len(query['relocations']))
 def test_old_binding_absent_or_corrupt_is_not_an_input(self):
  class ReachedOutput(Exception):pass
  temp_root=P.parents[2]/'temp/hud-unified-r7-20261028/binding';temp_root.mkdir(parents=True,exist_ok=True)
  with tempfile.TemporaryDirectory(dir=temp_root) as folder:
   target=pathlib.Path(folder);self.assertTrue(target.resolve().is_relative_to(temp_root.resolve()))
   (target/'component/src').mkdir(parents=True)
   for old in (None,b'invalid old generated JSON'):
    if old is not None:(target/'product-binding.json').write_bytes(old)
    with mock.patch.object(package_product,'R',target),mock.patch.object(package_product,'produce',return_value=self.binding),mock.patch.object(package_product,'header',side_effect=ReachedOutput):
     with self.assertRaises(ReachedOutput):package_product.package()
 def test_window_order_is_fixed_without_duplicates(self):
  current=copy.deepcopy(self.binding);current['windows'][4],current['windows'][5]=current['windows'][5],current['windows'][4]
  with self.assertRaises(ValueError):package_product.verify_current_binding(current)
 def test_mode_offset_is_stable(self):
  current=copy.deepcopy(self.binding);current['modeOffset']=664
  with self.assertRaises(ValueError):package_product.verify_current_binding(current)
 def test_query_relocations_cannot_be_empty_duplicate_partial_or_foreign(self):
  for relocations in ([],[10,10],[len(bytes.fromhex(self.binding['windows'][0]['hex']))-2]):
   current=copy.deepcopy(self.binding);current['windows'][0]['relocations']=relocations
   with self.subTest(relocations=relocations),self.assertRaises(ValueError):package_product.verify_current_binding(current)
  current=copy.deepcopy(self.binding);query=current['windows'][0];data=bytearray.fromhex(query['hex'])
  struct.pack_into('<I',data,query['relocations'][0],0x12345678);query['hex']=data.hex()
  with self.assertRaises(ValueError):package_product.verify_current_binding(current)
 def test_mode2_binding_rejects_a_rewritten_call(self):
  current=copy.deepcopy(self.binding)
  current['windows'][-1]['hex']='e800000000'
  with self.assertRaises(ValueError):package_product.verify_current_binding(current)
 def test_final_composition_rejects_a_rewritten_stock_call(self):
  raw=bytearray(self.template.read_bytes())
  with pefile.PE(data=raw) as pe:offset=pe.get_offset_from_rva(0x362054)
  raw[offset+1]^=1
  metadata=copy.deepcopy(self.metadata);metadata['template_sha256']=hashlib.sha256(raw).hexdigest()
  temp_root=WORK.parent/'temp/hud-mode2-binding-fixture';temp_root.mkdir(parents=True,exist_ok=True)
  with tempfile.TemporaryDirectory(dir=temp_root) as folder:
   output=pathlib.Path(folder)
   for name in ('payload.exe','payload.map'):(output/name).hardlink_to(ARTIFACTS/name)
   template=output/'composed.bin';template.write_bytes(raw)
   meta=output/'composed.json';meta.write_text(json.dumps(metadata),encoding='utf-8')
   with self.assertRaisesRegex(ValueError,'stock canvas window differs'):
    product_binding.produce(template,meta,WORK/'native/runtime_config.generated.hpp',P/'src/manifest.hpp')
if __name__=='__main__':unittest.main()
