"""Source-only UI gates; not a substitute for Windows WinForms/DPI tests."""
from pathlib import Path
import json
import unittest
ROOT = Path(__file__).resolve().parents[1]
S = (ROOT / 'work/bf2-native/MainForm.cs').read_text(encoding='utf-8-sig')
CATALOG = (ROOT / 'work/bf2-native/MainForm.WorkspaceCatalog.cs').read_text(encoding='utf-8-sig')
SHELL = (ROOT / 'work/bf2-native/MainForm.WorkspaceShell.cs').read_text(encoding='utf-8-sig')
REVIEW = (ROOT / 'work/bf2-native/MainForm.WorkspaceReview.cs').read_text(encoding='utf-8-sig')
MODULE = (ROOT / 'work/bf2-native/WeaponActionModule.cs').read_text(encoding='utf-8-sig')
DIALOG = (ROOT / 'work/bf2-native/WeaponActionsDialog.cs').read_text(encoding='utf-8-sig')
class Ui495Source(unittest.TestCase):
    def test_single_draft_source(self):
        self.assertIn("SetDraftChoice(index,FeatureUiRows.SelectionChoice(index,row.Cells[2].Value));", CATALOG)
        self.assertIn("object value=fixedChoice?", CATALOG)
        self.assertIn("FeatureUiRows.SelectionValue(index,Choice(index))", CATALOG)
        self.assertIn("int Choice(int row){return uiRows[row].Read(settingsDraft);}", S)
        self.assertIn("int Row {get{return Math.Max(-1,WorkspaceSelectedCatalogRow);}}", S)
        self.assertEqual((S+CATALOG+SHELL+REVIEW).count("new DataGridView{"),1)
        self.assertIn("BuildWorkspaceShell(BuildWorkspaceCatalog(detailsArea,parameterPanel),help);", S)
    def test_prerequisite_readonly_and_python_optional(self):
        self.assertIn('AddWorkspaceInformationRow(FirstPrerequisiteRow-i,new DataGridViewTextBoxCell())', CATALOG)
        self.assertIn('AddWorkspaceInformationRow(WorkspacePythonRow,CreateWorkspacePythonChoiceCell())', CATALOG)
        self.assertNotIn('SetWorkspaceTaskTools(WorkspaceGroup.Resource,', SHELL)
        self.assertNotIn('pythonPrerequisitePanel', S+SHELL+CATALOG)
    def test_scaling_and_bounded_workspace_regions(self):
        self.assertIn('Size=new Size(1280,720);MinimumSize=new Size(900,560)', S)
        self.assertIn('AutoScaleMode=AutoScaleMode.Dpi', S)
        self.assertIn('frame.Controls.Add(header,1,0);', SHELL)
        self.assertIn('frame.Controls.Add(footer,1,2);', SHELL)
        self.assertIn('frame.Controls.Add(center,1,1);', SHELL)
    def test_normal_font_and_scroll_fallback(self):
        self.assertIn('new Font("Microsoft YaHei UI",10)', S)
        self.assertIn('Dock=DockStyle.Fill,AutoScroll=true', CATALOG)
        self.assertIn('combo.DropDownWidth=width', CATALOG)
    def test_current_labels(self):
        self.assertNotIn('4.9.4', S)
        guide=(ROOT/'work/bf2-native/TutorialForm.cs').read_text(encoding='utf-8-sig')
        self.assertIn('UnifiedResourceId+"-html"',guide)
        self.assertIn('UnifiedResourceId+"-codes"',guide)
        self.assertNotIn('DocxBytes',guide)
        self.assertNotIn('WriteDocument',guide)
    def test_fixed_features_use_registry_and_text_not_disabled_switch(self):
        self.assertIn("if(SettingsRegistry.IsFixedFeature(uiRows[index].Key)||row.Cells[2].Value==null)return;", CATALOG)
        self.assertIn("if(SettingsRegistry.IsFixedFeature(uiRows[index].Key))return new DataGridViewTextBoxCell();", CATALOG)
        self.assertIn("draft.ReadOnly=fixedChoice||!Ready||lensUnavailable;", CATALOG)
        self.assertIn("SettingsRegistry.NormalizeFixedFeatures(settingsDraft);", S)
        self.assertIn("if(SettingsRegistry.IsFixedFeature(capability.Key))block.Controls.Add(new Label", DIALOG)
        self.assertIn("foreach(string key in checks.Keys)", DIALOG)
        self.assertIn("block.Controls.Add(sideRow", DIALOG)
    def test_aggregate_only_optional_features(self):
        module=(ROOT/'work/bf2-native/WeaponActionModule.cs').read_text(encoding='utf-8-sig')
        self.assertIn('Keys.Where(k=>!SettingsRegistry.IsFixedFeature(k))', module)
        self.assertIn('s.Set(key,SettingsRegistry.IsFixedFeature(key)||enabled)', module)
        rows=(ROOT/'work/bf2-native/FeatureUiRows.cs').read_text(encoding='utf-8-sig')
        self.assertIn('new[]{"可选动作全关","自定义组合","可选动作全开"}', rows)
    def test_fixed_features_use_registered_settings(self):
        registry=json.loads((ROOT/'work/bf2-native/settings-registry.json').read_text(encoding='utf-8-sig'))
        fields={field['stableKey']:field for field in registry['fields']}
        for fixed in registry['fixedFeaturePolicy']['fields']:
            key=fixed['key']
            feature=fields[key]['featureId']
            self.assertEqual(key, 'mouse-fix.mode' if feature=='mouse-fix' else feature+'.enabled')

    def test_canonical_review_uses_registered_fields(self):
        self.assertIn("foreach(var field in SettingsRegistry.Fields)", REVIEW)
        self.assertIn("workspaceChanges.Add(new WorkspaceReviewItem", REVIEW)
        self.assertIn("WeaponActionModule.Summary(inspection.Config)", CATALOG)
        self.assertIn("WeaponActionModule.Summary(DraftSettings())", S)
        self.assertNotIn("FixedFeatureStatus", MODULE+S+DIALOG)

    def test_dialog_clones_the_draft_and_uses_current_fixed_features(self):
        self.assertIn("public WeaponActionsDialog(Settings value){\n  draft=value.Clone();", DIALOG)
        self.assertIn("new WeaponActionsDialog(value)", S)
        self.assertNotIn("SettingsReadReport", DIALOG)
        self.assertNotIn("NormalizeFixedFeatures(value)", DIALOG)
    def test_hud_and_audio_use_their_host_readiness_checks(self):
        self.assertIn('return HudWidescreenReadiness.CanSelectUi(choice);', S)
        self.assertIn('return !FeatureUiRows.IsAudio(row)||choice==0||AudioEnhancementReadiness.CanSelectOn;', S)
        self.assertNotIn('inspection.BlockedModules', S)
    def test_windows_fixture_checks_fixed_features_and_cancel(self):
        fixture=(ROOT/'tests-495/Verify495Layout.cs').read_text(encoding='utf-8-sig')
        for marker in ['dialog presents fixed capability as built-in ',
                       'cancel and repeated open preserve source settings', 'copy preserves unrelated value ']:
            self.assertIn(marker, fixture)
if __name__ == '__main__': unittest.main()

