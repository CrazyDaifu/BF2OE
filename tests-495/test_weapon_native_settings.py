"""Source/generation contract checks only; does not execute C# or build a product."""
import importlib.util
import json
from pathlib import Path
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
HOST = ROOT / 'work/bf2-native'
ROWS = [('force-recoil-return', 'ForceRecoilReturnEnabled', 'forceRecoilReturnEnabled'),
        ('sprint-fire', 'SprintFireEnabled', 'sprintFireEnabled'),
        ('jump-fire', 'JumpFireEnabled', 'jumpFireEnabled'),
        ('persistent-weapon-crosshair', 'PersistentWeaponCrosshairEnabled', 'persistentWeaponCrosshairEnabled')]

class WeaponNativeSettings(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.registry = json.loads((HOST/'settings-registry.json').read_text())
        cls.fields = {f['stableKey']:f for f in cls.registry['fields']}
        with tempfile.TemporaryDirectory(prefix='weapon-settings-',dir=ROOT/'temp') as temp:
            source=Path(temp)/'bf2-native';source.mkdir()
            for name in ('settings-registry.json','feature-contracts.json'):
                (source/name).write_bytes((HOST/name).read_bytes())
            spec=importlib.util.spec_from_file_location('settings_generator',HOST/'generate_settings.py')
            module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
            module.SRC=source
            out=Path(temp)/'out';module.generate(out,host_only=True)
            cls.generated=(out/'SettingsRegistry.g.cs').read_text(encoding='utf-8-sig')
            cls.dispatch=(out/'CurrentDispatch.g.cs').read_text(encoding='utf-8-sig')

    def test_append_only_abi_and_reserved(self):
        r=self.registry
        for i,(key,prop,member) in enumerate(ROWS):
            f=self.fields[key+'.enabled']
            self.assertEqual((f['currentProperty'],f['nativeEncoding']['member'],f['nativeEncoding']['offset']),
                             (prop,member,644+4*i))
            self.assertIn('words[%d]=(s.%s?1u:0u);'%(161+i,prop),self.generated)
        native=json.loads((HOST/'native-config-generated.json').read_text(encoding='utf-8-sig'))
        self.assertEqual(native['Defaults'][161:165],[1,1,1,1])
        self.assertEqual(len(native['Defaults']),r['runtimeAbi']['configWords'])
        self.assertTrue(all(native['Defaults'][row['offset']//4]==0 for row in r['reservedNativeSlots']))

    def test_optional_independent_boolean_switches(self):
        fixed={f['key'] for f in self.registry['fixedFeaturePolicy']['fields']}
        override_source=(ROOT/'work/native/action_core/WeaponProfileFireModes.h').read_text(encoding='utf-8-sig')
        for key,prop,member in ROWS:
            f=self.fields[key+'.enabled']
            self.assertTrue(f['default']);self.assertTrue(f['persist'])
            self.assertEqual(f['type'],'bool');self.assertNotIn(f['stableKey'],fixed)
            self.assertEqual(self.registry['featurePredicates'][key],{'key':key+'.enabled','eq':True})
            if key in ('sprint-fire','jump-fire'):
                self.assertIn('case "'+key+'":return true;',self.dispatch)
                self.assertIn('WeaponProfileFireMode(actor,RuntimeConfig.'+member+'!=0,',override_source)
            else:
                self.assertIn('case "'+key+'":return s.'+prop+';',self.dispatch)
            self.assertIn('case "'+key+'":return s.'+prop+'==true;',self.generated)
            self.assertIn('s.'+prop+'=true;',self.generated)

    def test_weapon_controls_have_separate_settings(self):
        module=(HOST/'WeaponActionModule.cs').read_text(encoding='utf-8-sig')
        catalog=(HOST/'MainForm.WorkspaceCatalog.cs').read_text(encoding='utf-8-sig')
        settings=(HOST/'Settings.cs').read_text(encoding='utf-8-sig')
        for key,prop,_ in ROWS:
            placement=catalog if key=='persistent-weapon-crosshair' else module
            self.assertIn('"'+key+'"',placement)
            self.assertIn('case "'+key+'":'+prop+'=on;break;',settings)

    def test_generator_idempotence(self):
        paths=[HOST/'feature-contracts.json',HOST/'native-config-generated.json',ROOT/'work/native/runtime_config.generated.hpp',ROOT/'work/drop/runtime_adapter.generated.hpp',ROOT/'work/crawl/runtime_abi.hpp']
        before={p:p.read_bytes() for p in paths}
        spec=importlib.util.spec_from_file_location('settings_generator',HOST/'generate_settings.py');module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
        with tempfile.TemporaryDirectory(prefix='weapon-settings-idempotence-',dir=ROOT/'temp') as temp:
            root=Path(temp);source=root/'bf2-native';source.mkdir()
            for name in ('settings-registry.json','feature-contracts.json'):
                (source/name).write_bytes((HOST/name).read_bytes())
            for name in ('native','drop','crawl'):(root/name).mkdir()
            module.SRC=source
            out=root/'out';report=module.generate(out)
            self.assertEqual(report['PersistentKeys'],self.registry['counts']['persistedCanonicalKeys'])
            self.assertEqual((out/'SettingsRegistry.g.cs').read_text(encoding='utf-8-sig'),self.generated)
            for path in paths:
                # Text generators use platform-native newlines; compare every other byte exactly.
                self.assertEqual(path.read_bytes().replace(b'\r\n', b'\n'),
                                 (root/path.relative_to(ROOT/'work')).read_bytes().replace(b'\r\n', b'\n'))
            first=(out/'SettingsRegistry.g.cs').read_bytes();module.generate(out)
            self.assertEqual(first,(out/'SettingsRegistry.g.cs').read_bytes())
        self.assertEqual(before,{p:p.read_bytes() for p in paths})

if __name__=='__main__': unittest.main(verbosity=2)
