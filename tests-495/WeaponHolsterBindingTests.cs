using System;
using System.Drawing;
using System.Linq;
using System.Reflection;
using System.Windows.Forms;

namespace BF2Patcher {
    public static class WeaponHolsterBindingTests {
        const BindingFlags FormMembers=BindingFlags.Instance|BindingFlags.NonPublic;
        static int checks;

        sealed class Field {
            internal readonly string Name;
            internal readonly PropertyInfo Setting;
            internal readonly decimal Minimum,Maximum,Step;
            internal readonly int Units,Sample;
            internal Field(string suffix,decimal minimum,decimal maximum,decimal step,int units,int sample){
                Name="genericHolster"+suffix;
                Setting=typeof(Settings).GetProperty("GenericHolster"+suffix);
                Minimum=minimum;Maximum=maximum;Step=step;Units=units;Sample=sample;
            }
            internal int Read(Settings settings){return (int)Setting.GetValue(settings,null);}
            internal void Set(Settings settings,int value){Setting.SetValue(settings,value,null);}
        }

        static readonly Field[] Fields={
            new Field("DurationMs",100,2000,1,1,777),
            new Field("PitchMilliDegrees",-60,60,.1m,1000,-20700),
            new Field("AdsRollMilliDegrees",-90,90,.1m,1000,12300),
            new Field("ScreenRollMilliDegrees",-90,90,.1m,1000,-14300),
            new Field("LoweringMm",0,1500,1,1,1449),
            new Field("RetreatMm",0,750,1,1,719),
            new Field("RotationLeadPercent",0,100,1,1,44),
            new Field("LoweringExponent",1,5,1,1,5),
            new Field("RetreatExponent",1,5,1,1,4)
        };

        static void Check(bool condition,string name){
            if(!condition)throw new Exception(name);
            checks++;
        }

        static NumericUpDown Input(WeaponActionsDialog dialog,Field field){
            return (NumericUpDown)dialog.Controls.Find(field.Name,true).Single();
        }

        static CheckBox Enabled(WeaponActionsDialog dialog){
            return (CheckBox)dialog.Controls.Find("generic-holster",true).Single();
        }

        static void Click(IButtonControl button){
            // Drive the actual button event and DialogResult without opening
            // a desktop window or entering a modal session in the fixture.
            typeof(Button).GetMethod("OnClick",FormMembers).Invoke(button,new object[]{EventArgs.Empty});
        }

        static void CheckValues(WeaponActionsDialog dialog,Settings settings,string phase){
            foreach(var field in Fields)
                Check(Input(dialog,field).Value==(decimal)field.Read(settings)/field.Units,phase+" "+field.Name);
        }

        static void CheckPending(string missingTarget){
            using(var form=new MainForm(FeatureEngine.Embedded(),missingTarget)){
                // Supply a ready snapshot in memory. The form has no real
                // game target, but uses its production draft and paint paths.
                var inspection=new FeatureInspection{Supported=true,Config=new Settings()};
                typeof(MainForm).GetField("inspection",FormMembers).SetValue(form,inspection);
                var draft=typeof(MainForm).GetMethod("DraftSettings",FormMembers);
                var pending=typeof(MainForm).GetMethod("Pending",FormMembers);
                var apply=typeof(MainForm).GetMethod("ApplyWeaponActions",FormMembers);
                inspection.Config=(Settings)draft.Invoke(form,null);
                int row=FeatureUiRows.Index(WeaponActionModule.Key);
                Check(!(bool)pending.Invoke(form,new object[]{row}),"baseline weapon row is clean");
                var edited=(Settings)draft.Invoke(form,null);
                var before=SettingsRegistry.Values(edited);
                using(var dialog=new WeaponActionsDialog(edited)){
                    Input(dialog,Fields[0]).Value+=1;
                    dialog.CopyTo(edited);
                }
                apply.Invoke(form,new object[]{edited});
                Check((bool)pending.Invoke(form,new object[]{row}),"single duration edit makes weapon row pending");
                typeof(MainForm).GetMethod("SelectWorkspaceFeature",FormMembers).Invoke(form,new[]{WeaponActionModule.Key});
                var grid=(DataGridView)form.Controls.Find("workspaceFeatureGrid",true).Single();
                var visible=grid.Rows.Cast<DataGridViewRow>().Single(item=>(int)item.Tag==row);
                Check(Convert.ToString(visible.Cells[0].Value).Contains("待应用")&&visible.Cells[2].Style.BackColor!=Color.White,
                      "visible weapon row displays pending highlight");
                var after=SettingsRegistry.Values((Settings)draft.Invoke(form,null));
                Check(before.Where(pair=>!Object.Equals(pair.Value,after[pair.Key])).Select(pair=>pair.Key)
                            .SequenceEqual(new[]{"equipment-lifecycle.generic-holster.duration-ms"}),
                      "only duration changed in the production main draft");
            }
        }

