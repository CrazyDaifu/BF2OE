using System;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Threading;
using System.Windows.Forms;

namespace BF2Patcher {
    public static class WorkspaceVisibleGridTests {
        const BindingFlags Private = BindingFlags.NonPublic | BindingFlags.Instance;
        static int checks;

        static void Check(bool condition, string label) {
            if (!condition) throw new Exception(label);
            Console.WriteLine("PASS " + label);
            checks++;
        }
        static T Field<T>(MainForm form, string name) {
            return (T)typeof(MainForm).GetField(name, Private).GetValue(form);
        }
        static void Call(MainForm form, string name, params object[] args) {
            typeof(MainForm).GetMethod(name, Private).Invoke(form, args);
        }
        static T Control<T>(MainForm form, string name) where T : Control {
            return (T)form.Controls.Find(name, true).Single();
        }
        static DataGridView Grid(MainForm form) {
            return Control<DataGridView>(form, "workspaceFeatureGrid");
        }
        static DataGridViewRow Find(MainForm form, string key) {
            int index = FeatureUiRows.Index(key);
            return Grid(form).Rows.Cast<DataGridViewRow>().Single(row => (int)row.Tag == index);
        }
        static void Page(MainForm form, string name) {
            Control<Button>(form, "workspaceTask" + name).PerformClick();
        }
        static void Edit(MainForm form, string key, int choice) {
            var grid = Grid(form);
            var row = Find(form, key);
            grid.CurrentCell = row.Cells[2];
            if (row.Cells[2].ReadOnly) throw new Exception("Fixture chose a read-only setting " + key);
            row.Cells[2].Value = FeatureUiRows.SelectionValue((int)row.Tag, choice);
        }
        static string SelectedTitle(MainForm form) {
            return Field<Label>(form, "workspaceFeatureTitle").Text;
        }
        static void SelectReview(MainForm form, string key) {
            var list = Control<ListView>(form, "workspaceReviewList");
            var item = list.Items.Cast<ListViewItem>().Single(row =>
                (string)row.Tag.GetType().GetField("Key", Private).GetValue(row.Tag) == key);
            item.Selected = item.Focused = true;
            Application.DoEvents();
        }

        static void CheckAudio(MainForm form) {
            Page(form, "Resource");
            var row = Find(form, "audio-enhancement");
            Grid(form).CurrentCell = row.Cells[2];
            var inspection = Field<FeatureInspection>(form, "inspection");
            bool oldEnabled = inspection.Config.AudioEnhancementEnabled;
            var oldAudio = inspection.Snapshot.Audio;
            try {
                var present = new AudioEnhancementPreview { Present = 3, Compatible = true, Official = true };
                inspection.Snapshot.Audio = present;
                inspection.Config.AudioEnhancementEnabled = false;
                Call(form, "UpdateActions");
                Check(Convert.ToString(row.Cells[1].Value) == "关闭" &&
                    row.Cells[1].Style.ForeColor == Color.FromArgb(72, 79, 75), "audio-disabled-neutral-status");
                inspection.Config.AudioEnhancementEnabled = true;
                Call(form, "UpdateActions");
                Check(Convert.ToString(row.Cells[1].Value).Contains("已应用") &&
                    row.Cells[1].Style.ForeColor == Color.FromArgb(32, 100, 61), "audio-enabled-complete-official-resources-green");
                foreach (string condition in new[] { "partial", "custom", "interface-error" }) {
                    present.Present = condition == "partial" ? 2 : 3;
                    present.Official = condition != "custom";
                    present.Error = condition == "interface-error" ? "fixture" : null;
                    Call(form, "UpdateActions");
                    Check(Convert.ToString(row.Cells[1].Value).Contains("待确认") &&
                        row.Cells[1].Style.ForeColor == Color.FromArgb(128, 84, 22), "audio-" + condition + "-resources-remain-warning");
                }
                present.Error = null;
                Call(form, "UpdateActions");
                Check(row.Cells[2] is DataGridViewCheckBoxCell && Equals(row.Cells[2].Value, false) &&
                    row.Cells[2].Style.BackColor == Color.FromArgb(250, 239, 214) &&
                    row.Cells[1].Style.ForeColor == Color.FromArgb(32, 100, 61),
                    "audio-draft-highlight-does-not-downgrade-applied-status");
            } finally {
                inspection.Config.AudioEnhancementEnabled = oldEnabled;
                inspection.Snapshot.Audio = oldAudio;
                Call(form, "UpdateActions");
            }
        }

