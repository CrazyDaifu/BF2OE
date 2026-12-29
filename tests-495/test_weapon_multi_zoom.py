"""N-03a multi-level zoom: production policy fixture and source/ABI wiring checks."""
from pathlib import Path
import gzip
import json
import os
import re
import runpy
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
HOST = ROOT / 'work/bf2-native'
NATIVE = ROOT / 'work/native'
SITES = (0x753088, 0x753095, 0x75317b, 0x753190, 0x753658, 0x7536a7)


def text(relative):
    return (ROOT / relative).read_text(encoding='utf-8-sig')


class WeaponMultiZoomSource(unittest.TestCase):
    def setUp(self):
        self.registry = json.loads(text('work/bf2-native/settings-registry.json'))
        self.contracts = json.loads(text('work/bf2-native/feature-contracts.json'))
        self.catalog = json.loads(text('work/bf2-native/current-catalog-definition.json'))
        self.generated = json.loads(text('work/bf2-native/native-config-generated.json'))
        self.project = json.loads(text('work/bf2-native/project.json'))
        self.fields = {row['stableKey']: row for row in self.registry['fields']}

    def test_abi_fields_catalog_and_contracts(self):
        enabled = self.fields['weapon-multi-zoom.enabled']
        key = self.fields['weapon-multi-zoom.key']
        self.assertEqual(enabled['featureId'], 'weapon-multi-zoom')
        self.assertEqual(enabled['currentProperty'], 'WeaponMultiZoomEnabled')
        self.assertEqual((enabled['type'], enabled['default']), ('bool', True))
        self.assertEqual(enabled['nativeEncoding'], {
            'configVersion': 148, 'offset': 816, 'bytes': 4,
            'member': 'WeaponMultiZoomEnabled', 'kind': 'bool-u32-le',
            'sourceInitializer': 1, 'transform': 'identity', 'group': 'weapon-multi-zoom'})
        self.assertEqual(key['featureId'], 'weapon-multi-zoom')
        self.assertEqual(key['currentProperty'], 'WeaponMultiZoomKey')
        self.assertEqual((key['type'], key['default'], key['minimum'], key['maximum']), ('int', 86, 8, 255))
        self.assertEqual(key['nativeEncoding']['offset'], 820)
        self.assertEqual(key['nativeEncoding']['member'], 'WeaponMultiZoomKey')
        self.assertEqual(self.registry['runtimeAbi'],
                         {'configVersion': 148, 'configBytes': 824, 'configWords': 206})
        self.assertEqual(self.registry['featurePredicates']['weapon-multi-zoom'],
                         {'key': 'weapon-multi-zoom.enabled', 'eq': True})
        dispatch = next(row for row in self.registry['sharedDispatchExpressions']
                        if row['group'] == 'weapon-multi-zoom')
        self.assertEqual(dispatch['sourceExpression'], 's.WeaponMultiZoomEnabled')
        self.assertEqual(dispatch['declaredFeatureOwners'], ['weapon-multi-zoom'])
        self.assertEqual(self.contracts['Groups']['weapon-multi-zoom']['Owners'], ['weapon-multi-zoom'])
        self.assertEqual(self.contracts['Dependencies']['weapon-multi-zoom'], [])
        self.assertIn('weapon-multi-zoom', self.contracts['FeatureIds'])
        module = next(row for row in self.catalog['Modules'] if row['Id'] == 'weapon-multi-zoom')
        self.assertEqual(module['Name'], '多级变焦（默认 V + 滚轮）')
        self.assertIn('混合瞄准时不可用', module['Description'])
        self.assertEqual(self.generated['ConfigVersion'], 148)
        self.assertEqual(self.generated['Offsets']['WeaponMultiZoomEnabled'], 816)
        self.assertEqual(self.generated['Offsets']['WeaponMultiZoomKey'], 820)
        header = text('work/native/runtime_config.generated.hpp')
        self.assertIn('WeaponMultiZoomEnabled', header)
        self.assertIn('static const u32 RuntimeConfigVersion=148;', header)
        self.assertEqual(self.project['BuildOutputSubdirectory'], 'BF2OE_R188S2')
        self.assertEqual(self.project['SettingsKeys'], 218)

    def test_native_input_ownership_and_mode_gate(self):
        runtime = text('work/native/runtime.cpp')
        active = runtime[runtime.index('static bool WeaponMultiZoomActive()'):]
        active = active[:active.index('\n}')]
        for marker in ('RuntimeConfig.magic!=0x32434642u', 'RuntimeConfig.version!=RuntimeConfigVersion',
                       'RuntimeConfig.WeaponMultiZoomEnabled==0',
                       'mode_allowed(RuntimeConfig.aimMode)',
                       'key_allowed(RuntimeConfig.WeaponMultiZoomKey,RuntimeConfig.LensThermalToggleKey)'):
            self.assertIn(marker, active)
        primary = runtime[runtime.index('extern "C" bool __cdecl ReadGrenadePrimary'):]
        primary = primary[:primary.index('\n}')]
        self.assertLess(primary.index('WeaponMultiZoomBindingOwnsKey(binding)'),
                        primary.index('LensThermalBindingOwnsKey(binding)'))
        secondary = runtime[runtime.index('extern "C" bool __cdecl ReadGrenadeSecondary'):]
        secondary = secondary[:secondary.index('\n}')]
        self.assertLess(secondary.index('WeaponMultiZoomBindingOwnsKey(binding)'),
                        secondary.index('LensThermalBindingOwnsKey(binding)'))
        self.assertIn('field<u8>(binding,0x0c)==(u8)RuntimeConfig.WeaponMultiZoomKey', runtime)
        # Mode 0 right-click/left-click takeover stays behind physical input, bolt
        # auto events and the existing equipment/vault/reload/slide gates.
        event = runtime[runtime.index('extern "C" void __fastcall HoldEvent'):]
        event = event[:event.index('\nextern "C" void __fastcall HoldUpdate')]
        self.assertLess(event.index('ReloadReentryEvent(z,event)'), event.index('boltAutoEvent'))
        self.assertLess(event.index('RootReloadEvent(z,event)'), event.index('boltAutoEvent'))
        self.assertLess(event.index('boltAutoEvent'), event.index('WeaponMultiZoomExitAim(z)'))
        self.assertIn('!boltAutoEvent&&raw_aim&&RuntimeConfig.aimMode==0&&WeaponMultiZoomActive()', event)
        self.assertIn('!SlideBlocksZoom((u8*)z-0x10)', event)
        self.assertIn('WeaponMultiZoomHipEntry(z)', event)
        # Held aim entry restores the remembered main level directly; held aim
        # stepping leaves the current level untouched after ADS.
        self.assertIn('u32 desired = aim_held ? (currentLevel?currentLevel:WeaponMultiZoomEntryLevel(z,w)) : 0;', runtime)
        update = runtime[runtime.index('extern "C" void __fastcall HoldUpdate'):]
        update = update[:update.index('\n}\n')]
        self.assertLess(update.index('engine<UpdateMethod>(0x606ad0)(z, a, b);'),
                        update.index('WeaponMultiZoomPostUpdate(z);'))
        self.assertIn('(eligible(z)||BoltKeepAutoZoom(z)||(RuntimeConfig.aimMode==0&&WeaponMultiZoomActive()))&&bolt_template(z)&&field<u8>(z,0x15)', update)
        self.assertIn('WeaponMultiZoomHipEntry(void* z);', runtime)
        self.assertIn('WeaponMultiZoomEntryLevel(void* z,void* weapon);', runtime)

    def test_runtime_header_guards_and_wheel_latch(self):
        header = text('work/native/action_core/WeaponMultiZoom.h')
        self.assertFalse(any(line.startswith('+') for line in header.splitlines()), 'no patch prefixes in header')
        policy = text('work/native/action_core/WeaponMultiZoomPolicy.h')
        self.assertIn('key_allowed(unsigned key, unsigned thermalToggleKey)', policy)
        for marker in (
            'if(field<void*>(localWeapon,0x18c)!=z)return;',
            'weapon_multi_zoom_pending.zoom==z&&weapon_multi_zoom_pending.weapon==weapon',
            'const bool blocked=SlideBlocksZoom((u8*)z-0x10)||VaultBlocksAim(z)||EquipmentAdsSwitchBlocks(z);',
            'if(!raw){latch=false;return false;}',
            'if(latch)return false;',
            'if(!WeaponMultiZoomKeyDown())return raw;',
            'latch=true;',
            'weapon_multi_zoom_pending.direction=direction;',
            'return false;',
            'static bool WeaponMultiZoomHipEntry(void* z)',
            'if(WeaponMultiZoomCurrentSide(weapon)||!WeaponMultiZoomMemorySync(actor,player))return false;',
            'if(!WeaponMultiZoomActive())return false;',
            'if(WeaponMultiZoomCurrentSide(weapon))return false;',
            'weapon_multi_zoom_actor=actor;',
            'WeaponMultiZoomMemorySync(0,0)',
            'static u32 WeaponMultiZoomEntryLevel(void* z,void* weapon)',
        ):
            self.assertIn(marker, header)
        # A consumed wheel pulse remains swallowed until the native test clears,
        # so releasing V mid-pulse cannot fall through to the weapon switch.
        hud = header[header.index('extern "C" bool __fastcall WeaponMultiZoomHudAction'):]
        self.assertLess(hud.index('if(latch)return false;'), hud.index('if(!WeaponMultiZoomKeyDown())return raw;'))
        self.assertIn('const bool raw=engine<Test>(0x4dc880)(packet,action);', hud)

    def test_hud_patch_sites_and_exports(self):
        stock = gzip.decompress((ROOT / 'work/inputs/stock-bf2-150.gz').read_bytes())
        assemble = text('work/native/assemble.py')
        for site in SITES:
            offset = {0x753088: 0x352488, 0x753095: 0x352495, 0x75317b: 0x35257b,
                      0x753190: 0x352590, 0x753658: 0x352a58, 0x7536a7: 0x352aa7}[site]
            self.assertEqual(stock[offset:offset + 5],
                             b'\xe8' + struct.pack('<i', 0x4dc880 - site - 5))
        self.assertIn('(0x753088,0x753095,0x75317b,0x753190,0x753658,0x7536a7)', assemble)
        self.assertIn("Group='weapon-multi-zoom'", assemble)
        self.assertIn("WeaponMultiZoomHudAction", assemble)
        self.assertIn('WeaponMultiZoomHudAction=@WeaponMultiZoomHudAction@12', text('work/native/payload.def'))
        # The six sites are the only new conditional patches for this feature.
        group = assemble[assemble.index('# N-03a: the six HUD action tests'):]
        self.assertEqual(len(re.findall(r"dict\(Group='weapon-multi-zoom'", group)), 1)

    def test_ui_gates_key_selector_and_localization(self):
        rows = text('work/bf2-native/FeatureUiRows.cs')
        self.assertIn('new FeatureUiRow("weapon-multi-zoom","多级变焦（默认 V + 滚轮）",new[]{"关闭","开启"},new[]{"weapon-multi-zoom","weapon-multi-zoom"},v=>v.WeaponMultiZoomEnabled?1:0),', rows)
        module = text('work/bf2-native/WeaponActionModule.cs')
        self.assertIn('new WeaponActionCapability("weapon-multi-zoom","多级变焦（默认 V + 滚轮）"', module)
        self.assertIn('return key!="weapon-multi-zoom"||settings.AimMode!=2;', module)
        self.assertIn('if(Enabled(settings,"weapon-multi-zoom")){', module)
        self.assertIn('混合瞄准启用时，多级变焦不可用。', module)
        self.assertIn('变焦按键与热成像开关按键相同，多级变焦不可用。', module)
        main = text('work/bf2-native/MainForm.cs')
        self.assertIn('case "weapon-multi-zoom":settingsDraft.WeaponMultiZoomEnabled=choice==1;break;', main)
        self.assertIn('case "weapon-multi-zoom":return settingsDraft.WeaponMultiZoomKey!=disk.WeaponMultiZoomKey;', main)
        self.assertNotIn('WeaponActionModule.Available(settingsDraft,"weapon-multi-zoom")', main)
        dialog = text('work/bf2-native/WeaponActionsDialog.cs')
        for marker in ('Name="weaponMultiZoomKey"', 'Name="weaponMultiZoomKeyWarning"',
                       'WeaponActionModule.Available(draft,capability.Key)',
                       'zoomKey.Enabled=WeaponActionModule.Available(draft,capability.Key);',
                       'MultiZoomHybridWarning', 'MultiZoomKeyConflictWarning',
                       'value.WeaponMultiZoomKey=SelectedZoomKey();',
                       'zoomKey.SelectedIndex=ZoomKeyIndex(draft.WeaponMultiZoomKey);'):
            self.assertIn(marker, dialog)
        review = text('work/bf2-native/MainForm.WorkspaceReview.cs')
        self.assertIn('if(key=="weapon-multi-zoom.key")return WeaponActionsDialog.ZoomKeyLabel(number);', review)
        english = text('work/bf2-native/Host/Localization/EnglishText.cs')
        for marker in ('"多级变焦（默认 V + 滚轮）"', '"Zoom modifier key"',
                       '"Multi-level zoom (default V + wheel)"',
                       'Aim is currently set to Hybrid aim: multi-level zoom is unavailable.',
                       'This key is the same as the thermal toggle key: multi-level zoom is unavailable.'):
            self.assertIn(marker, english)
        fixture = text('tests-495/Verify495Layout.cs')
        for marker in ('hybrid aim disables multi-level zoom but retains the stored selection',
                       'toggle aim enables the multi-level zoom controls',
                       'dialog copies the chosen zoom key',
                       'a zoom key equal to the thermal toggle key fails open with a visible warning',
                       'dialog defaults restore the default V zoom key',
                       'hybrid summary explains that multi-level zoom is unavailable'):
            self.assertIn(marker, fixture)
        # Every catalog/help string used by the feature has an English entry.
        for source, label in (
            (next(row for row in self.catalog['Modules'] if row['Id'] == 'weapon-multi-zoom')['Description'], 'description'),
            (next(row for row in self.catalog['Modules'] if row['Id'] == 'weapon-multi-zoom')['Validation'], 'validation'),
            (re.search(r'new WeaponActionCapability\("weapon-multi-zoom","[^"]+","([^"]+)"\)', module).group(1), 'hint'),
            ('当前“瞄准”为混合瞄准：多级变焦不可用。请先在主界面将“瞄准”改为“单击切换（原版）”或“按住瞄准”。', 'hybrid warning'),
            ('此按键与热成像开关按键相同：多级变焦不可用。请更换变焦按键，或先修改热成像开关按键。', 'key conflict'),
            ('可选按键：A–Z、0–9、F1–F12；默认 V。修改在应用并重新启动游戏后生效。避免选择移动、开火、瞄准等常用键。', 'key note'),
        ):
            escaped = source.replace('\\', '\\\\').replace('"', '\\"').replace('\r', '\\r').replace('\n', '\\n')
            self.assertIn('"' + escaped + '"', english, label)