        public static string Run(string missingTarget){
            checks=0;
            var custom=new Settings();
            foreach(var field in Fields)field.Set(custom,field.Sample);

            using(var dialog=new WeaponActionsDialog(custom)){
                CheckValues(dialog,custom,"initial values");
                foreach(var field in Fields){
                    var input=Input(dialog,field);
                    Check(input.Minimum==field.Minimum&&input.Maximum==field.Maximum&&
                          input.Increment==field.Step&&input.DecimalPlaces==(field.Step<1?1:0),
                          "original range, step and display precision "+field.Name);
                }
                var result=new Settings();
                dialog.CopyTo(result);
                Check(result.GenericHolsterParametersEqual(custom),"nine-field round trip including fractional and signed angles");
                foreach(bool minimum in new[]{true,false}){
                    foreach(var field in Fields)Input(dialog,field).Value=minimum?field.Minimum:field.Maximum;
                    dialog.CopyTo(result);
                    foreach(var field in Fields)
                        Check(field.Read(result)==(int)((minimum?field.Minimum:field.Maximum)*field.Units),
                              (minimum?"minimum ":"maximum ")+field.Name);
                }
            }

            using(var dialog=new WeaponActionsDialog(custom)){
                var defaults=new Settings();
                Click((Button)dialog.Controls.Find("weaponActionDefaults",true).Single());
                CheckValues(dialog,defaults,"restored defaults");
                Click(dialog.AcceptButton);
                var written=new Settings();
                dialog.CopyTo(written);
                Check(dialog.DialogResult==DialogResult.OK&&written.GenericHolsterParametersEqual(defaults),"confirm writes all restored defaults");
            }

            using(var dialog=new WeaponActionsDialog(custom)){
                var before=SettingsRegistry.Values(custom);
                foreach(var field in Fields)Input(dialog,field).Value=field.Maximum;
                Enabled(dialog).Checked=false;
                Click(dialog.CancelButton);
                var after=SettingsRegistry.Values(custom);
                Check(dialog.DialogResult==DialogResult.Cancel&&before.All(pair=>Object.Equals(pair.Value,after[pair.Key])),
                      "cancel leaves source settings unchanged");
            }

            var saved=custom.Clone();
            using(var dialog=new WeaponActionsDialog(custom)){
                Enabled(dialog).Checked=false;
                dialog.CopyTo(saved);
            }
            Check(!saved.GenericHolsterEnabled&&saved.GenericHolsterParametersEqual(custom),"OFF retains all nine settings");
            using(var dialog=new WeaponActionsDialog(saved)){
                Check(!Enabled(dialog).Checked,"reopen retains OFF");
                CheckValues(dialog,custom,"reopen retains parameters");
                Enabled(dialog).Checked=true;
                dialog.CopyTo(saved);
            }
            Check(saved.GenericHolsterEnabled&&saved.GenericHolsterParametersEqual(custom),"enabling again leaves values intact");
            CheckPending(missingTarget);
            return checks+" focused holster UI and draft checks passed.";
        }
    }
}
