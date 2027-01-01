"""Portable source contract for canonical weapon rows and task catalog (not WinForms execution)."""
from pathlib import Path
import json
import re
import unittest

ROOT=Path(__file__).resolve().parents[1]
HOST=ROOT/'work/bf2-native'
NEW={'force-recoil-return':'ForceRecoilReturnEnabled','sprint-fire':'SprintFireEnabled',
     'jump-fire':'JumpFireEnabled','persistent-weapon-crosshair':'PersistentWeaponCrosshairEnabled'}
APPENDED={'weapon-multi-zoom':'WeaponMultiZoomEnabled'}

def validate_rows(rows,main,module):
    keys=re.findall(r'new FeatureUiRow\(("[^"]+"|WeaponActionModule.Key),',rows)
    keys=[k.strip('"') if k.startswith('"') else 'weapon-actions' for k in keys]
    capabilities=re.findall(r'new WeaponActionCapability\("([^"]+)"',module)
    if len(keys)!=len(set(keys)):raise ValueError('duplicate canonical row')
    if not (set(capabilities)|set(NEW))<=set(keys):raise ValueError('missing canonical capability row')
    for index,key in {15:'weapon-actions',26:'bot-affinity',27:'real-equipment-drop',30:'crawl',31:'radial-gestures',32:'custom-kit',43:'dynamic-crosshair'}.items():
        if keys[index]!=key:raise ValueError('legacy row index shifted')
    if keys[44:48]!=list(NEW):raise ValueError('newer canonical rows must be append-only')
    for key,prop in {**NEW,**APPENDED}.items():
        line=next(line for line in rows.splitlines() if 'new FeatureUiRow("'+key+'",' in line)
        if 'new[]{"'+key+'","'+key+'"},v=>v.'+prop+'?1:0)' not in line:raise ValueError('wrong row read or module owner')
        if 'case "'+key+'":settingsDraft.'+prop+'=choice==1;' not in main:raise ValueError('missing typed draft setter')
    return keys

def validate_workspace_projection(keys, main, catalog, module, quick=None):
    if quick is None:
        quick = (HOST/'QuickEquipmentDialog.cs').read_text(encoding='utf-8-sig')
    review = (HOST/'MainForm.WorkspaceReview.cs').read_text(encoding='utf-8-sig')
    sections = catalog.split('WorkspaceFeatureKeys={', 1)[1].split('};', 1)[0]
    aggregates = {
        'WeaponActionModule.Key': 'weapon-actions',
        'QuickEquipmentDialog.Key': 'quick-equipment',
        'WorkspaceLensRegionKey': 'lens-region-recognition',
        'WorkspaceLensMagnificationKey': 'lens-magnification-prototype',
        'WorkspaceLensPostProcessKey': 'lens-thermal-appearance',
    }
    groups = [
        [aggregates.get(token, token.strip('"')) for token in map(str.strip, group.split(',')) if token]
        for group in re.findall(r'new\[\]\{([^}]*)\}', sections)
    ]
    visible = [key for group in groups for key in group]
    quick_members = {'quick-grenade','quick-fast','quick-melee','melee-fast'}
    aliases = {'bot-affinity','missing-texture-fallback'}
    capabilities = set(re.findall(r'new WeaponActionCapability\("([^"]+)"', module))
    hud_controls = {'dynamic-crosshair','persistent-weapon-crosshair'}
    nested = capabilities - hud_controls
    expected = set(keys) - aliases - nested - quick_members
    expected.update(('quick-equipment','lens-region-recognition','lens-thermal-appearance'))
    if len(visible) != len(set(visible)) or set(visible) != expected:
        raise ValueError('workspace task catalog does not cover each visible canonical row exactly once')
    required = (
        {'weapon-actions','ads-fov-timing','ads-speed','direct-switch','two-weapon','quick-equipment'},
        {'first-person-transition','ads-mouse','crawl'},
        {'handheld-ammo-counting'},
        {'lens-region-recognition','lens-magnification-prototype','lens-thermal-appearance'},
    )
    if any(not keys <= set(group) for keys, group in zip(required, groups)):
        raise ValueError('workspace task catalog assigns a feature to the wrong task')
    quick_filter = re.search(r'bool IsQuickAction\(string key\)\s*\{([^}]*)\}', quick)
    if (quick_filter is None or set(re.findall(r'key=="([^"]+)"', quick_filter[1])) != quick_members
            or 'if(QuickEquipmentDialog.IsQuickAction(key))return QuickEquipmentDialog.Key;' not in catalog):
        raise ValueError('quick equipment projection must cover both actions and rhythms')
    for marker in (
        'if(visible==QuickEquipmentDialog.Key)ShowQuickEquipmentParameters(row.Feature);',
        'else if(IsWorkspaceLensFeature(visible))ShowLensEffectsParameters(visible);',
        'if(field.Key=="handheld-ammo.counting-mode")return "handheld-ammo-counting";',
        'if(Settings.IsLensRegionParameter(field))return WorkspaceLensRegionKey;',
        'if(Settings.IsLensThermalParameter(field)||Settings.IsLensEnemyHighlightParameter(field))return WorkspaceLensPostProcessKey;',
    ):
        if marker not in review:
            raise ValueError('workspace aggregate review does not locate the matching group')
    for marker in (
        'BuildWorkspaceShell(BuildWorkspaceCatalog(detailsArea,parameterPanel),help);',
        'settingsDraft=(retainedDraft??(Ready?inspection.Config:new Settings())).Clone();',
        'int Choice(int row){return uiRows[row].Read(settingsDraft);}',
        'return settingsDraft.Clone();',
        'WeaponActionModule.SetAll(settingsDraft,choice==2)',
        'settingsDraft.WeaponMultiZoomKey!=disk.WeaponMultiZoomKey||settingsDraft.WeaponMultiZoomWheelThreshold!=disk.WeaponMultiZoomWheelThreshold||settingsDraft.WeaponMultiZoomWheelDiscardExcess!=disk.WeaponMultiZoomWheelDiscardExcess||settingsDraft.WeaponMultiZoomWheelStepWaitMs!=disk.WeaponMultiZoomWheelStepWaitMs;',
    ):
        if marker not in main:
            raise ValueError('missing workspace connection to canonical settings: '+marker)
    for marker in ('SetDraftChoice(index,FeatureUiRows.SelectionChoice(index,row.Cells[2].Value));',
                   'if(SettingsRegistry.IsFixedFeature(uiRows[index].Key)||row.Cells[2].Value==null)return;',
                   'WeaponActionModule.Contains(key)&&!WorkspaceFeatureKeys.Any(group=>group.Contains(key))',
                   '?WeaponActionModule.Key:key;'):
        if marker not in catalog:
            raise ValueError('missing canonical writeback or fixed-choice protection: '+marker)


