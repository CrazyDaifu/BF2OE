// Windows-only, no game access. Compile /r:System.Windows.Forms /r:System.Drawing /r:System.Core.
using System;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Windows.Forms;
using System.Drawing;
using System.Collections.Generic;
class Verify495Layout {
 const BindingFlags F=BindingFlags.Public|BindingFlags.NonPublic|BindingFlags.Instance|BindingFlags.Static;
 static int checks;
 static Dictionary<string,object> Snapshot(object settings){return settings.GetType().GetProperties(F).Where(p=>p.CanRead&&p.CanWrite&&p.GetIndexParameters().Length==0&&!p.GetGetMethod(true).IsStatic).ToDictionary(p=>p.Name,p=>p.GetValue(settings,null));}
 static bool Unchanged(object settings,Dictionary<string,object> before){var after=Snapshot(settings);return before.Count==after.Count&&before.All(p=>after.ContainsKey(p.Key)&&Object.Equals(p.Value,after[p.Key]));}
 static System.Collections.Generic.IEnumerable<Control> Descendants(Control root){foreach(Control c in root.Controls){yield return c;foreach(Control child in Descendants(c))yield return child;}}
 static void Check(bool ok,string name){if(!ok)throw new Exception(name);Console.WriteLine("PASS "+name);checks++;}
 [STAThread] static int Main(string[] args){try{
  Application.EnableVisualStyles();
  var a=Assembly.LoadFile(Path.GetFullPath(args[0]));
  var settingsType=a.GetType("BF2Patcher.Settings",true);
  var raw=Activator.CreateInstance(settingsType);
  string[] fixedKeys={"aim-mode-switch","fire-ads","fine-rpm","prone-reload"};
  string[] fixedProperties={"AimModeSwitch","FireAdsEnabled","FineRpm","ProneReload"};
  foreach(string property in fixedProperties)settingsType.GetProperty(property,F).SetValue(raw,false,null);
  settingsType.GetProperty("MouseFix",F).SetValue(raw,0,null);
  var defaults=Activator.CreateInstance(settingsType);
  foreach(string name in new[]{"FirstPersonTransitionEnabled","AdsFovTimingEnabled"}){
   var property=settingsType.GetProperty(name,F);
   property.SetValue(raw,!(bool)property.GetValue(defaults,null),null);
  }
  foreach(string name in new[]{"AdsMode","AdsMouseMode","HandheldAmmoCountingMode"}){
   var property=settingsType.GetProperty(name,F);
   property.SetValue(raw,1-(int)property.GetValue(defaults,null),null);
  }
  var customParameters=new Dictionary<string,int>{{"DefaultSideHorizontalMm",37},{"DefaultSideLoweringMm",43},{"DefaultSideMaxMagnificationPermille",1750},{"DefaultSideRollMilliDegrees",12500},{"DefaultSideDirectionLimitMilliDegrees",3400},{"GenericHolsterDurationMs",777},{"AdsMousePercent",83},{"AdsPercent",145},{"InspectMs",430},{"AdsFovDelayPercent",55},{"ChamberCapacityThreshold",7},{"ChamberCapacityMaximum",400},{"FirstDeployTriggerMode",0}};
  foreach(var parameter in customParameters)settingsType.GetProperty(parameter.Key,F).SetValue(raw,parameter.Value,null);
  var rawSnapshot=Snapshot(raw);
  using(var dialog=(Form)Activator.CreateInstance(a.GetType("BF2Patcher.WeaponActionsDialog",true),F,null,new[]{raw},null)) {
   var controls=Descendants(dialog).ToArray();
   var chamberLimit=(NumericUpDown)controls.Single(c=>c.Name=="chamberCapacityMaximum");
   Check(chamberLimit.Minimum==1&&chamberLimit.Maximum==10000&&chamberLimit.Value==400,"chamber maximum uses the saved value and full range");
   foreach(string key in fixedKeys)Check(controls.Single(c=>c.Name==key) is Label,"fixed capability label not checkbox "+key);
   string[] independentControls={"handheldAmmoCountingMode","first-person-transition","ads-fov-timing","ads-speed","ads-mouse"};
   Check(!controls.Any(c=>independentControls.Contains(c.Name)),"moved features are absent from weapon dialog");
   Check(controls.Single(c=>c.Name=="sprint-fire") is CheckBox,"retained firing capability stays editable");
   Check(controls.Single(c=>c.Name=="defaultSideCap") is NumericUpDown&&controls.Single(c=>c.Name=="defaultSideDirectionLimitEnabled") is CheckBox,"side parameters remain adjustable");
   foreach(string property in fixedProperties)Check(!(bool)settingsType.GetProperty(property,F).GetValue(raw,null),"opening dialog does not mutate source "+property);
   var result=settingsType.GetMethod("Clone",F).Invoke(raw,null);dialog.GetType().GetMethod("CopyTo",F).Invoke(dialog,new[]{result});
   Check((int)settingsType.GetProperty("MouseFix",F).GetValue(result,null)==1,"dialog copy enforces fifth fixed mouse feature");
   var copied=Snapshot(result);
   foreach(var property in rawSnapshot.Where(p=>!fixedProperties.Contains(p.Key)&&p.Key!="MouseFix"))Check(Object.Equals(copied[property.Key],property.Value),"copy preserves unrelated value "+property.Key);
   Check(Unchanged(raw,rawSnapshot),"dialog copy does not mutate source settings");
   foreach(string property in fixedProperties)Check((bool)settingsType.GetProperty(property,F).GetValue(result,null),"dialog copy enforces fixed "+property);
   var module=a.GetType("BF2Patcher.WeaponActionModule",true);
   module.GetMethod("SetAll",F).Invoke(null,new object[]{result,false});
   foreach(string property in fixedProperties)Check((bool)settingsType.GetProperty(property,F).GetValue(result,null),"optional-all-off preserves fixed "+property);
   Check((int)module.GetMethod("Choice",F).Invoke(null,new[]{result})==0&&!(bool)settingsType.GetProperty("SprintFireEnabled",F).GetValue(result,null),"aggregate off disables retained optional features");
   string[] independentProperties={"HandheldAmmoCountingMode","FirstPersonTransitionEnabled","AdsFovTimingEnabled","AdsFovDelayPercent","AdsMode","AdsPercent","AdsMouseMode","AdsMousePercent"};
   foreach(string property in independentProperties)Check(Object.Equals(settingsType.GetProperty(property,F).GetValue(result,null),rawSnapshot[property]),"aggregate off preserves separate "+property);
   module.GetMethod("SetAll",F).Invoke(null,new object[]{result,true});
   foreach(string property in independentProperties)Check(Object.Equals(settingsType.GetProperty(property,F).GetValue(result,null),rawSnapshot[property]),"aggregate on preserves separate "+property);
   foreach(var parameter in customParameters)Check(Object.Equals(settingsType.GetProperty(parameter.Key,F).GetValue(result,null),parameter.Value),"aggregate switches preserve parameter "+parameter.Key);
   var defaultsButton=(Button)controls.Single(c=>c.Name=="weaponActionDefaults");
   typeof(Control).GetMethod("OnClick",F).Invoke(defaultsButton,new object[]{EventArgs.Empty});
   dialog.GetType().GetMethod("CopyTo",F).Invoke(dialog,new[]{result});
   foreach(string property in independentProperties)Check(Object.Equals(settingsType.GetProperty(property,F).GetValue(result,null),rawSnapshot[property]),"dialog defaults preserve separate "+property);
   Check(Object.Equals(settingsType.GetProperty("InspectMs",F).GetValue(result,null),settingsType.GetProperty("InspectMs",F).GetValue(defaults,null)),"dialog defaults reset a retained parameter");
  }
  Func<object,Form> openDialog=settings=>(Form)Activator.CreateInstance(a.GetType("BF2Patcher.WeaponActionsDialog",true),F,null,new[]{settings},null);
  var aimMode=settingsType.GetProperty("AimMode",F);var thermalKey=settingsType.GetProperty("LensThermalToggleKey",F);
  var zoomKey=settingsType.GetProperty("WeaponMultiZoomKey",F);var wheelThreshold=settingsType.GetProperty("WeaponMultiZoomWheelThreshold",F);
  using(var dialog=openDialog(raw)){
   var controls=Descendants(dialog).ToArray();
   var check=(CheckBox)controls.Single(c=>c.Name=="weapon-multi-zoom");
   var keyChoice=(ComboBox)controls.Single(c=>c.Name=="weaponMultiZoomKey");
   var warning=(Label)controls.Single(c=>c.Name=="weaponMultiZoomKeyWarning");
   Check(!check.Enabled&&check.Checked,"hybrid aim disables multi-level zoom but retains the stored selection");
   Check(!keyChoice.Enabled&&keyChoice.SelectedItem!=null&&keyChoice.SelectedItem.ToString()=="V","hybrid aim disables the zoom key selector and shows default V");
   Check(warning.Text.Contains("混合瞄准")||warning.Text.Contains("Hybrid aim"),"hybrid aim explains why multi-level zoom is unavailable");
  }
  var hybridWheel=settingsType.GetMethod("Clone",F).Invoke(raw,null);wheelThreshold.SetValue(hybridWheel,4,null);
  using(var dialog=openDialog(hybridWheel)){
   var threshold=(NumericUpDown)Descendants(dialog).Single(c=>c.Name=="weaponMultiZoomWheelThreshold");
   Check(!threshold.Enabled&&threshold.Value==4,"hybrid aim disables the wheel threshold but retains the stored value");
  }
  var toggle=settingsType.GetMethod("Clone",F).Invoke(raw,null);aimMode.SetValue(toggle,0,null);
  using(var dialog=openDialog(toggle)){
   var controls=Descendants(dialog).ToArray();
   var check=(CheckBox)controls.Single(c=>c.Name=="weapon-multi-zoom");
   var keyChoice=(ComboBox)controls.Single(c=>c.Name=="weaponMultiZoomKey");
   var warning=(Label)controls.Single(c=>c.Name=="weaponMultiZoomKeyWarning");
   var threshold=(NumericUpDown)controls.Single(c=>c.Name=="weaponMultiZoomWheelThreshold");
   Check(check.Enabled&&keyChoice.Enabled&&warning.Text.Length==0,"toggle aim enables the multi-level zoom controls");
   Check(threshold.Enabled&&threshold.Minimum==1&&threshold.Maximum==5&&threshold.Value==2,"wheel threshold is bounded to 1..5 with default 2");
   keyChoice.SelectedItem="G";
   Check(warning.Text.Length==0,"a valid zoom key clears the warning");
   threshold.Value=3;
   var result=settingsType.GetMethod("Clone",F).Invoke(toggle,null);dialog.GetType().GetMethod("CopyTo",F).Invoke(dialog,new[]{result});
   Check((int)zoomKey.GetValue(result,null)==(int)Keys.G,"dialog copies the chosen zoom key");
   Check((int)zoomKey.GetValue(toggle,null)==(int)Keys.V&&warning.Text.Length==0,"editing the zoom key does not mutate the source settings");
   Check((int)wheelThreshold.GetValue(result,null)==3,"dialog copies the chosen wheel threshold");
   Check((int)wheelThreshold.GetValue(toggle,null)==2,"editing the wheel threshold does not mutate the source settings");
  }
  var collision=settingsType.GetMethod("Clone",F).Invoke(raw,null);aimMode.SetValue(collision,0,null);thermalKey.SetValue(collision,86,null);
  using(var dialog=openDialog(collision)){
   var warning=(Label)Descendants(dialog).Single(c=>c.Name=="weaponMultiZoomKeyWarning");
   Check(warning.Text.Contains("热成像开关按键")||warning.Text.Contains("thermal toggle"),"a zoom key equal to the thermal toggle key fails open with a visible warning");
  }
  var keyEdit=settingsType.GetMethod("Clone",F).Invoke(raw,null);aimMode.SetValue(keyEdit,0,null);
  using(var dialog=openDialog(keyEdit)){
   var controls=Descendants(dialog).ToArray();
   var keyChoice=(ComboBox)controls.Single(c=>c.Name=="weaponMultiZoomKey");
   var threshold=(NumericUpDown)controls.Single(c=>c.Name=="weaponMultiZoomWheelThreshold");
   keyChoice.SelectedItem="G";
   threshold.Value=4;
   var defaultsButton=(Button)controls.Single(c=>c.Name=="weaponActionDefaults");
   typeof(Control).GetMethod("OnClick",F).Invoke(defaultsButton,new object[]{EventArgs.Empty});
   var result=settingsType.GetMethod("Clone",F).Invoke(keyEdit,null);dialog.GetType().GetMethod("CopyTo",F).Invoke(dialog,new[]{result});
   Check((int)zoomKey.GetValue(result,null)==86&&keyChoice.SelectedItem.ToString()=="V","dialog defaults restore the default V zoom key");
   Check((int)wheelThreshold.GetValue(result,null)==2&&threshold.Value==2,"dialog defaults restore the default wheel threshold");
  }
  var normalized=settingsType.GetMethod("Clone",F).Invoke(raw,null);
  foreach(string property in fixedProperties)settingsType.GetProperty(property,F).SetValue(normalized,true,null);
  settingsType.GetProperty("MouseFix",F).SetValue(normalized,1,null);
  var normalizedSnapshot=Snapshot(normalized);
  var moduleType=a.GetType("BF2Patcher.WeaponActionModule",true);
  var summary=moduleType.GetMethod("Summary",F,null,new[]{settingsType},null);
  string summaryText=(string)summary.Invoke(null,new[]{normalized});
  Check(summaryText.StartsWith("基础功能固定开启；",StringComparison.Ordinal)||summaryText.StartsWith("Core actions are always enabled;",StringComparison.Ordinal),"current settings report fixed capabilities without an upgrade marker");
  Check(summaryText.Contains("多级变焦不可用")||summaryText.Contains("Multi-level zoom is unavailable"),"hybrid summary explains that multi-level zoom is unavailable");
  for(int repeat=0;repeat<2;repeat++)using(var dialog=(Form)Activator.CreateInstance(a.GetType("BF2Patcher.WeaponActionsDialog",true),F,null,new[]{normalized},null)) {
   var controls=Descendants(dialog).ToArray();
   foreach(string key in fixedKeys){var label=controls.Single(c=>c.Name==key);Check(label is Label&&label.Text.EndsWith(" · 内置"),"dialog presents fixed capability as built-in "+key);}
   ((CheckBox)controls.Single(c=>c.Name=="sprint-fire")).Checked=false;
   ((NumericUpDown)controls.Single(c=>c.Name=="defaultSideCap")).Value=2.25M;
   if(repeat==0){
    var result=settingsType.GetMethod("Clone",F).Invoke(normalized,null);dialog.GetType().GetMethod("CopyTo",F).Invoke(dialog,new[]{result});
    Check(!(bool)settingsType.GetProperty("SprintFireEnabled",F).GetValue(result,null)&&(int)settingsType.GetProperty("DefaultSideMaxMagnificationPermille",F).GetValue(result,null)==2250,"copy retains explicit optional and side-parameter edits");
   }
   dialog.DialogResult=DialogResult.Cancel;dialog.Close();
   Check(Unchanged(normalized,normalizedSnapshot)&&Unchanged(raw,rawSnapshot),"cancel and repeated open preserve source settings");
  }
  Console.WriteLine("WEAPON_ACTION_DIALOG_CHECKS="+checks);Console.WriteLine("SCOPE: WEAPON ACTION DIALOG, FIXED CAPABILITIES AND DRAFT EDITS");return 0;
 }catch(Exception e){Console.Error.WriteLine(e);return 1;}}
}