        public static int Run(string owned) {
            checks = 0;
            Application.SetUnhandledExceptionMode(UnhandledExceptionMode.ThrowException);
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            Directory.CreateDirectory(owned);
            string exe = Path.Combine(owned, "BF2.exe");
            File.WriteAllBytes(exe, EmbeddedStock.Read());
            var engine = FeatureEngine.Embedded();
            var seed = new Settings {
                HudWidescreenMode = 0, LensRegionRecognitionEnabled = false, LensMagnificationPrototypeEnabled = false,
                InfantrySwimEnabled = false, AiEnhancementEnabled = false, SmokeEnabled = false
            };
            engine.ChangeFileSettings(exe, seed, engine.InspectFile(exe).SHA256);
            using (var form = new MainForm(engine, exe)) {
                form.ShowInTaskbar = false;
                form.Opacity = 0;
                form.Show();
                Field<System.Windows.Forms.Timer>(form, "processTimer").Stop();
                Application.DoEvents();
                var applied = Field<FeatureInspection>(form, "inspection").Config;
                var settings = new Func<Settings>(() => Field<Settings>(form, "settingsDraft"));
                var primary = Control<Button>(form, "workspacePrimary");
                Check(Grid(form).IsHandleCreated && !primary.Enabled, "clean current install has one live editable catalog");
                CheckAudio(form);

                Page(form, "Movement");
                var gesture = Find(form, "radial-gestures");
                Check(gesture.Cells[2] is DataGridViewComboBoxCell && !gesture.Cells[2].ReadOnly &&
                    FeatureUiRows.SelectionChoice((int)gesture.Tag,gesture.Cells[2].Value) == 1, "gesture is editable and defaults on");
                Edit(form, "radial-gestures", 0);
                Check(!settings().RadialGesturesEnabled && applied.RadialGesturesEnabled &&
                    Field<Button>(form,"gestureParameters").Enabled, "gesture off edits the draft and retains access to parameters");
                Field<Button>(form,"defaults").PerformClick();
                Check(settings().RadialGesturesEnabled, "gesture reset restores the enabled default");
                Edit(form, "ads-mouse", 1);
                var threshold = Field<NumericUpDown>(form, "threshold");
                threshold.Value = .83m;
                Check(settings().AdsMousePercent == 83 && applied.AdsMousePercent != 83, "editing changes only the draft");
                Page(form, "Install");
                Check(Grid(form).Rows.Count == 0 && !Field<FlowLayoutPanel>(form, "parameterPanel").Visible,
                    "standalone page does not retain an active feature editor");
                Page(form, "Movement");
                Check(SelectedTitle(form) == Find(form, "ads-mouse").Cells[0].Value.ToString().Replace("（待应用）", "") &&
                    threshold.Value == .83m, "returning to Movement restores its selected row and parameter");
                Field<Button>(form, "defaults").PerformClick();
                Check(settings().AdsMousePercent == new Settings().AdsMousePercent, "restore defaults targets the current feature");
                Edit(form, "ads-mouse", 1);
                threshold.Value = .87m;

                Page(form, "Weapon");
                var visibleWeapon = Find(form, WeaponActionModule.Key);
                var grid = Grid(form);
                grid.CurrentCell = visibleWeapon.Cells[2];
                Check(visibleWeapon.Cells[2] is DataGridViewComboBoxCell && grid.BeginEdit(true), "weapon aggregate uses a real combo editor");
                ((DataGridViewComboBoxEditingControl)grid.EditingControl).SelectedIndex = 0;
                grid.EndEdit();
                Check(!settings().AdsReloadEnabled && settings().HoldReloadIdle && settings().AimModeSwitch,
                    "visible aggregate switches optional actions independently of fixed features");
                Check(settings().AdsMousePercent == 87 && applied.AdsReloadEnabled, "cross-page edits are independent of installed values");

                primary.PerformClick();
                SelectReview(form, "ads-reload.enabled");
                bool active = false;
                using (var timer = new System.Windows.Forms.Timer { Interval = 50 }) {
                    timer.Tick += (sender, args) => {
                        var dialog = Application.OpenForms.OfType<WeaponActionsDialog>().FirstOrDefault();
                        if (dialog == null) return;
                        active = dialog.Controls.Find("ads-reload", true).Single() is CheckBox;
                        dialog.DialogResult = DialogResult.Cancel;
                        timer.Stop();
                    };
                    timer.Start();
                    Control<Button>(form, "workspaceReviewLocate").PerformClick();
                }
                Check(active && SelectedTitle(form) == Find(form, WeaponActionModule.Key).Cells[0].Value.ToString().Replace("（待应用）", ""),
                    "review locates hidden ADS reload in the visible weapon dialog");
                primary.PerformClick();
                SelectReview(form, "ads-reload.enabled");
                Control<Button>(form, "workspaceReviewUndo").PerformClick();
                Check(settings().AdsReloadEnabled && settings().AdsMousePercent == 87 &&
                    !settings().SprintFireEnabled, "undo reverts only its selected field");
                Check(primary.Text == "确认并应用" && primary.Enabled, "review has an enabled confirmation for the exact draft");
                var oldContext = SynchronizationContext.Current;
                using (var context = new WindowsFormsSynchronizationContext()) {
                    SynchronizationContext.SetSynchronizationContext(context);
                    try {
                        primary.PerformClick();
                        var clock = Stopwatch.StartNew();
                        while ((Field<bool>(form, "applyInProgress") || Field<string>(form, "workspaceOutcome") == null) &&
                            clock.ElapsedMilliseconds < 15000) {
                            Application.DoEvents();
                            Thread.Sleep(10);
                        }
                    } finally {
                        SynchronizationContext.SetSynchronizationContext(oldContext);
                    }
                }
                if (Field<string>(form, "workspaceOutcome") != "已应用并回读验证")
                    Console.Error.WriteLine(Control<TextBox>(form, "workspaceActivityDetail").Text);
                Check(!Field<bool>(form, "applyInProgress") && Field<string>(form, "workspaceOutcome") == "已应用并回读验证",
                    "real confirmation applies and reads back only the owned game copy");
                var reread = engine.InspectFile(exe).Config;
                Check(reread.AdsMousePercent == 87 && reread.AdsReloadEnabled && !reread.SprintFireEnabled && reread.HoldReloadIdle,
                    "saved settings equal the reviewed edit and undo");
                Check(!primary.Enabled, "successful readback clears the draft differences");
            }
            return checks;
        }
    }
}