class WeaponMainformDraft(unittest.TestCase):
    def setUp(self):
        self.rows=(HOST/'FeatureUiRows.cs').read_text(encoding='utf-8-sig')
        self.main=(HOST/'MainForm.cs').read_text(encoding='utf-8-sig')
        self.module=(HOST/'WeaponActionModule.cs').read_text(encoding='utf-8-sig')
        self.catalog=(HOST/'MainForm.WorkspaceCatalog.cs').read_text(encoding='utf-8-sig')
        self.quick=(HOST/'QuickEquipmentDialog.cs').read_text(encoding='utf-8-sig')
    def validate_workspace(self, keys, catalog=None, quick=None):
        validate_workspace_projection(keys,self.main,catalog or self.catalog,self.module,quick)
    def test_complete_append_only_read_write_mapping(self):
        keys=validate_rows(self.rows,self.main,self.module)
        self.assertEqual(keys[49:],["smoke","generic-holster","infantry-vault","infantry-swim","handheld-ammo-counting",
                                    "infinite-sprint-stamina","coop-bot-cap","weapon-multi-zoom"])
    def test_catalog_module_coverage(self):
        modules=set()
        for line in self.rows.splitlines():
            if not line.startswith('new FeatureUiRow('):continue
            arrays=re.findall(r'new(?: string\[\]|\[\])\{([^}]+)\}',line)
            self.assertEqual(len(arrays),2)
            modules.update(re.findall(r'"([^"]+)"',arrays[1]))
        catalog=json.loads((HOST/'current-catalog-definition.json').read_text(encoding='utf-8'))
        self.assertEqual(modules,{m['Id'] for m in catalog['Modules']} | {'audio-enhancement','smoke'})
    def test_every_mainform_aggregate_consumer_uses_canonical_rows(self):
        for marker in [
            'settingsDraft=value.Clone();',
            'WeaponActionModule.Keys.Any(k=>Pending(FeatureUiRows.Index(k)))',
            'if(rowKey=="quick-fast"||rowKey=="melee-fast"||IsWeaponActionMember(r))continue;',
            'if(UiLanguage.ShowDialog(dialog,this)!=DialogResult.OK)return;\n                dialog.CopyTo(value);\n                ApplyWeaponActions(value);',
        ]:
            self.assertIn(marker,self.main)
        keys=validate_rows(self.rows,self.main,self.module)
        self.validate_workspace(keys)
        with self.assertRaisesRegex(ValueError,'cover each visible'):
            self.validate_workspace(keys,catalog=self.catalog.replace('"dynamic-crosshair",','',1))
        with self.assertRaisesRegex(ValueError,'cover each visible'):
            self.validate_workspace(keys,catalog=self.catalog.replace('"aim",WeaponActionModule.Key','"aim","ads-reload",WeaponActionModule.Key',1))
    def test_regression_missing_aggregate_mapping_is_rejected(self):
        keys=validate_rows(self.rows,self.main,self.module)
        with self.assertRaisesRegex(ValueError,'quick equipment projection'):
            self.validate_workspace(keys,quick=self.quick.replace('||key=="melee-fast"','',1))
    def test_regression_missing_row_is_rejected(self):
        for key in NEW:
            broken='\n'.join(line for line in self.rows.splitlines() if 'new FeatureUiRow("'+key+'",' not in line)
            with self.assertRaisesRegex(ValueError,'missing canonical'):validate_rows(broken,self.main,self.module)
    def test_regression_missing_typed_choice_setter_is_rejected(self):
        for key,prop in NEW.items():
            broken=self.main.replace('case "'+key+'":settingsDraft.'+prop+'=choice==1;','')
            with self.assertRaisesRegex(ValueError,'typed draft setter'):validate_rows(self.rows,broken,self.module)
    def test_regression_historical_index_shift_is_rejected(self):
        broken=self.rows.replace('new FeatureUiRow("bot-affinity",','new FeatureUiRow("shifted-bot",')
        with self.assertRaisesRegex(ValueError,'index shifted'):validate_rows(broken,self.main,self.module)

if __name__=='__main__':unittest.main(verbosity=2)