@unittest.skipUnless(os.name == 'nt', 'Windows x86 target fixture')
class WeaponMultiZoomPolicyFixture(unittest.TestCase):
    def test_pure_level_policy(self):
        tools = ROOT / 'build-tools'
        sys.path.insert(0, str(tools))
        try:
            build = runpy.run_path(str(tools / 'build.py'))
            build['find_tools']()
        finally:
            sys.path.pop(0)
        fixture = Path(__file__).with_name('weapon_multi_zoom_policy_fixture.cpp')
        with tempfile.TemporaryDirectory(prefix='weapon-multi-zoom-', dir=ROOT / 'temp') as tmp:
            scratch = Path(tmp)
            dll = scratch / 'fixture.dll'
            compile_result = subprocess.run(
                ['cl.exe', '/nologo', '/LD', '/O2', '/EHsc', '/utf-8', '/MT', '/std:c++14',
                 '/I' + str(NATIVE / 'action_core'), '/Fe' + str(dll), str(fixture),
                 '/link', '/machine:x86', '/NOIMPLIB', '/EXPORT:Run=_Run@16'],
                cwd=scratch, capture_output=True, text=True, errors='replace', timeout=60)
            self.assertEqual(compile_result.returncode, 0, compile_result.stdout + compile_result.stderr)
            runner = Path(os.environ['WINDIR']) / 'SysWOW64/rundll32.exe'
            result = subprocess.run([str(runner), f'{dll},Run'], cwd=scratch, timeout=30)
            count, failure = (scratch / 'weapon-multi-zoom-fixture.txt').read_text(encoding='ascii').splitlines()
            self.assertEqual(failure, '')
            self.assertEqual(result.returncode, 0)
            self.assertGreater(int(count), 40)
            print(f'Weapon multi-zoom policy: {count} checks in an x86 fixture.')


if __name__ == '__main__':
    unittest.main(verbosity=2)
