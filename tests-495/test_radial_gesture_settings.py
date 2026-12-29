"""Source/generation contracts for optional gestures; Windows fixtures remain separate."""
import json
import runpy
from pathlib import Path
import tempfile
import unittest
R=Path(__file__).resolve().parents[1];H=R/'work/bf2-native'
GESTURE_KEY='radial-gestures.enabled'
class GestureSettings(unittest.TestCase):
 def test_optional_gesture_slot_and_current_layout(self):
  registry=json.loads((H/'settings-registry.json').read_text())
  native=json.loads((H/'native-config-generated.json').read_text())
  fixed={x['key']:x['value'] for x in registry['fixedFeaturePolicy']['fields']}
  self.assertNotIn(GESTURE_KEY,fixed)
  field=next(x for x in registry['fields'] if x['stableKey']==GESTURE_KEY)
  self.assertIs(field['default'],True)
  slot=field['nativeEncoding']['offset']
  self.assertEqual(slot,344)
  self.assertEqual(native['Offsets'][field['currentProperty']],slot)
  self.assertEqual(native['Defaults'][slot//4],1)
 def test_gesture_timing_defaults(self):
  native=json.loads((H/'native-config-generated.json').read_text())
  def ms(field):
   return 10*native['Defaults'][native['Offsets']['RadialGesture'+field+'Percent']//4]
  enter,exit_ms=ms('Enter'),ms('Exit')
  self.assertEqual((enter,1400-enter-exit_ms,exit_ms),(200,900,300))
  self.assertIn('enter.Value=200;duration.Value=300;', (H/'GestureParameterDialog.cs').read_text())
  lock=json.loads((R/'build-tools/resource_pack_r24.json').read_text())
  self.assertEqual(lock['manifest']['gestureDurationMs'],1400)
  self.assertEqual(lock['manifest']['defaultGestureCount'],23)
 def test_per_command_layout_and_language(self):
  import re
  dialog=(H/'GestureCommandDialog.cs').read_text(encoding='utf-8-sig')
  english=(H/'Host/Localization/EnglishText.cs').read_text(encoding='utf-8-sig')
  native=(R/'work/native/action_core/GestureResourceBindings.h').read_text()
  names=re.findall(r'"([^"]+)"',dialog.split('string[] Names=',1)[1].split(';',1)[0])
  slots=re.findall(r'"([^"]+)"',native.split('GestureCommandNames[11]=',1)[1].split(';',1)[0])
  expected=['PLAYER_TACTICS_followme','roger_that','PLAYER_CONFIRM_thankyou','spotted','PLAYER_TACTICS_gogogo',
            'negative','backup','req_pickup','medic','PLAYER_CONFIRM_sorry','need_ammo']
  self.assertEqual(slots,expected)
  self.assertEqual(names,['跟着我','收到','感谢','发现敌人','前进','否定','请求支援','请求搭载','医疗兵','抱歉','请求弹药'])
  for label in names+['保存独立设置','行走随动强度（%）','根据当前持枪位置向左避让','指令与武器设置…','添加武器']:
   self.assertIn('{ "'+label+'", "',english)
  self.assertIn('SizeBytes=136',dialog)
  self.assertIn('0x31505347',dialog)
 def test_real_generator_preserves_explicit_off(self):
  with tempfile.TemporaryDirectory(prefix='radial-settings-',dir=R/'temp') as tmp:
   source=Path(tmp)
   for name in ('settings-registry.json','feature-contracts.json'):
    (source/name).write_bytes((H/name).read_bytes())
   generate=runpy.run_path(str(H/'generate_settings.py'))['generate']
   generate.__globals__['SRC']=source
   output=source/'out'
   generate(output,host_only=True)
   settings=(output/'SettingsRegistry.g.cs').read_text(encoding='utf-8-sig')
   d=(output/'CurrentDispatch.g.cs').read_text(encoding='utf-8-sig')
  self.assertIn('case "radial-gestures":return s.RadialGesturesEnabled==true;',settings)
  normalize=settings.split('internal static void NormalizeFixedFeatures(Settings s) {',1)[1].split('}',1)[0]
  self.assertNotIn('s.RadialGesturesEnabled=',normalize)
  self.assertIn('words[86]=(s.RadialGesturesEnabled?1u:0u);',settings)
  self.assertIn('case "radial-gestures":return s.RadialGesturesEnabled;',d)
  self.assertIn('case "presentation-shared":return s.AdsReloadEnabled||s.RadialGesturesEnabled;',d)
 def test_optional_ui_retains_parameter_controls(self):
  main=(H/'MainForm.cs').read_text();rows=(H/'FeatureUiRows.cs').read_text()
  workspace=(H/'MainForm.WorkspaceCatalog.cs').read_text()
  self.assertIn('"radial-gestures","命令轮盘手势",new string[]{"关闭","开启"}',rows)
  self.assertIn('if(SettingsRegistry.IsFixedFeature(uiRows[index].Key))return new DataGridViewTextBoxCell();',workspace)
  self.assertIn('draft.ReadOnly=fixedChoice||!Ready||lensUnavailable;',workspace)
  self.assertIn('bool gesture=rowKey=="radial-gestures";',main)
  self.assertIn('gestureParameters.Enabled=Ready&&gesture;',main)
  self.assertIn('SettingsRegistry.IsFixedFeature(uiRows[row].Key))return;',main)
  button=main.split('gestureParameters.Click+=',1)[1].splitlines()[0]
  opens,accepts=button.split('if(UiLanguage.ShowDialog(dialog,this)==DialogResult.OK)',1)
  self.assertIn('new GestureParameterDialog(',opens)
  for field in ('EnterPercent','ExitPercent','OffsetXMm','OffsetYMm','OffsetZMm'):
   self.assertIn('settingsDraft.RadialGesture'+field,opens)
   self.assertIn('settingsDraft.RadialGesture'+field+'=dialog.',accepts)
  self.assertIn('var reset=new Button{Text="恢复默认值"',(H/'GestureParameterDialog.cs').read_text())
 def test_required_root_boundaries_have_explicit_pe_checks(self):
  source=(R/'tests-unified/Verify494.cs').read_text();native=(R/'work/native/assemble.py').read_text()
  self.assertIn('new[]{"reload-visual"}',source)
  self.assertIn('new[]{0x7f5370,0x7f4e10},new[]{0x61deb8,0x7f5360}',source)
  for text in ('targetOffset>=(int)Prop(catalog,"BaselineLength")','edits.Length==1','"OldBytes"','"NewBytes"','requiredSiteGroups.All(g=>observed.Contains(g))'):self.assertIn(text,source)
  self.assertIn("(0x7f5370,'LocalRootBoundaryHook',0x7f4e10),(0x61deb8,'RootHierarchyHook',0x7f5360)",native)
 def test_kit_destructor_group_remains_independent(self):
  r=json.loads((H/'settings-registry.json').read_text());row=next(x for x in r['sharedDispatchExpressions'] if x['group']=='kit-destruct-shared')
  self.assertNotIn('RadialGesturesEnabled',row['currentCv90Expression'])
if __name__=='__main__':unittest.main(verbosity=2)
