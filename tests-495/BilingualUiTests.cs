using System;
using System.Drawing;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text.RegularExpressions;
using System.Windows.Forms;

namespace BF2Patcher {
    public static class BilingualUiTests {
        const BindingFlags Private = BindingFlags.NonPublic | BindingFlags.Instance;
        static int checks;
        static bool HasChinese(string value) { return Regex.IsMatch(value ?? "", "[\\u3400-\\u9fff]"); }
        static void Check(bool condition, string label) {
            if (!condition) throw new Exception(label);
            checks++;
            Console.WriteLine("PASS " + label);
        }
        static T Field<T>(MainForm form, string name) {
            return (T)typeof(MainForm).GetField(name, Private).GetValue(form);
        }
        static T DialogField<T>(object dialog, string name) {
            return (T)dialog.GetType().GetField(name, Private).GetValue(dialog);
        }
        static T Control<T>(MainForm form, string name) where T : Control {
            return (T)form.Controls.Find(name, true).Single();
        }
        static void ButtonFits(Button button, string label) {
            var text = TextRenderer.MeasureText(button.Text, button.Font, Size.Empty,
                TextFormatFlags.NoPadding | TextFormatFlags.SingleLine);
            Console.WriteLine("MEASURE "+label+" text="+text.Width+"x"+text.Height+" available="+(button.ClientSize.Width-button.Padding.Horizontal)+"x"+(button.ClientSize.Height-button.Padding.Vertical));
            Check(text.Width <= button.ClientSize.Width - button.Padding.Horizontal &&
                text.Height <= button.ClientSize.Height - button.Padding.Vertical, label);
        }
        static void CheckLanguageButtons(MainForm form, bool english, string label) {
            var chineseButton = Control<Button>(form,"languageChinese");
            var englishButton = Control<Button>(form,"languageEnglish");
            var selected = english ? englishButton : chineseButton;
            var other = english ? chineseButton : englishButton;
            Check(chineseButton.Text == "中文" && englishButton.Text == "English" &&
                chineseButton.AccessibleName == "中文" && englishButton.AccessibleName == "English",
                label+" language names remain visible and accessible");
            Check(chineseButton.Visible && englishButton.Visible &&
                chineseButton.Parent == englishButton.Parent &&
                chineseButton.Right <= englishButton.Left && chineseButton.Top == englishButton.Top &&
                chineseButton.Parent.ClientRectangle.Contains(chineseButton.Bounds) &&
                englishButton.Parent.ClientRectangle.Contains(englishButton.Bounds),
                label+" language buttons fit side by side in the header");
            Check(selected.BackColor.ToArgb() == Color.FromArgb(29,71,128).ToArgb() &&
                selected.ForeColor.ToArgb() == Color.White.ToArgb() && other.BackColor != selected.BackColor,
                label+" selected language has a dark blue background with white text");
            Check(selected.AccessibleDescription == UiLanguage.Translate("当前界面语言") &&
                other.AccessibleDescription == UiLanguage.Translate("切换界面语言"),
                label+" accessible descriptions distinguish the selected language");
            ButtonFits(chineseButton,label+" Chinese language button fits");
            ButtonFits(englishButton,label+" English language button fits");
        }
        static IEnumerable<Control> Descendants(Control parent) {
            yield return parent;
            foreach(Control child in parent.Controls)
                foreach(Control nested in Descendants(child))yield return nested;
        }
        static List<Font> SimulateScale(Form form,float scale) {
            var controls=Descendants(form).ToArray();
            var fonts=controls.Select(c=>new { Control=c, Family=c.Font.FontFamily, Size=c.Font.Size, Style=c.Font.Style }).ToArray();
            form.Scale(new SizeF(scale,scale));
            var allocated=new List<Font>();
            foreach(var item in fonts) {
                var font=new Font(item.Family,item.Size*scale,item.Style);
                allocated.Add(font);item.Control.Font=font;
            }
            Application.DoEvents();
            return allocated;
        }
        // Scale bounds and fonts at 96 DPI to exercise high-DPI layout without
        // changing the user's display settings. This is not an OS DPI test.
        static void CheckSimulatedDpi(FeatureEngine engine,string game) {
            foreach(float scale in new[]{1.25f,1.5f,2.0f}) {
                using(var form=new MainForm(engine,game)) {
                    form.ShowInTaskbar=false;form.Size=form.MinimumSize;form.Show();
                    Field<Timer>(form,"processTimer").Stop();Application.DoEvents();
                    var allocated=SimulateScale(form,scale);
                    string level=((int)(100*scale)).ToString()+"% simulated";
                    string capture=Environment.GetEnvironmentVariable("BF2OE_DPI_CAPTURE_DIR");
                    if(!String.IsNullOrEmpty(capture)) {
                        using(var bitmap=new Bitmap(form.Width,form.Height)) {
                            form.DrawToBitmap(bitmap,new Rectangle(Point.Empty,bitmap.Size));
                            bitmap.Save(System.IO.Path.Combine(capture,"simulated-"+(int)(100*scale)+".png"));
                        }
                    }
                    CheckLanguageButtons(form,UiLanguage.IsEnglish,level);
                    foreach(var button in Field<Button[]>(form,"workspaceTaskButtons"))
                        ButtonFits(button,level+" navigation "+button.Text);
                    var primary=Control<Button>(form,"workspacePrimary");
                    ButtonFits(primary,level+" primary action");
                    Control<Button>(form,"workspaceTaskMovement").PerformClick();Application.DoEvents();
                    var grid=Control<DataGridView>(form,"workspaceFeatureGrid");
                    var row=grid.Rows.Cast<DataGridViewRow>().Single(r=>(int)r.Tag==FeatureUiRows.Index("ads-mouse"));
                    grid.CurrentCell=row.Cells[2];
                    Check(grid.BeginEdit(true),level+" opens feature dropdown");
                    var editing=(DataGridViewComboBoxEditingControl)grid.EditingControl;
                    int widest=editing.Items.Cast<object>().Max(item=>TextRenderer.MeasureText(Convert.ToString(item),editing.Font).Width);
                    Check(editing.DropDownWidth>=widest,level+" dropdown fits choices");
                    grid.EndEdit();
                    var status=Field<Label>(form,"workspaceFooterStatus");
                    var tooltip=Field<ToolTip>(form,"uiToolTip");
                    Check(status.AutoEllipsis && tooltip.GetToolTip(status)==status.Text,level+" status remains readable via tooltip");
                    form.Close();foreach(var font in allocated)font.Dispose();
                }
                using(var dialog=new DiveParameterDialog(new Settings())) {
                    UiLanguage.Bind(dialog);dialog.Show();Application.DoEvents();
                    var allocated=SimulateScale(dialog,scale);
                    var table=(TableLayoutPanel)dialog.Controls[0];
                    foreach(Control control in table.Controls) {
                        var label=control as Label;
                        if(label==null)continue;
                        int column=table.GetColumn(label),row=table.GetRow(label);
                        Check(label.Width<=table.GetColumnWidths()[column]-label.Margin.Horizontal &&
                            label.Height<=table.GetRowHeights()[row]-label.Margin.Vertical,
                            ((int)(100*scale))+"% simulated settings label fits: "+label.Text);
                    }
                    foreach(var button in Descendants(dialog).OfType<Button>())ButtonFits(button,((int)(100*scale))+"% simulated settings button "+button.Text);
                    dialog.Close();foreach(var font in allocated)font.Dispose();
                }
            }
        }
        static void CheckRuleEditors(bool english) {
            UiLanguage.SetEnglish(english);
            string locale = english ? "English" : "Chinese";
            string script = "# coding: utf-8\n# 自定义脚本 café\ndef accept_kill(event):\n    return True\n\ndef unlock_level(progress):\n    return 0\n";
            string name = "自定义规则 café", description = "装备规则说明 日本語";
            using (var dialog = new CustomKitProgressionDialog(new CustomKitProgression())) {
                string closingName = null, closingDescription = null;
                dialog.FormClosing += (sender, args) => { closingName = dialog.RuleName; closingDescription = dialog.RuleDescription; };
                UiLanguage.Bind(dialog);
                dialog.Show();
                Application.DoEvents();
                var mode = DialogField<ComboBox>(dialog, "mode");
                var source = DialogField<TextBox>(dialog, "source");
                var enabled = DialogField<CheckBox>(dialog, "enabled");
                Check(mode.SelectedIndex == 0 && source.Text.Replace("\r\n", "\n") == CustomKitProgression.DefaultScript,
                    locale + " default example index selects weapon progression");
                mode.SelectedIndex = 1;
                Check(source.Text.Replace("\r\n", "\n") == CustomKitProgression.TravelerScript,
                    locale + " traveler example index selects traveler script");
                mode.SelectedIndex = 0;
                dialog.SetMetadata(name, description);
                source.Text = script.Replace("\n", Environment.NewLine);
                enabled.Checked = true;
                dialog.Controls.Find("savePythonRule", true).OfType<Button>().Single().PerformClick();
                Check(dialog.Result != null, locale + " Python editor save returns result");
                Check(dialog.Result.Mode == "unlock" && dialog.Result.Enabled, locale + " Python editor saves type and checkbox");
                Check(dialog.Result.Script == script, locale + " Python editor saves Unicode script");
                Check(closingName == name && closingDescription == description,
                    locale + " Python editor preserves Unicode metadata");
            }
            var doc = new CustomKitUnlockDocument();
            doc.EnsurePythonRules();
            Check(doc.PythonRules[0].Kind=="access" && !doc.PythonRules[0].Enabled &&
                  doc.PythonRules[0].Minutes==3 && doc.PythonRules[0].KillsPerLevel==50,
                  locale+" loadout access preset is first and opt-in");
            using(var editor=new CustomKitProgressionDialog(doc.PythonRules[0].ToProgression())){
                editor.LockRuleType();
                UiLanguage.Bind(editor);
                editor.Show();Application.DoEvents();
                var minutes=DialogField<NumericUpDown>(editor,"minutes");
                var kills=DialogField<NumericUpDown>(editor,"kills");
                Check(minutes.Visible&&minutes.Value==3&&kills.Value==50,locale+" access targets visible");
                minutes.Value=4;kills.Value=12;
                editor.Controls.Find("savePythonRule",true).OfType<Button>().Single().PerformClick();
                Check(editor.Result.Mode=="access"&&editor.Result.Minutes==4&&editor.Result.KillsPerLevel==12&&
                      editor.Result.Script==CustomKitProgression.AccessScript,locale+" access targets saved");
                doc.PythonRules[0].Apply(editor.Result);
            }
            doc.PythonRules[1].Name = name;
            doc.PythonRules[1].Description = description;
            doc.PythonRules[1].Script = script;
            doc.PythonRules[2].Description = "开启";
            using (var dialog = new CustomKitPythonRulesDialog(doc)) {
                UiLanguage.Bind(dialog);
                dialog.Show();
                Application.DoEvents();
                var list = DialogField<DataGridView>(dialog, "list");
                Check((string)list.Rows[1].Cells[1].Value == name && !(bool)list.Rows[1].Cells[0].Value,
                    locale + " rules list retains Unicode name and initial checkbox");
                list.CurrentCell=list.Rows[2].Cells[1];
                Check(DialogField<TextBox>(dialog,"intro").Text=="开启",
                    locale + " rule description remains literal even when it matches a UI string");
                list.CurrentCell=list.Rows[1].Cells[1];
                list.Rows[1].Cells[0].Value = true;
                dialog.SaveRules();
                var saved = CustomKitUnlockDocument.Read(dialog.Result.Write());
                Check(saved.PythonRules[0].Minutes==4 && saved.PythonRules[0].KillsPerLevel==12 &&
                    saved.PythonRules[1].Enabled && saved.PythonRules[1].Name == name &&
                    saved.PythonRules[1].Description == description && saved.PythonRules[1].Script == script &&
                    saved.PythonRules[1].Kind == "unlock" && saved.PythonRules[2].Kind == "traveler",
                    locale + " rules list saves checkbox and round trips Unicode and type order");
                dialog.Close();
            }
            var settings = new Settings();
            using (var dialog = new CustomKitUnlockDialog(settings)) {
                UiLanguage.Bind(dialog);
                dialog.Show();
                Application.DoEvents();
                DialogField<TextBox>(dialog, "equipment").Text = "usrif_test";
                DialogField<TextBox>(dialog, "title").Text = name;
                var teams = DialogField<CheckedListBox>(dialog, "teams");
                var classes = DialogField<CheckedListBox>(dialog, "classes");
                teams.SetItemChecked(0, true);
                teams.SetItemChecked(1, false);
                for (int i = 0; i < classes.Items.Count; i++) classes.SetItemChecked(i, i == 2);
                dialog.CopyTo(settings);
                var saved = CustomKitUnlockDocument.Read(settings.CustomKitUnlockRules).Rules.Single();
                Check(saved.Title == name && saved.Equipment == "usrif_test" && saved.Teams == 1 && saved.Classes == 4,
                    locale + " equipment rule preserves Unicode title and team/class checkbox indices");
                dialog.Close();
            }
        }
        public static void Run(string game, string savedEnglish) {
            Application.SetUnhandledExceptionMode(UnhandledExceptionMode.ThrowException);
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            var preference = Environment.GetEnvironmentVariable("BF2OE_LANGUAGE_PREFERENCE_FILE");
            Check(!String.IsNullOrEmpty(preference) && !File.Exists(preference) && !UiLanguage.IsEnglish,
                "first run without an isolated preference defaults to Chinese");
            var engine = FeatureEngine.Embedded();
            using (var form = new MainForm(engine, game)) {
                form.ShowInTaskbar = false;
                form.Show();
                Field<Timer>(form, "processTimer").Stop();
                Application.DoEvents();
                var chinese = Control<Button>(form,"languageChinese");
                var english = Control<Button>(form,"languageEnglish");
                CheckLanguageButtons(form,false,"first run");
                Check(Math.Abs(form.Font.Size-10f)<0.01f,"Chinese uses original body font");
                var target = Field<Control>(form, "target");
                string path = target.Text;
                Check((bool)typeof(MainForm).GetProperty("Ready", Private).GetValue(form, null), "read-only game is supported");
                var grid = Control<DataGridView>(form, "workspaceFeatureGrid");
                grid.DataError += (sender, args) => { throw new Exception("grid data error: " + args.Context, args.Exception); };
                Control<Button>(form, "workspaceTaskMovement").PerformClick();
                Console.WriteLine("PASS switched to Movement page");
                var row = grid.Rows.Cast<DataGridViewRow>().Single(r => (int)r.Tag == FeatureUiRows.Index("ads-mouse"));
                grid.CurrentCell = row.Cells[2];
                row.Cells[2].Value = FeatureUiRows.SelectionValue((int)row.Tag, 1);
                var threshold = Field<NumericUpDown>(form, "threshold");
                threshold.Value = .83m;
                var draft = Field<Settings>(form, "settingsDraft");
                Check(draft.AdsMousePercent == 83, "visible parameter edits the pending draft");
                var details = Field<TextBox>(form, "details");
                string chineseDetails = details.Text;
                Check(HasChinese(chineseDetails), "catalog feature details default to Chinese");
                var selection = Field<int[]>(form, "workspaceTaskSelection");
                var before = (int[])selection.Clone();
                var draftCell = row.Cells[2];
                chinese.PerformClick();
                Application.DoEvents();
                Check(Object.ReferenceEquals(row.Cells[2],draftCell) && !File.Exists(preference),
                    "selecting the current language leaves the catalog and preference alone");
                english.PerformClick();
                Application.DoEvents();
                Check(UiLanguage.IsEnglish && File.ReadAllText(preference) == "en", "English button selects and saves English");
                File.Copy(preference,savedEnglish);
                Check(UiLanguage.Translate("武器动作") != "武器动作", "common navigation translates");
                CheckLanguageButtons(form,true,"after switching to English");
                Check(Math.Abs(form.Font.Size-9f)<0.01f,"English uses smaller body font");
                Check(target.Text == path && Field<Settings>(form, "settingsDraft").AdsMousePercent == 83,
                    "language switch preserves path and pending draft");
                Check(selection.SequenceEqual(before), "language switch preserves feature selection");
                string englishDetails = details.Text;
                Check(englishDetails.Length > 20 && !HasChinese(englishDetails), "catalog feature details are English: " + englishDetails);
                Check(grid.BeginEdit(true), "feature choice opens an actual dropdown editor");
                var editing = (DataGridViewComboBoxEditingControl)grid.EditingControl;
                int widest = editing.Items.Cast<object>().Max(item => TextRenderer.MeasureText(Convert.ToString(item), editing.Font).Width);
                Check(editing.DropDownWidth >= widest, "dropdown width fits all translated choices");
                grid.EndEdit();
                chinese.PerformClick();
                Application.DoEvents();
                Check(!UiLanguage.IsEnglish && File.ReadAllText(preference) == "zh", "Chinese button selects and saves Chinese");
                CheckLanguageButtons(form,false,"after switching back to Chinese");
                Check(Math.Abs(form.Font.Size-10f)<0.01f,"Chinese restores original body font");
                Check(details.Text == chineseDetails, "catalog feature details return to Chinese");
                Check(target.Text == path && Field<Settings>(form, "settingsDraft").AdsMousePercent == 83,
                    "round trip preserves path and pending draft");
                Check(selection.SequenceEqual(before), "round trip preserves feature selection");
                english.PerformClick();
                Application.DoEvents();
                Check(UiLanguage.IsEnglish, "English button can be selected again");
                Check(Math.Abs(form.Font.Size-9f)<0.01f,"switching back restores smaller English font");
                Check(details.Text == englishDetails, "catalog feature details return to English");
                string failure = FailureHelp.Describe(new UnauthorizedAccessException("Access denied"), "应用修改", @"C:\fixture\BF2.exe");
                Check(failure.Contains("Apply changes") && failure.Contains("permissions") && !HasChinese(failure),
                    "common permission error has English action and guidance");
                string missing = FailureHelp.Describe(new System.IO.FileNotFoundException("File not found"), "读取游戏文件", @"C:\fixture\BF2.exe");
                Check(missing.Contains("Read game files") && missing.Contains("not found") && !HasChinese(missing),
                    "missing file error has English action and guidance");
                Control<Button>(form, "workspacePrimary").PerformClick();
                Application.DoEvents();
                var review = Control<ListView>(form, "workspaceReviewList");
                Check(review.Visible && review.Items.Count > 0, "pending changes open a real review list");
                foreach (ListViewItem item in review.Items)
                    foreach (ListViewItem.ListViewSubItem sub in item.SubItems)
                        Check(!HasChinese(sub.Text), "review text is English: " + sub.Text);
                Control<Button>(form, "workspaceReturn").PerformClick();
                Application.DoEvents();
                form.Size = form.MinimumSize;
                Application.DoEvents();
                CheckLanguageButtons(form,true,"minimum window size");
                var footer = Field<Label>(form, "workspaceFooterDetail");
                var tip = Field<ToolTip>(form, "uiToolTip");
                Check(footer.AutoEllipsis && tip.GetToolTip(footer) == footer.Text,
                    "long footer text is available in a tooltip at minimum size");
                var readback = typeof(MainForm).GetField("workspaceReadbackRequired", Private);
                var outcome = typeof(MainForm).GetField("workspaceOutcome", Private);
                var status = Field<Label>(form, "workspaceFooterStatus");
                readback.SetValue(form, true);
                string longStatus = "The selected installation must be read again before these pending settings can be applied.";
                outcome.SetValue(form, longStatus);
                typeof(MainForm).GetMethod("RefreshWorkspaceFooter", Private).Invoke(form, null);
                Check(status.AutoEllipsis && status.Text == longStatus && tip.GetToolTip(status) == longStatus,
                    "long readback status remains available when ellipsized");
                Check(tip.GetToolTip(footer) == footer.Text, "readback detail tooltip is current");
                readback.SetValue(form, false);
                outcome.SetValue(form, null);
                Control<Button>(form,"workspaceTaskResource").PerformClick();
                var pythonRow=grid.Rows.Cast<DataGridViewRow>().Single(r=>(int)r.Tag==-2);
                grid.CurrentCell=pythonRow.Cells[0];
                var pythonCell=(DataGridViewComboBoxCell)pythonRow.Cells[2];
                Check(pythonCell.Items.Cast<object>().Select(item=>item.ToString()).First()=="Game Python 2.3.4" &&
                    details.Text.Contains("The game uses its bundled Python 2.3.4 by default."),
                    "Python version choices and details are English");
                Check((string)pythonCell.Items[0].GetType().GetProperty("Value").GetValue(pythonCell.Items[0],null)=="游戏自带 Python 2.3.4",
                    "Python version choice retains its original value");
                var upgradeWarning=UiLanguage.Translate(PythonRuntimeUpgradeDialog.CompatibilityWarning);
                Check(!HasChinese(upgradeWarning)&&upgradeWarning.Contains(".pyo")&&upgradeWarning.Contains("x86 ABI")&&
                    upgradeWarning.Contains("changing maps")&&upgradeWarning.Contains("_ssl")&&details.Text.Contains(upgradeWarning),
                    "Python workspace displays the English compatibility warning");
                using(var dialog=new PythonRuntimeUpgradeDialog(path,installChoice:true)){
                    UiLanguage.Bind(dialog);
                    dialog.Show(form);
                    Application.DoEvents();
                    var warning=(Label)dialog.Controls.Find("pythonCompatibilityWarning",true).Single();
                    var installButton=(Button)dialog.Controls.Find("pythonInstall",true).Single();
                    Check(warning.Visible&&warning.Text==upgradeWarning&&warning.Bottom<installButton.Parent.Top&&
                        installButton.Text=="Confirm Python 2.7 installation",
                        "Python installation shows the full English warning before the confirmation button");
                    chinese.PerformClick();
                    UiLanguage.Refresh(dialog);
                    Application.DoEvents();
                    Check(warning.Text==PythonRuntimeUpgradeDialog.CompatibilityWarning&&
                        warning.Bottom<installButton.Parent.Top&&details.Text.Contains(warning.Text)&&
                        installButton.Text=="确认安装 Python 2.7",
                        "Python workspace and installation show the full Chinese warning after switching");
                    dialog.Close();
                }
                Check(((DataGridViewComboBoxCell)pythonRow.Cells[2]).Items[0].ToString()=="游戏自带 Python 2.3.4",
                    "Python choice cell reloads the Chinese display immediately");
                var owner=typeof(MainForm);
                owner.GetMethod("BeginWorkspaceActivity",Private).Invoke(form,new object[]{"应用修改",path});
                owner.GetMethod("RecordWorkspaceProgress",Private).Invoke(form,new object[]{"写入与校验",1,3});
                var activity=Field<TextBox>(form,"workspaceActivityDetail");
                Check(activity.Text.Contains("写入与校验") && activity.Text.Contains(path),"transaction progress starts in Chinese");
                english.PerformClick();
                Check(activity.Text.Contains("Write and verify") && activity.Text.Contains(path),
                    "visible transaction progress switches to English and retains the path");
                owner.GetMethod("ShowWorkspaceResult",Private).Invoke(form,new object[]{"应用未完成",new Func<string>(()=>UiLanguage.Translate("草稿保留在当前安装。"))});
                Check(activity.Text.Contains("The draft remains with this installation."),"transaction result renders in English");
                chinese.PerformClick();
                Check(activity.Text.Contains("草稿保留在当前安装。") && activity.Text.Contains(path),"visible transaction result switches back to Chinese");
                Control<Button>(form,"workspaceReturn").PerformClick();
                english.PerformClick();
                using (var dialog = new DiveParameterDialog(draft)) {
                    UiLanguage.Bind(dialog);
                    dialog.Show(form);
                    Application.DoEvents();
                    Check(dialog.Text == UiLanguage.Translate("跑动飞扑参数"), "representative settings dialog is English");
                    var table = (TableLayoutPanel)dialog.Controls[0];
                    foreach (Control control in table.Controls) {
                        var label = control as Label;
                        if (label == null) continue;
                        int column = table.GetColumn(label), rowIndex = table.GetRow(label);
                        int available = table.GetColumnWidths()[column] - label.Margin.Horizontal;
                        Check(label.Width <= available && label.Height <= table.GetRowHeights()[rowIndex] - label.Margin.Vertical,
                            "dive parameter label fits: " + label.Text);
                    }
                    dialog.Close();
                }
                CheckRuleEditors(true);
                CheckRuleEditors(false);
                UiLanguage.SetEnglish(true);
                CheckSimulatedDpi(engine,game);
                chinese.PerformClick();
                Check(File.ReadAllText(preference) == "zh", "UI ends with a saved Chinese preference");
            }
            Console.WriteLine("BILINGUAL_UI_PASS checks=" + checks);
        }
        public static void CheckPersisted(bool english, string label) {
            Check(UiLanguage.IsEnglish == english,label);
        }
    }
}
