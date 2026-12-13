"""Source contracts for the UI, shared startup, and the paired HUD component."""
import json
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
HOST = ROOT / 'work/bf2-native'
NATIVE = ROOT / 'work/native'


def read(path):
    return path.read_text(encoding='utf-8-sig')


class HudSettings(unittest.TestCase):
    def test_binary_slots_and_defaults_stay_bound(self):
        registry = json.loads(read(HOST/'settings-registry.json'))
        fields = [field for field in registry['fields'] if field['stableKey'].startswith('hud-widescreen.')]
        self.assertEqual(len(fields), 1)
        field = fields[0]
        self.assertEqual((field['stableKey'], field['currentProperty'], field['default']),
                         ('hud-widescreen.mode', 'HudWidescreenMode', 0))
        self.assertEqual(field['migrationRule']['missingDefault'], 0)
        offset = field['nativeEncoding']['offset']
        native = json.loads(read(HOST/'native-config-generated.json'))
        self.assertEqual(native['Offsets']['HudWidescreenMode'], offset)
        self.assertEqual(native['Defaults'][offset//4], field['default'])

    def test_ui_projects_only_off_and_paired_component(self):
        rows = read(HOST/'FeatureUiRows.cs')
        self.assertIn('"宽屏 HUD 适配",new[]{"关闭","开启"}', rows)
        self.assertIn('UiChoice(v.HudWidescreenMode)', rows)
        main = read(HOST/'MainForm.cs')
        self.assertIn('settingsDraft.HudWidescreenMode=HudBackendResources.DraftMode(choice)', main)
        self.assertIn('HudWidescreenReadiness.CanSelectUi(choice)', main)
        self.assertIn('"hud-widescreen"', main.split('bool RequestedDefaultRow(int row)', 1)[1].split('}', 1)[0])
        settings = read(HOST/'Settings.cs')
        self.assertIn('return mode==0||mode==2&&PrivateBackendSupported;', settings)
        self.assertIn('HudBackendResources.EmbeddedReady', settings)
        setter = settings.split('public void Set(string id,bool on)', 1)[1]
        self.assertEqual(setter.count('case "hud-widescreen"'), 1)
        self.assertNotIn('hud-widescreen', read(HOST/'WeaponActionModule.cs'))

    def test_no_old_hud_dispatch_in_current_build(self):
        registry = json.loads(read(HOST/'settings-registry.json'))
        dispatch = {row['group']:row['currentCv90Expression'] for row in registry['sharedDispatchExpressions']}
        self.assertNotIn('hud-widescreen', dispatch)
        self.assertNotIn('hud-widescreen-reference', dispatch)
        self.assertIn('s.HudWidescreenMode!=0', dispatch['native-startup'])
        runtime = read(NATIVE/'runtime.cpp')
        self.assertIn('RuntimeConfig.hudWidescreenMode==2', runtime)
        startup = read(NATIVE/'missing_texture_startup/hud_product_startup.hpp')
        self.assertIn('BF2OEHudProductMode()!=2', startup)
        self.assertIn('startHudProduct();', read(NATIVE/'missing_texture_startup/missing_texture_startup.cpp'))

    def test_paired_components_use_the_shared_resource_plan(self):
        resources = read(HOST/'Host/Resources/HudBackendResources.cs')
        self.assertIn('if(mode!=0&&mode!=2)', resources)
        self.assertIn('ResourcePlanner.PlanManagedFile', resources)
        self.assertIn('ResourcePlanner.ManagedFilePending(snapshot,Dll,enabled', resources)
        self.assertIn('ResourcePlanner.ManagedFilePending(snapshot,Loader,enabled', resources)
        planner = read(HOST/'Host/Resources/ResourcePlanner.cs')
        self.assertIn('HudBackendResources.Plan(binding,after.HudWidescreenMode)', planner)
        self.assertIn('HudBackendResources.Pending(snapshot,settings.HudWidescreenMode)', planner)

    def test_product_planning_and_catalog_keep_current_guard(self):
        builder = read(HOST/'Host/Build/CurrentPeBuilder.cs')
        self.assertLess(builder.index('HudWidescreenReadiness.RequireSupported'),
                        builder.index('new RuntimeProjection'))
        catalog = json.loads(read(HOST/'current-catalog-definition.json'))
        self.assertEqual(len([m for m in catalog['Modules'] if m['Id']=='hud-widescreen']),1)
        self.assertNotIn('hud-widescreen',json.dumps(catalog['OwnedSites']))


if __name__ == '__main__':
    unittest.main(verbosity=2)
