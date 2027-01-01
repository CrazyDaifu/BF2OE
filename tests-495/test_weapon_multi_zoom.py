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
        wheel = self.fields['weapon-multi-zoom.wheel-threshold']
        discard = self.fields['weapon-multi-zoom.wheel-discard-excess']
        wait = self.fields['weapon-multi-zoom.wheel-step-wait-ms']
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
        self.assertEqual(wheel['featureId'], 'weapon-multi-zoom')
        self.assertEqual(wheel['currentProperty'], 'WeaponMultiZoomWheelThreshold')
        self.assertEqual((wheel['type'], wheel['default'], wheel['minimum'], wheel['maximum'], wheel['step']),
                         ('int', 2, 1, 5, 1))
        self.assertEqual(wheel['unit'], 'wheel-notch')
        self.assertEqual(wheel['nativeEncoding'], {
            'configVersion': 149, 'offset': 824, 'bytes': 4,
            'member': 'WeaponMultiZoomWheelThreshold', 'kind': 'u32-le',
            'sourceInitializer': 2, 'transform': 'identity', 'group': 'weapon-multi-zoom'})
        self.assertEqual(discard['featureId'], 'weapon-multi-zoom')
        self.assertEqual(discard['currentProperty'], 'WeaponMultiZoomWheelDiscardExcess')
        self.assertEqual((discard['type'], discard['default'], discard['minimum'], discard['maximum'], discard['step']),
                         ('bool', True, 0, 1, 1))
        self.assertEqual((discard['unit'], discard['allowZero'], discard['disabledRetention'], discard['persist'],
                          discard['canonicalRole']), ('boolean', True, True, True, 'stored'))
        self.assertEqual(discard['nativeEncoding'], {
            'configVersion': 150, 'offset': 828, 'bytes': 4,
            'member': 'WeaponMultiZoomWheelDiscardExcess', 'kind': 'bool-u32-le',
            'sourceInitializer': 1, 'transform': 'identity', 'group': 'weapon-multi-zoom'})
        self.assertEqual((discard['legacyRead']['minimumSourceCv'], discard['legacyRead']['candidateSourceCvs']), (150, [150]))
        self.assertEqual(discard['migrationRule']['currentLegacyClassification'], 'new-key')
        self.assertEqual(discard['migrationRule']['missingDefault'], True)
        self.assertEqual(wait['featureId'], 'weapon-multi-zoom')
        self.assertEqual(wait['currentProperty'], 'WeaponMultiZoomWheelStepWaitMs')
        self.assertEqual((wait['type'], wait['default'], wait['minimum'], wait['maximum'], wait['step']),
                         ('int', 300, 0, 5000, 10))
        self.assertEqual((wait['unit'], wait['allowZero'], wait['disabledRetention'], wait['persist'],
                          wait['canonicalRole']), ('millisecond', True, True, True, 'stored'))
        self.assertEqual(wait['nativeEncoding'], {
            'configVersion': 150, 'offset': 832, 'bytes': 4,
            'member': 'WeaponMultiZoomWheelStepWaitMs', 'kind': 'u32-le',
            'sourceInitializer': 300, 'transform': 'identity', 'group': 'weapon-multi-zoom'})
        self.assertEqual((wait['legacyRead']['minimumSourceCv'], wait['legacyRead']['candidateSourceCvs']), (150, [150]))
        self.assertEqual(wait['migrationRule']['currentLegacyClassification'], 'new-key')
        self.assertEqual(wait['migrationRule']['missingDefault'], 300)
        self.assertEqual(self.registry['runtimeAbi'],
                         {'configVersion': 150, 'configBytes': 836, 'configWords': 209})
        self.assertEqual(self.registry['counts']['allRows'], 225)
        self.assertEqual(self.registry['counts']['persistedCanonicalKeys'], 221)
        self.assertEqual(self.registry['counts']['nativeConfigFields'], 209)
        self.assertEqual(self.registry['featurePredicates']['weapon-multi-zoom'],
                         {'key': 'weapon-multi-zoom.enabled', 'eq': True})
        dispatch = next(row for row in self.registry['sharedDispatchExpressions']
                        if row['group'] == 'weapon-multi-zoom')
        self.assertEqual(dispatch['sourceExpression'], 's.WeaponMultiZoomEnabled')
        self.assertEqual(dispatch['declaredFeatureOwners'], ['weapon-multi-zoom'])
        self.assertEqual(self.contracts['Groups']['weapon-multi-zoom']['Owners'], ['weapon-multi-zoom'])
        self.assertEqual((self.contracts['ConfigVersion'], self.contracts['ConfigBytes']), (150, 836))
        self.assertTrue(any(row['Name'] == 'WeaponMultiZoomWheelThreshold' and row['Offset'] == 824
                            and row['Bytes'] == 4 and row['Owners'] == ['weapon-multi-zoom']
                            for row in self.contracts['Fields']))
        for name, offset in (('WeaponMultiZoomWheelDiscardExcess', 828), ('WeaponMultiZoomWheelStepWaitMs', 832)):
            self.assertTrue(any(row['Name'] == name and row['Offset'] == offset and row['Bytes'] == 4
                                and row['Owners'] == ['weapon-multi-zoom'] for row in self.contracts['Fields']))
        self.assertEqual(self.contracts['Dependencies']['weapon-multi-zoom'], [])
        self.assertIn('weapon-multi-zoom', self.contracts['FeatureIds'])
        module = next(row for row in self.catalog['Modules'] if row['Id'] == 'weapon-multi-zoom')
        self.assertEqual(module['Name'], '多级变焦（默认 V + 滚轮）')
        self.assertIn('混合瞄准时不可用', module['Description'])
        self.assertIn('丢弃切档超出部分', module['Description'])
        self.assertIn('每次切档等待时间', module['Description'])
        self.assertIn('R188S4', module['Validation'])
        self.assertEqual(self.generated['ConfigVersion'], 150)
        self.assertEqual(self.generated['Offsets']['WeaponMultiZoomEnabled'], 816)
        self.assertEqual(self.generated['Offsets']['WeaponMultiZoomKey'], 820)
        self.assertEqual(self.generated['Offsets']['WeaponMultiZoomWheelThreshold'], 824)
        self.assertEqual(self.generated['Offsets']['WeaponMultiZoomWheelDiscardExcess'], 828)
        self.assertEqual(self.generated['Offsets']['WeaponMultiZoomWheelStepWaitMs'], 832)
        header = text('work/native/runtime_config.generated.hpp')
        self.assertIn('WeaponMultiZoomEnabled', header)
        self.assertIn('WeaponMultiZoomWheelThreshold', header)
        self.assertIn('WeaponMultiZoomWheelDiscardExcess', header)
        self.assertIn('WeaponMultiZoomWheelStepWaitMs', header)
        self.assertIn('static const u32 RuntimeConfigVersion=150;', header)
        self.assertEqual(self.project['BuildOutputSubdirectory'], 'BF2OE_R188S4')
        self.assertEqual(self.project['SettingsKeys'], 221)
        self.assertEqual(self.project['NativeConfigVersion'], 150)
        self.assertEqual(self.project['NativeConfigWords'], 209)
        self.assertEqual(self.project['NativeConfigBytes'], 836)
        self.assertEqual(self.project['SettingsSemanticsVersion'], 31)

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

    def test_runtime_header_guards_and_wheel_threshold(self):
        header = text('work/native/action_core/WeaponMultiZoom.h')
        self.assertFalse(any(line.startswith('+') for line in header.splitlines()), 'no patch prefixes in header')
        policy = text('work/native/action_core/WeaponMultiZoomPolicy.h')
        self.assertIn('key_allowed(unsigned key, unsigned thermalToggleKey)', policy)
        for marker in (
            'static constexpr unsigned WheelNotchUnits = 120;',
            'static constexpr unsigned WheelThresholdMinimum = 1;',
            'static constexpr unsigned WheelThresholdMaximum = 5;',
            'static constexpr unsigned DefaultWheelThreshold = 2;',
            'static constexpr unsigned WheelGestureWindowMs = 300;',
            'static constexpr unsigned WheelStepWaitMinimumMs = 0;',
            'static constexpr unsigned WheelStepWaitMaximumMs = 5000;',
            'static constexpr unsigned DefaultWheelStepWaitMs = 300;',
            'static constexpr unsigned WheelTravelCapNotches = 40;',
            'inline unsigned wheel_threshold(unsigned configured)',
            'inline unsigned wheel_step_wait_ms(unsigned configured)',
            'inline bool wheel_cooldown_active(unsigned now, unsigned lastStep, unsigned waitMs)',
            'inline int wheel_travel_accumulate(int travel, int delta, unsigned threshold, bool discardExcess)',
            'inline int wheel_step_consume(int travel, unsigned threshold, bool discardExcess)',
            'inline bool wheel_gesture_expired(unsigned now, unsigned last)',
            'inline bool wheel_ready(int travel, unsigned threshold, int direction)',
        ):
            self.assertIn(marker, policy)
        for marker in (
            'if(field<void*>(localWeapon,0x18c)!=z)return;',
            'weapon_multi_zoom_pending.zoom==z&&weapon_multi_zoom_pending.weapon==weapon',
            'const bool blocked=SlideBlocksZoom((u8*)z-0x10)||VaultBlocksAim(z)||EquipmentAdsSwitchBlocks(z);',
            'static int  weapon_multi_zoom_wheel_travel=0;',
            'static u32  weapon_multi_zoom_wheel_last_ms=0;',
            'static bool weapon_multi_zoom_wheel_swallow[2]={false,false};',
            'static bool weapon_multi_zoom_wheel_stepped=false;',
            'static u32  weapon_multi_zoom_wheel_step_ms=0;',
            'extern "C" void __fastcall WeaponMultiZoomWheelEvent(void* queue,void*,void* event)',
            'engine<Enqueue>(0x6ae4c0)(queue,event);',
            'if(type!=8u)return;',
            'if(!delta) {',
            'const u32 now=clock_ms();',
            'const bool discard=RuntimeConfig.WeaponMultiZoomWheelDiscardExcess!=0;',
            'const unsigned wait=bf2oe_weapon_zoom::wheel_step_wait_ms(RuntimeConfig.WeaponMultiZoomWheelStepWaitMs);',
            'if(discard) {',
            'bf2oe_weapon_zoom::wheel_cooldown_active(now,weapon_multi_zoom_wheel_step_ms,wait)',
            'weapon_multi_zoom_wheel_step_ms=now;',
            'weapon_multi_zoom_wheel_step_ms=0;',
            'weapon_multi_zoom_wheel_travel=bf2oe_weapon_zoom::wheel_travel_accumulate(',
            'weapon_multi_zoom_wheel_travel,delta,threshold,discard);',
            'if(!weapon_multi_zoom_wheel_travel&&!weapon_multi_zoom_wheel_stepped)return false;',
            'bf2oe_weapon_zoom::wheel_step_consume(',
            'weapon_multi_zoom_wheel_travel,threshold,discard);',
            'if(weapon_multi_zoom_wheel_stepped) {',
            'if(!WeaponMultiZoomKeyDown()) {',
            'if(raw)swallow=true; else swallow=false;',
            'return swallow?false:raw;',
            'bf2oe_weapon_zoom::wheel_gesture_expired(now,weapon_multi_zoom_wheel_last_ms)',
            'if(!zoom||!field<u32>(zoom,0xc)||WeaponMultiZoomCurrentSide(weapon)) {',
            'bf2oe_weapon_zoom::wheel_ready(weapon_multi_zoom_wheel_travel,threshold,direction)',
            'if(weapon_multi_zoom_pending.direction==0) {',
            'weapon_multi_zoom_wheel_stepped=true;',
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
        # A consumed wheel pulse remains swallowed until the native test clears;
        # the one-step-per-gesture guard is checked before any pending request.
        hud = header[header.index('extern "C" bool __fastcall WeaponMultiZoomHudAction'):]
        self.assertLess(header.index('engine<Enqueue>(0x6ae4c0)(queue,event);'),
                        header.index('if(type!=8u)return;'))
        # Expiry is checked before refreshing the gesture timestamp inside the
        # event wrapper (a pause must start a new gesture without HUD help).
        event = header[header.index('extern "C" void __fastcall WeaponMultiZoomWheelEvent'):]
        event = event[:event.index('// ABI-compatible replacement for the six native')]
        self.assertLess(event.index('if(discard) {'),
                        event.index('wheel_cooldown_active(now,weapon_multi_zoom_wheel_step_ms,wait)'))
        self.assertLess(event.index('wheel_cooldown_active(now,weapon_multi_zoom_wheel_step_ms,wait)'),
                        event.index('if(weapon_multi_zoom_wheel_stepped) {'))
        self.assertLess(event.index('wheel_gesture_expired(now,weapon_multi_zoom_wheel_last_ms)'),
                        event.index('weapon_multi_zoom_wheel_last_ms=now;'))
        self.assertLess(event.index('weapon_multi_zoom_wheel_last_ms=now;'),
                        event.index('wheel_travel_accumulate('))
        self.assertIn('weapon_multi_zoom_wheel_travel,delta,threshold,discard);', event)
        self.assertLess(hud.index('if(weapon_multi_zoom_wheel_stepped) {'),
                        hud.index('bf2oe_weapon_zoom::wheel_ready('))
        self.assertLess(hud.index('if(!WeaponMultiZoomKeyDown()) {'),
                        hud.index('if(raw)swallow=true; else swallow=false;'))
        pending = hud.index('if(weapon_multi_zoom_pending.direction==0) {')
        consume = hud.index('bf2oe_weapon_zoom::wheel_step_consume(')
        stepped = hud.index('weapon_multi_zoom_wheel_stepped=true;')
        stepped_at = hud.index('weapon_multi_zoom_wheel_step_ms=now;')
        self.assertLess(pending, consume)
        self.assertLess(consume, stepped)
        self.assertLess(stepped, stepped_at)
        self.assertIn('weapon_multi_zoom_wheel_travel,threshold,discard);', hud)
        self.assertNotIn('wheel_travel_accumulate', hud)
        self.assertIn('const bool raw=engine<Test>(0x4dc880)(packet,action);', hud)
        self.assertIn('return swallow?false:raw;', hud)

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
        # The six HUD sites plus the lead-owned 0x6d86c4 wheel enqueue site
        # share the weapon-multi-zoom conditional group.
        group = assemble[assemble.index('# N-03a: the six HUD action tests'):]
        self.assertGreaterEqual(len(re.findall(r"dict\(Group='weapon-multi-zoom'", group)), 1)

    def test_wheel_enqueue_site_and_export(self):
        assemble = text('work/native/assemble.py')
        payload = text('work/native/payload.def')
        if '0x6d86c4' not in assemble.lower() or 'WeaponMultiZoomWheelEvent' not in payload:
            self.skipTest('lead-owned 0x6d86c4 conditional patch/export not applied yet')
        stock = gzip.decompress((ROOT / 'work/inputs/stock-bf2-150.gz').read_bytes())
        self.assertEqual(stock[0x2d7ac4:0x2d7ac9], bytes.fromhex('e8f75dfdff'))
        rel = struct.unpack('<i', stock[0x2d7ac5:0x2d7ac9])[0]
        self.assertEqual(0x6d86c4 + 5 + rel, 0x6ae4c0)
        lower = assemble.lower()
        self.assertIn('0x6d86c4', lower)
        idx = lower.index('0x6d86c4')
        self.assertRegex(lower[idx:idx + 3000], r"group=['\"]weapon-multi-zoom['\"]")
        self.assertIn('WeaponMultiZoomWheelEvent', assemble)
        self.assertIn('WeaponMultiZoomWheelEvent=@WeaponMultiZoomWheelEvent@12', payload)

    def test_ui_gates_key_selector_and_localization(self):
        rows = text('work/bf2-native/FeatureUiRows.cs')
        self.assertIn('new FeatureUiRow("weapon-multi-zoom","多级变焦（默认 V + 滚轮）",new[]{"关闭","开启"},new[]{"weapon-multi-zoom","weapon-multi-zoom"},v=>v.WeaponMultiZoomEnabled?1:0),', rows)
        module = text('work/bf2-native/WeaponActionModule.cs')
        self.assertIn('new WeaponActionCapability("weapon-multi-zoom","多级变焦（默认 V + 滚轮）"', module)
        self.assertIn('MultiZoomWheelThresholdLabel', module)
        self.assertIn('MultiZoomWheelDiscardLabel', module)
        self.assertIn('MultiZoomWheelDiscardNote', module)
        self.assertIn('MultiZoomWheelWaitLabel', module)
        self.assertIn('MultiZoomWheelWaitNote', module)
        self.assertIn('s.WeaponMultiZoomWheelThreshold=d.WeaponMultiZoomWheelThreshold;', module)
        self.assertIn('s.WeaponMultiZoomWheelDiscardExcess=d.WeaponMultiZoomWheelDiscardExcess;', module)
        self.assertIn('s.WeaponMultiZoomWheelStepWaitMs=d.WeaponMultiZoomWheelStepWaitMs;', module)
        self.assertIn('return key!="weapon-multi-zoom"||settings.AimMode!=2;', module)
        self.assertIn('if(Enabled(settings,"weapon-multi-zoom")){', module)
        self.assertIn('混合瞄准启用时，多级变焦不可用。', module)
        self.assertIn('变焦按键与热成像开关按键相同，多级变焦不可用。', module)
        main = text('work/bf2-native/MainForm.cs')
        self.assertIn('case "weapon-multi-zoom":settingsDraft.WeaponMultiZoomEnabled=choice==1;break;', main)
        self.assertIn('case "weapon-multi-zoom":return settingsDraft.WeaponMultiZoomKey!=disk.WeaponMultiZoomKey||settingsDraft.WeaponMultiZoomWheelThreshold!=disk.WeaponMultiZoomWheelThreshold||settingsDraft.WeaponMultiZoomWheelDiscardExcess!=disk.WeaponMultiZoomWheelDiscardExcess||settingsDraft.WeaponMultiZoomWheelStepWaitMs!=disk.WeaponMultiZoomWheelStepWaitMs;', main)
        self.assertNotIn('WeaponActionModule.Available(settingsDraft,"weapon-multi-zoom")', main)
        dialog = text('work/bf2-native/WeaponActionsDialog.cs')
        for marker in ('Name="weaponMultiZoomKey"', 'Name="weaponMultiZoomKeyWarning"',
                       'WeaponActionModule.Available(draft,capability.Key)',
                       'zoomKey.Enabled=WeaponActionModule.Available(draft,capability.Key);',
                       'MultiZoomHybridWarning', 'MultiZoomKeyConflictWarning',
                       'value.WeaponMultiZoomKey=SelectedZoomKey();',
                       'zoomKey.SelectedIndex=ZoomKeyIndex(draft.WeaponMultiZoomKey);',
                       'Name="weaponMultiZoomWheelThreshold"',
                       'Name="weaponMultiZoomWheelDiscardExcess"',
                       'Name="weaponMultiZoomWheelStepWaitMs"',
                       'Minimum=0,Maximum=5,Increment=.05M,DecimalPlaces=2,Width=100',
                       'wheelThreshold.Enabled=available;',
                       'wheelDiscardExcess.Enabled=available;',
                       'wheelStepWait.Enabled=available&&wheelDiscardExcess.Checked;',
                       'UpdateWheelOptionsEnabled(WeaponActionModule.Available(draft,capability.Key));',
                       'wheelDiscardExcess.CheckedChanged+=(s,e)=>{wheelStepWait.Enabled=WeaponActionModule.Available(draft,"weapon-multi-zoom")&&wheelDiscardExcess.Checked;};',
                       'block.Controls.Add(wheelThresholdRow,0,5);',
                       'block.Controls.Add(wheelDiscardExcess,0,7);',
                       'block.Controls.Add(wheelWaitRow,0,9);',
                       'value.WeaponMultiZoomWheelThreshold=(int)wheelThreshold.Value;',
                       'value.WeaponMultiZoomWheelDiscardExcess=wheelDiscardExcess.Checked;',
                       'value.WeaponMultiZoomWheelStepWaitMs=(int)Math.Round(wheelStepWait.Value*1000m);',
                       'wheelThreshold.Value=WheelThresholdValue(draft.WeaponMultiZoomWheelThreshold);',
                       'wheelDiscardExcess.Checked=draft.WeaponMultiZoomWheelDiscardExcess;',
                       'wheelStepWait.Value=WheelStepWaitSeconds(draft.WeaponMultiZoomWheelStepWaitMs);',
                       'UpdateWheelOptionsEnabled(WeaponActionModule.Available(draft,"weapon-multi-zoom"));UpdateWeaponMultiZoomWarning();',
                       'static int WheelThresholdValue(int value){return value>=1&&value<=5?value:2;}',
                       'static decimal WheelStepWaitSeconds(int value){return value>=0&&value<=5000?(decimal)value/1000m:0.30m;}'):
            self.assertIn(marker, dialog)
        review = text('work/bf2-native/MainForm.WorkspaceReview.cs')
        self.assertIn('if(key=="weapon-multi-zoom.key")return WeaponActionsDialog.ZoomKeyLabel(number);', review)
        self.assertIn('if(key=="weapon-multi-zoom.wheel-threshold")return number.ToString(CultureInfo.CurrentCulture)+UiLanguage.Translate(" 格");', review)
        self.assertIn('if(key=="weapon-multi-zoom.wheel-step-wait-ms")return (number/1000m).ToString("0.00",CultureInfo.CurrentCulture)+UiLanguage.Translate(" 秒");', review)
        self.assertIn('if(field.Key=="weapon-multi-zoom.wheel-discard-excess")return (bool)value?UiLanguage.Translate("开启"):UiLanguage.Translate("关闭");', review)
        self.assertIn('if(field.Key=="weapon-multi-zoom.wheel-threshold")return UiLanguage.Translate(row.Name)+UiLanguage.Translate(" · 滚轮阈值");', review)
        self.assertIn('if(field.Key=="weapon-multi-zoom.wheel-discard-excess")return UiLanguage.Translate(row.Name)+UiLanguage.Translate(" · 丢弃切档超出部分");', review)
        self.assertIn('if(field.Key=="weapon-multi-zoom.wheel-step-wait-ms")return UiLanguage.Translate(row.Name)+UiLanguage.Translate(" · 切档等待");', review)
        english = text('work/bf2-native/Host/Localization/EnglishText.cs')
        for marker in ('"多级变焦（默认 V + 滚轮）"', '"Zoom modifier key"',
                       '"Multi-level zoom (default V + wheel)"',
                       '"滚轮切档阈值（格，默认 2）"', '"Wheel zoom-step threshold (notches, default 2)"',
                       '"切档后丢弃超出部分（默认开启）"', '"Discard excess travel after a step (on by default)"',
                       '"每次切档等待时间（秒，默认 0.30）"', '"Wait after each zoom step (seconds, default 0.30)"',
                       '" · 滚轮阈值"', '" · Wheel threshold"', '" 格"', '" notches"',
                       '" · 丢弃切档超出部分"', '" · Discard excess after a step"',
                       '" · 切档等待"', '" · Step wait"', '" 秒"', '" seconds"',
                       'Aim is currently set to Hybrid aim: multi-level zoom is unavailable.',
                       'This key is the same as the thermal toggle key: multi-level zoom is unavailable.'):
            self.assertIn(marker, english)
        fixture = text('tests-495/Verify495Layout.cs')
        for marker in ('hybrid aim disables multi-level zoom but retains the stored selection',
                       'toggle aim enables the multi-level zoom controls',
                       'dialog copies the chosen zoom key',
                       'a zoom key equal to the thermal toggle key fails open with a visible warning',
                       'dialog defaults restore the default V zoom key',
                       'hybrid summary explains that multi-level zoom is unavailable',
                       'wheel threshold is bounded to 1..5 with default 2',
                       'dialog copies the chosen wheel threshold',
                       'dialog defaults restore the default wheel threshold',
                       'hybrid aim disables the wheel threshold but retains the stored value',
                       'hybrid aim disables discard excess but retains the stored value',
                       'hybrid aim disables the step wait but retains the stored value',
                       'wheel discard excess defaults to on and is enabled with toggle aim',
                       'wheel step wait is bounded to 0.00..5.00 seconds with default 0.30',
                       'clearing discard excess disables the step wait and keeps its value',
                       're-checking discard excess re-enables the step wait',
                       'dialog copies discard on and 2.50 seconds as 2500 ms',
                       'dialog copies discard off while preserving the step wait value',
                       'editing the wheel options does not mutate the source settings',
                       'an out-of-range saved step wait falls back to the 0.30 second default',
                       'dialog defaults restore discard excess on',
                       'dialog defaults restore the 0.30 second step wait and enable it',
                       'review shows discard excess on as enabled',
                       'review shows discard excess off as disabled',
                       'review shows the step wait in seconds with two decimals',
                       'review titles the discard excess option',
                       'review titles the step wait option'):
            self.assertIn(marker, fixture)
        # Every catalog/help string used by the feature has an English entry.
        for source, label in (
            (next(row for row in self.catalog['Modules'] if row['Id'] == 'weapon-multi-zoom')['Description'], 'description'),
            (next(row for row in self.catalog['Modules'] if row['Id'] == 'weapon-multi-zoom')['Validation'], 'validation'),
            (re.search(r'new WeaponActionCapability\("weapon-multi-zoom","[^"]+","([^"]+)"\)', module).group(1), 'hint'),
            ('当前“瞄准”为混合瞄准：多级变焦不可用。请先在主界面将“瞄准”改为“单击切换（原版）”或“按住瞄准”。', 'hybrid warning'),
            ('此按键与热成像开关按键相同：多级变焦不可用。请更换变焦按键，或先修改热成像开关按键。', 'key conflict'),
            ('可选按键：A–Z、0–9、F1–F12；默认 V。修改在应用并重新启动游戏后生效。避免选择移动、开火、瞄准等常用键。', 'key note'),
            ('滚轮切档阈值（格，默认 2）', 'wheel threshold label'),
            ('每格按标准滚轮 120 增量计；累计滚动达到此距离才切换一档。默认 2 比旧的 1 格更稳；范围 1–5。只影响按住变焦键时的滚轮切档，不影响普通滚轮切枪。修改在应用并重新启动游戏后生效。', 'wheel threshold note'),
        ):
            escaped = source.replace('\\', '\\\\').replace('"', '\\"').replace('\r', '\\r').replace('\n', '\\n')
            self.assertIn('"' + escaped + '"', english, label)
        extra = [
            (' · 丢弃切档超出部分', 'discard title'),
            (' · 切档等待', 'wait title'),
            (' 秒', 'seconds'),
        ]
        for name, label in (('MultiZoomWheelDiscardLabel', 'discard label'),
                            ('MultiZoomWheelDiscardNote', 'discard note'),
                            ('MultiZoomWheelWaitLabel', 'wait label'),
                            ('MultiZoomWheelWaitNote', 'wait note')):
            value = re.search(r'internal const string ' + name + r'="([^"]+)";', module).group(1)
            extra.append((value, label))
        for source, label in extra:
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
