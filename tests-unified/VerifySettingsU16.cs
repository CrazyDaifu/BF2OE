using System;using System.IO;using System.Linq;using System.Reflection;using System.Collections.Generic;using System.Text;using System.Windows.Forms;using System.Web.Script.Serialization;
class VerifySettingsU16 {
 const BindingFlags F=BindingFlags.Public|BindingFlags.NonPublic|BindingFlags.Instance|BindingFlags.Static;
 static Assembly A;static int checks;static JavaScriptSerializer J=new JavaScriptSerializer{MaxJsonLength=8*1024*1024};
 static Type T(string n){return A.GetType("BF2Patcher."+n,true);}
 static object Call(string type,object target,string method,params object[] args){return T(type).GetMethods(F).Single(m=>m.Name==method&&m.GetParameters().Length==args.Length).Invoke(target,args);}
 static object Get(object s,string name){return s.GetType().GetProperty(name).GetValue(s,null);}
 static void Check(bool ok,string why){if(!ok)throw new Exception(why);checks++;}
 static bool FixedKey(string key){return (bool)Call("SettingsRegistry",null,"IsFixedFeature",key);}
 static void CheckCapabilityControl(Form dialog,string key,bool expected){
  var control=dialog.Controls.Find(key,true).Single();
  if(FixedKey(key))Check(expected&&control is Label&&!(control is CheckBox)&&control.Text.Contains("固定开启"),"fixed capability has read-only explanation, not an off checkbox: "+key);
  else Check(control is CheckBox&&((CheckBox)control).Checked==expected,"optional capability checkbox exact state: "+key);
 }
 static NumericUpDown Number(Form dialog,string name){return (NumericUpDown)T("WeaponActionsDialog").GetField(name,F).GetValue(dialog);}
 static void TestFixedWeaponActions(){
  var fresh=Activator.CreateInstance(T("Settings"));
  string[] features={"mcx-chamber","modern-reload","hold-reload-idle","equipment-lifecycle"};
  string[] properties={"McxChamberEnabled","ModernReload","HoldReloadIdle","EquipmentLifecycleEnabled"};
  const string holster="equipment-lifecycle.generic-holster.enabled";
  const string lens="lens-magnification-prototype.enabled";
  Check((bool)Get(fresh,"GenericHolsterEnabled")&&(bool)Get(fresh,"AdsReloadEnabled")&&
        (bool)Get(fresh,"LensMagnificationPrototypeEnabled"),"new defaults enable optional holster, ADS reload and lens component");
  var original=Saved(fresh);
  foreach(string feature in features)original[feature+".enabled"]=false;
  original["ads-reload.enabled"]=false;original[lens]=false;
  original["equipment-lifecycle.generic-holster.duration-ms"]=701;
  original["equipment-lifecycle.first-deploy-trigger-mode"]=0;
  var producer=new Dictionary<string,object>{{"productVersion","4.9.9"},{"runtimeAbi",137},{"runtimeBuildId",new string('0',64)},{"stockSha256",new string('0',64)},{"registrySha256",new string('0',64)},{"nativeProjectionSha256",new string('0',64)}};
  foreach(uint semantics in new[]{24u,25u}){
   var payload=new Dictionary<string,object>{{"family","BF2-1.5-x86"},{"producer",producer},{"settings",original}};
   var result=Call("SettingsRecord",null,"ReadPayload",Encoding.UTF8.GetBytes(J.Serialize(payload)),semantics);
   var recovered=result.GetType().GetMethod("Copy",F).Invoke(result,null);
   var report=result.GetType().GetField("Report",F).GetValue(result);
   var decisions=(IEnumerable<string>)report.GetType().GetProperty("FieldDecisions",F).GetValue(report,null);
   Check(properties.All(p=>(bool)Get(recovered,p))&&features.All(f=>decisions.Contains(f+".enabled:FORCED_REQUIRED_FEATURE")),"fixed old switches retain forced-on provenance at semantics "+semantics);
   Check((bool)Get(recovered,"GenericHolsterEnabled")== (semantics>=25u)&&
         decisions.Contains(holster+":DERIVED_LEGACY_DISABLED_LIFECYCLE")== (semantics<25u),"legacy master off preserves effective holster; current master flag cannot govern independent holster");
   Check(!(bool)Get(recovered,"AdsReloadEnabled")&&!(bool)Get(recovered,"LensMagnificationPrototypeEnabled")&&
         (int)Get(recovered,"GenericHolsterDurationMs")==701&&(int)Get(recovered,"FirstDeployTriggerMode")==0,"optional off and explicit action parameters survive split");
   using(var dialog=(Form)Activator.CreateInstance(T("WeaponActionsDialog"),F,null,new[]{recovered},null)){
    foreach(string feature in features)CheckCapabilityControl(dialog,feature,true);
    CheckCapabilityControl(dialog,"generic-holster",semantics>=25u);
    CheckCapabilityControl(dialog,"ads-reload",false);
   }
  }
  var workspaceKeys=(string[][])T("MainForm").GetField("WorkspaceFeatureKeys",F).GetValue(null);
  Check(workspaceKeys[0].SequenceEqual(new[]{"aim","weapon-actions","quick-grenade","quick-melee"}),"weapon workspace only shows the aggregate and independent rows");
  foreach(string key in features.Concat(new[]{"generic-holster","ads-reload"}))
   Check((string)Call("MainForm",null,"WorkspaceVisibleFeatureKey",key)=="weapon-actions","review can reach nested action "+key);
  Check((string)Call("MainForm",null,"WorkspaceVisibleFeatureKey","dynamic-crosshair")=="dynamic-crosshair","HUD keeps its independent crosshair row");
 }
 static void TestRequiredRadialGestures(){
  const string key="radial-gestures.enabled";
  var fresh=Activator.CreateInstance(T("Settings"));
  Check(FixedKey("radial-gestures"),"radial gestures is required sixth feature");
  Check((int)T("SettingsRegistry").GetField("SemanticRevision",F).GetValue(null)==25,"current settings use semantics25; required radial gesture policy retained");
  Put(fresh,"RadialGesturesEnabled",false);Put(fresh,"RadialGestureEnterPercent",7);Put(fresh,"RadialGestureExitPercent",31);Put(fresh,"RadialGestureOffsetXMm",123);
  Put(fresh,"AdsReloadEnabled",false);
  Check((bool)Call("CurrentDispatch",null,"Enabled","radial-gestures",fresh)&&(bool)Call("CurrentDispatch",null,"Enabled","presentation-shared",fresh),"fixed gesture and presentation hooks install regardless retired bit");
  Call("Settings",fresh,"Set","radial-gestures",false);Check((bool)Get(fresh,"RadialGesturesEnabled"),"Set false cannot disable required gesture");
  Put(fresh,"RadialGesturesEnabled",false);var words=(uint[])Call("SettingsRegistry",null,"ConfigWords",fresh);
  Check(words[86]==1&&words.Length==177&&words[1]==137,"required gesture normalizes existing slot344 in the appended layout");
  Check(!(bool)Get(fresh,"RadialGesturesEnabled")&&!(bool)Get(fresh,"AdsReloadEnabled"),"projection leaves raw state and optional ADS reload unchanged");
  var saved=Saved(fresh);saved[key]=false;
  var producer=new Dictionary<string,object>{{"productVersion","4.9.5"},{"runtimeAbi",131},{"runtimeBuildId",new string('0',64)},{"stockSha256",new string('0',64)},{"registrySha256",new string('0',64)},{"nativeProjectionSha256",new string('0',64)}};
  foreach(uint sem in new uint[]{1,18,19,20,21,65535}){
   var payload=new Dictionary<string,object>{{"family","BF2-1.5-x86"},{"producer",producer},{"settings",saved}};
   var result=Call("SettingsRecord",null,"ReadPayload",Encoding.UTF8.GetBytes(J.Serialize(payload)),sem);var restored=result.GetType().GetMethod("Copy",F).Invoke(result,null);
   var report=result.GetType().GetField("Report",F).GetValue(result);var decisions=(IEnumerable<string>)report.GetType().GetProperty("FieldDecisions",F).GetValue(report,null);
   Check((bool)Get(restored,"RadialGesturesEnabled")&&decisions.Contains(key+":FORCED_REQUIRED_FEATURE"),"saved gesture OFF gets required-feature provenance at semantics "+sem);
   Check((int)Get(restored,"RadialGestureEnterPercent")==7&&(int)Get(restored,"RadialGestureExitPercent")==31&&(int)Get(restored,"RadialGestureOffsetXMm")==123,"required gesture retains explicit parameters at semantics "+sem);
   Check(!(bool)Get(restored,"AdsReloadEnabled"),"required shared presentation does not enable optional ADS reload");
  }
  Check((int)Call("FeatureUiRows",null,"Index","radial-gestures")==31,"required gesture keeps canonical row31");
 }
 static void TestHudWidescreenMode(){
  const string key="hud-widescreen.mode",prop="HudWidescreenMode";
  var fresh=Activator.CreateInstance(T("Settings"));var property=T("Settings").GetProperty(prop);
  Check((int)Get(fresh,prop)==0,"HUD widescreen defaults to off");
  var saved=Saved(fresh);Check(saved.Count==189&&(int)saved[key]==0,"HUD default is recorded in the current stable payload");
  var producer=new Dictionary<string,object>{{"productVersion","4.9.5"},{"runtimeAbi",131},{"runtimeBuildId",new string('0',64)},{"stockSha256",new string('0',64)},{"registrySha256",new string('0',64)},{"nativeProjectionSha256",new string('0',64)}};
  Func<object> read=()=>{var payload=new Dictionary<string,object>{{"family","BF2-1.5-x86"},{"producer",producer},{"settings",saved}};var result=Call("SettingsRecord",null,"ReadPayload",Encoding.UTF8.GetBytes(J.Serialize(payload)),20u);return result.GetType().GetMethod("Copy",F).Invoke(result,null);};
  foreach(int mode in new[]{0,1,2}){
   saved[key]=mode;var recovered=read();Check((int)Get(recovered,prop)==mode,"HUD enum scalar roundtrip");
   Check((int)Saved(recovered)[key]==mode,"HUD save retains the explicit mode: "+mode);
   var words=(uint[])Call("SettingsRegistry",null,"ConfigWords",recovered);Check(words.Length==177&&words[1]==137&&words[165]==(uint)mode,"HUD append-only native projection");
   Check((bool)Call("CurrentDispatch",null,"Enabled","hud-widescreen",recovered)==(mode==1),"HUD canvas/projection dispatch remains mode1 only");
   Check((bool)Call("CurrentDispatch",null,"Enabled","hud-widescreen-reference",recovered)==(mode==1),"HUD finite creation/map dispatch remains mode1 only");
   Check((bool)Call("HudWidescreenReadiness",null,"CanSelect",mode),"defined HUD candidate mode accepted: "+mode);
   bool blocked=false;try{Call("HudWidescreenReadiness",null,"RequireSupported",recovered);}catch(TargetInvocationException e){blocked=e.InnerException is InvalidDataException;}
   Check(!blocked,"HUD readiness accepts defined mode; resource profile preflight remains separate: "+mode);
  }
  foreach(int unknown in new[]{-1,3}){
   Check(!(bool)Call("HudWidescreenReadiness",null,"CanSelect",unknown),"undefined HUD mode remains unselectable: "+unknown);
   property.SetValue(fresh,unknown,null);bool blocked=false;try{Call("HudWidescreenReadiness",null,"RequireSupported",fresh);}catch(TargetInvocationException e){blocked=e.InnerException is InvalidDataException;}
   Check(blocked,"HUD readiness still rejects undefined numeric mode: "+unknown);
  }
  property.SetValue(fresh,0,null);
  foreach(object bad in new object[]{-1,3,true,"1",null,0.5m}){saved[key]=bad;Check((int)Get(read(),prop)==0,"invalid HUD scalar falls back to off");}
  saved.Remove(key);Check((int)Get(read(),prop)==0,"missing legacy HUD key defaults to off");
  foreach(int mode in new[]{0,1,2})foreach(bool enabled in new[]{false,true}){
   property.SetValue(fresh,mode,null);Call("Settings",fresh,"Set","hud-widescreen",enabled);
   Check((int)Get(fresh,prop)==(enabled?2:0),"HUD toggle writes only off or unified mode: "+mode+"/"+enabled);
  }
  Check((int)Call("FeatureUiRows",null,"Index","hud-widescreen")==48,"HUD row is append-only index48");
  foreach(int mode in new[]{0,1,2})Check((int)Call("HudBackendResources",null,"UiChoice",mode)==(mode==0?0:1),"historical HUD scalar projects to On/Off: "+mode);
  Check((int)Call("HudBackendResources",null,"DraftMode",0)==0&&(int)Call("HudBackendResources",null,"DraftMode",1)==2,"HUD UI writes OFF or unified backend");
  Check(!(bool)Call("HudWidescreenReadiness",null,"CanSelectUi",2),"HUD UI has no legacy mode selector");
 }
 static void TestFirstDeployTriggerMode(){
  const string key="equipment-lifecycle.first-deploy-trigger-mode";
  const string prop="FirstDeployTriggerMode";
  var fresh=Activator.CreateInstance(T("Settings"));
  var property=T("Settings").GetProperty(prop);
  Check((int)Get(fresh,prop)==1,"first-deploy default includes soldier kit pickup");
  var words=(uint[])Call("SettingsRegistry",null,"ConfigWords",fresh);
  Check(words.Length==177&&words[1]==137&&words[158]==1,"CV130 retains appended first-deploy mode word");
  var saved=(Dictionary<string,object>)Call("SettingsRegistry",null,"ValuesForWrite",fresh);
  Check(saved.Count==189&&(int)saved[key]==1,"188 keys plus compatibility metadata include mode");
  var producer=new Dictionary<string,object>{{"productVersion","4.9.0"},{"runtimeAbi",129},{"runtimeBuildId",new string('0',64)},{"stockSha256",new string('0',64)},{"registrySha256",new string('0',64)},{"nativeProjectionSha256",new string('0',64)}};
  Func<object> read=()=>{var payload=new Dictionary<string,object>{{"family","BF2-1.5-x86"},{"producer",producer},{"settings",saved}};var result=Call("SettingsRecord",null,"ReadPayload",Encoding.UTF8.GetBytes(J.Serialize(payload)),19u);return result.GetType().GetMethod("Copy",F).Invoke(result,null);};
  foreach(int mode in new[]{0,1}){
   saved[key]=mode;var recovered=read();Check((int)Get(recovered,prop)==mode,"CV126 explicit mode roundtrip");
   var rewritten=(Dictionary<string,object>)Call("SettingsRegistry",null,"ValuesForWrite",recovered);
   Check((int)rewritten[key]==mode&&((uint[])Call("SettingsRegistry",null,"ConfigWords",recovered))[158]==(uint)mode,"current save/native word retains exact mode");
  }
  foreach(object bad in new object[]{-1,2,true,"0",null,0.5m}){saved[key]=bad;Check((int)Get(read(),prop)==1,"invalid first-deploy scalar defaults to one");}
  saved.Remove(key);Check((int)Get(read(),prop)==1,"missing first-deploy key defaults to one");
  foreach(int bad in new[]{-1,2}){
   property.SetValue(fresh,bad,null);bool rejected=false;
   try{Call("Settings",fresh,"Validate");}catch(TargetInvocationException e){rejected=e.InnerException is InvalidDataException;}
   Check(rejected,"invalid first-deploy write draft is rejected");
  }
  property.SetValue(fresh,0,null);
  var cloned=Call("Settings",fresh,"Clone");Check((int)Get(cloned,prop)==0,"Clone preserves explicit mode zero");
  property.SetValue(cloned,1,null);Check((int)Get(fresh,prop)==0&&!(bool)Call("SettingsRegistry",null,"Equal",fresh,cloned),"mode-only equality detects pending change");
  foreach(int cv in new[]{0,120,124,125,126,127}){
   var value=Activator.CreateInstance(T("Settings"));property.SetValue(value,0,null);
   T("Settings").GetProperty("GenericHolsterDurationMs").SetValue(value,701,null);
   T("Settings").GetProperty("DefaultSideHorizontalMm").SetValue(value,-32,null);
   var before=(Dictionary<string,object>)Call("SettingsRegistry",null,"Values",value);
   var provenance=new Dictionary<string,string>();
   Call("SettingsRegistry",null,"InitializeU16FirstDeployTriggerMode",value,provenance,cv);
   var after=(Dictionary<string,object>)Call("SettingsRegistry",null,"Values",value);
   Check((int)Get(value,prop)==(cv<126?1:0),"bounded U16 initializer mode");
   Check(before.Where(pair=>pair.Key!=key).All(pair=>Object.Equals(pair.Value,after[pair.Key])),"U16 initializer changes no old fields");
   Check(cv<126?provenance.Count==1&&provenance[key]=="DEFAULTED_U16_FIRST_DEPLOY_TRIGGER_MODE":provenance.Count==0,"U16 initializer bounded provenance");
  }
  saved=(Dictionary<string,object>)Call("SettingsRegistry",null,"ValuesForWrite",Activator.CreateInstance(T("Settings")));
  saved[key]=0;saved["equipment-lifecycle.enabled"]=false;saved["equipment-lifecycle.generic-holster.enabled"]=false;
  saved["equipment-lifecycle.generic-holster.duration-ms"]=701;saved["equipment-lifecycle.generic-holster.pitch-millidegrees"]=-12300;
  saved["equipment-lifecycle.generic-holster.ads-roll-millidegrees"]=12400;saved["equipment-lifecycle.generic-holster.screen-roll-millidegrees"]=-4500;
  saved["equipment-lifecycle.generic-holster.lowering-mm"]=432;saved["equipment-lifecycle.generic-holster.retreat-mm"]=123;
  saved["equipment-lifecycle.generic-holster.rotation-lead-percent"]=38;saved["equipment-lifecycle.generic-holster.lowering-exponent"]=4;saved["equipment-lifecycle.generic-holster.retreat-exponent"]=5;
  saved["aim-mode-switch.default-lowering-mm"]=77;saved["aim-mode-switch.default-horizontal-mm"]=-32;
  saved["aim-mode-switch.default-roll-millidegrees"]=-7000;saved["aim-mode-switch.default-max-magnification-permille"]=2300;
  saved["handheld-ammo.counting-mode"]=0;saved["chamber.capacity-threshold"]=77;
  foreach(int cv in new[]{125,126}){
   producer["runtimeAbi"]=cv;var recovered=read();var values=(Dictionary<string,object>)Call("SettingsRegistry",null,"ValuesForWrite",recovered);
   Check((int)Get(recovered,prop)==(cv==125?1:0),"stable reader old-only initialization or current explicit zero");
   Check(saved.Where(pair=>pair.Key!=key&&pair.Key!="equipment-lifecycle.generic-holster.enabled"&&pair.Key!="equipment-lifecycle.enabled").All(pair=>Object.Equals(pair.Value,values[pair.Key]))&&!(bool)Get(recovered,"GenericHolsterEnabled")&&(bool)Get(recovered,"EquipmentLifecycleEnabled"),"older disabled lifecycle keeps holster off and preserves custom parameters while first deploy becomes required");
  }
  var keys=(string[])T("WeaponActionModule").GetProperty("Keys",F).GetValue(null,null);
  Check(keys.Length==20&&keys.Contains("generic-holster")&&!keys.Contains(key),"holster now has its own capability; trigger scope remains a parameter");
  foreach(bool enabled in new[]{true,false}){Call("WeaponActionModule",null,"SetAll",fresh,enabled);Check((int)Get(fresh,prop)==0,"all actions toggles retain explicit zero");}
  using(var dialog=(Form)Activator.CreateInstance(T("WeaponActionsDialog"),F,null,new[]{fresh},null)){
   var selector=(ComboBox)dialog.Controls.Find("firstDeployTriggerMode",true).Single();
   Check(selector.Items.Count==2&&selector.DropDownStyle==ComboBoxStyle.DropDownList&&selector.SelectedIndex==0,"actual first-deploy selector reload");
   Check(selector.Items[0].ToString().Contains("仅出生部署")&&selector.Items[1].ToString().Contains("捡起兵种装备")&&selector.Items[1].ToString().Contains("默认"),"actual first-deploy labels distinguish spawn/kit pickup");
   Check(selector.Parent.Parent.Controls.Find("equipment-lifecycle",false).Length==1,"selector is inside existing lifecycle capability");
   CheckCapabilityControl(dialog,"equipment-lifecycle",true);
   var holster=(CheckBox)dialog.Controls.Find("generic-holster",true).Single();
   holster.Checked=false;Check(selector.SelectedIndex==0,"disabling holster retains the independent first-deploy scope");
   foreach(int mode in new[]{1,0,1,0}){selector.SelectedIndex=mode;Call("WeaponActionsDialog",dialog,"CopyTo",fresh);Check((int)Get(fresh,prop)==mode,"repeated actual selector changes CopyTo exact mode");}
   var reset=(Button)dialog.Controls.Find("weaponActionDefaults",true).Single();
   typeof(Button).GetMethod("OnClick",BindingFlags.Instance|BindingFlags.NonPublic).Invoke(reset,new object[]{EventArgs.Empty});
   Check(selector.SelectedIndex==1&&(int)Get(fresh,prop)==0,"actual first-deploy defaults button edits only dialog draft");
   Call("WeaponActionsDialog",dialog,"CopyTo",fresh);Check((int)Get(fresh,prop)==1,"actual first-deploy defaults button CopyTo");
  }
  property.SetValue(fresh,0,null);
  using(var dialog=(Form)Activator.CreateInstance(T("WeaponActionsDialog"),F,null,new[]{fresh},null)){
   var selector=(ComboBox)dialog.Controls.Find("firstDeployTriggerMode",true).Single();selector.SelectedIndex=1;dialog.DialogResult=DialogResult.Cancel;
  }
  Check((int)Get(fresh,prop)==0,"canceled dialog leaves original mode untouched");
  Call("WeaponActionModule",null,"ResetDefaults",fresh);Check((int)Get(fresh,prop)==1,"module reset restores first-deploy mode one");
 }
 static void TestThermalAppearance(){
  var keys=new[]{"lens.thermal-palette","lens.thermal-contrast-percent","lens.thermal-strength-percent","lens.thermal-detail-percent"};
  var defaults=new uint[]{2,100,100,35};
  var source=Activator.CreateInstance(T("Settings"));
  Func<object,uint[]> style=settings=>((uint[])Call("SettingsRegistry",null,"ConfigWords",settings)).Skip(170).Take(4).ToArray();
  Check(style(source).SequenceEqual(defaults),"thermal appearance defaults are appended to Config");
  var saved=Saved(source);
  foreach(var key in keys)saved.Remove(key);
  var producer=new Dictionary<string,object>{{"productVersion","4.9.9"},{"runtimeAbi",134},{"runtimeBuildId",new string('0',64)},{"stockSha256",new string('0',64)},{"registrySha256",new string('0',64)},{"nativeProjectionSha256",new string('0',64)}};
  Func<object> read=()=>{
   var payload=new Dictionary<string,object>{{"family","BF2-1.5-x86"},{"producer",producer},{"settings",saved}};
   var result=Call("SettingsRecord",null,"ReadPayload",Encoding.UTF8.GetBytes(J.Serialize(payload)),23u);
   return result.GetType().GetMethod("Copy",F).Invoke(result,null);
  };
  Check(style(read()).SequenceEqual(defaults),"CV134 payload missing thermal keys receives defaults");
  foreach(int abi in new[]{135,136}){
   producer["runtimeAbi"]=abi;
   Check(style(read()).SequenceEqual(defaults),"missing thermal fields use iron bow at CV"+abi);
   foreach(int paletteIndex in new[]{0,1,2}){
    saved[keys[0]]=paletteIndex;var recovered=read();
    Check(style(recovered)[0]==(uint)paletteIndex&&(int)Saved(recovered)[keys[0]]==paletteIndex,
     "saved thermal palette survives migration and serialization at CV"+abi+": "+paletteIndex);
   }
   saved.Remove(keys[0]);
  }
  var customized=new uint[]{0,130,65,0};
  for(int i=0;i<keys.Length;i++)saved[keys[i]]=(int)customized[i];
  producer["runtimeAbi"]=135;
  var draft=read();
  Check(style(draft).SequenceEqual(customized),"thermal colors and explicit zero detail survive a payload round trip");
  saved[keys[0]]=3;saved[keys[1]]=49;saved[keys[2]]=151;saved[keys[3]]=-1;
  Check(style(read()).SequenceEqual(defaults),"invalid thermal values recover field defaults");
  var pending=Activator.CreateInstance(T("Settings"));
  Put(pending,"LensMagnificationPrototypeEnabled",true);
  Call("Settings",pending,"CopyLensParameters",draft);
  Check((bool)Get(pending,"LensMagnificationPrototypeEnabled")&&style(pending).SequenceEqual(customized),
   "copying lens parameters preserves the independent master choice");
  Check((bool)Call("Settings",pending,"LensParametersEqual",draft)&&!(bool)Call("Settings",pending,"LensParametersEqual",source),
   "thermal-only edit is detected as pending regardless of master choice");
  Put(pending,"LensMagnificationPermille",2300);
  using(var dialog=(Form)Activator.CreateInstance(T("LensThermalSettingsDialog"),F,null,new[]{draft},null)){
   var palette=(ComboBox)dialog.Controls.Find("lensThermalPalette",true).Single();
   var contrast=(NumericUpDown)dialog.Controls.Find("lensThermalContrast",true).Single();
   var strength=(NumericUpDown)dialog.Controls.Find("lensThermalStrength",true).Single();
   var detail=(NumericUpDown)dialog.Controls.Find("lensThermalDetail",true).Single();
   Check(palette.Items.Cast<string>().SequenceEqual(new[]{"白热","黑热","铁红"})&&palette.SelectedIndex==0&&palette.Enabled,
    "dialog exposes color presets even when master is off");
   Check(contrast.Value==130&&strength.Value==65&&detail.Value==0&&contrast.Enabled&&strength.Enabled&&detail.Enabled,
    "dialog restores valid saved values");
   Check(dialog.Text=="镜内效果-热成像"&&dialog.Controls.Find("lensMagnification",true).Length==0,
    "thermal appearance uses its own dialog");
   palette.SelectedIndex=1;contrast.Value=50;strength.Value=150;detail.Value=100;
   Check(style(draft).SequenceEqual(customized),"editing the dialog cannot mutate the caller before confirmation");
   Call("LensThermalSettingsDialog",dialog,"CopyTo",pending);
   Check(style(pending).SequenceEqual(new uint[]{1,50,150,100}),"confirmed controls copy exact appearance choices");
   Check(((string)T("LensThermalSettingsDialog").GetField("DefaultAppearanceHint",F).GetValue(null)).StartsWith("默认铁红"),
    "thermal help describes the actual iron-bow default");
   var reset=dialog.Controls.Find("lensThermalDefaults",true).Single();
   typeof(Control).GetMethod("OnClick",F).Invoke(reset,new object[]{EventArgs.Empty});
   Check(palette.SelectedIndex==2,"thermal reset selects iron bow in the dialog");
   Call("LensThermalSettingsDialog",dialog,"CopyTo",pending);
   Check(style(pending).SequenceEqual(defaults)&&(int)Get(pending,"LensMagnificationPermille")==2300,
    "thermal reset restores thermal defaults while keeping magnification");
  }
  Call("Settings",pending,"CopyLensParameters",draft);
  Put(pending,"LensMagnificationPermille",2300);
  using(var dialog=(Form)Activator.CreateInstance(T("LensSettingsDialog"),F,null,new[]{pending,(object)false},null)){
   Check(dialog.Text=="镜内效果-放大"&&dialog.Controls.Find("lensThermalPalette",true).Length==0,
    "magnification uses its own dialog");
   Check(!dialog.Controls.Find("lensMagnification",true).Single().Enabled&&
    dialog.Controls.Find("lensDisableModPostProcessZoom",true).Length==0,
    "magnification honors component readiness and leaves the mod post-process override to region settings");
   var reset=dialog.Controls.Find("lensDefaults",true).Single();
   typeof(Control).GetMethod("OnClick",F).Invoke(reset,new object[]{EventArgs.Empty});
   Check((int)Get(pending,"LensMagnificationPermille")==2300,"magnification reset updates only local controls");
   Call("LensSettingsDialog",dialog,"CopyTo",pending);
   Check((int)Get(pending,"LensMagnificationPermille")==1500&&style(pending).SequenceEqual(customized),
    "magnification reset restores magnification defaults while keeping thermal appearance");
  }
 }
 static void TestLensRegionRecognition(){
  const string recognition="lens.region-recognition-enabled",clip="lens.ads-reticle-clip-enabled";
  var fresh=Activator.CreateInstance(T("Settings"));
  Func<object,uint[]> words=settings=>(uint[])Call("SettingsRegistry",null,"ConfigWords",settings);
  Check(words(fresh).Skip(174).Take(2).SequenceEqual(new uint[]{1,1}),"CV136 appends default-enabled lens region and ADS reticle clipping");
  var saved=Saved(fresh);saved.Remove(recognition);saved.Remove(clip);
  var producer=new Dictionary<string,object>{{"productVersion","4.9.9"},{"runtimeAbi",135},{"runtimeBuildId",new string('0',64)},{"stockSha256",new string('0',64)},{"registrySha256",new string('0',64)},{"nativeProjectionSha256",new string('0',64)}};
  Func<uint,object> read=semantic=>{
   var payload=new Dictionary<string,object>{{"family","BF2-1.5-x86"},{"producer",producer},{"settings",saved}};
   var result=Call("SettingsRecord",null,"ReadPayload",Encoding.UTF8.GetBytes(J.Serialize(payload)),semantic);
   return result.GetType().GetMethod("Copy",F).Invoke(result,null);
  };
  Check(words(read(23u)).Skip(174).Take(2).SequenceEqual(new uint[]{1,1}),"CV135 absent lens switches migrate to enabled");
  saved[recognition]=false;saved[clip]=false;producer["runtimeAbi"]=136;
  var draft=read(24u);
  Check(words(draft).Skip(174).Take(2).SequenceEqual(new uint[]{0,0}),"CV136 explicit OFF settings survive roundtrip");
  Put(draft,"LensMagnificationPrototypeEnabled",true);
  Put(draft,"AdsReloadEnabled",false);
  Put(draft,"InfantrySwimEnabled",true);
  Check((bool)T("Settings").GetProperty("LensComponentRequired",F).GetValue(draft,null),
   "swimming keeps the shared component with recognition OFF");
  Put(draft,"InfantrySwimEnabled",false);
  Check(!(bool)T("Settings").GetProperty("LensComponentRequired",F).GetValue(draft,null),
   "all three shared-component consumers OFF bypass the component");
  Put(draft,"AdsReloadEnabled",true);
  Check((bool)T("Settings").GetProperty("LensComponentRequired",F).GetValue(draft,null),
   "ADS reload keeps sight detection available with lens recognition and swimming off");
  Put(draft,"AdsReloadEnabled",false);
  var thermalOnly=Activator.CreateInstance(T("Settings"));
  Put(thermalOnly,"InfantrySwimEnabled",false);
  Put(thermalOnly,"LensMagnificationPrototypeEnabled",false);
  Put(thermalOnly,"LensAdsReticleClipEnabled",false);
  Check((bool)T("Settings").GetProperty("LensComponentRequired",F).GetValue(thermalOnly,null),
   "recognition keeps the shared component available for per-weapon thermal alone");
  using(var dialog=(Form)Activator.CreateInstance(T("LensRegionSettingsDialog"),F,null,new[]{draft},null)){
   var option=(CheckBox)dialog.Controls.Find("lensAdsReticleClip",true).Single();
   Check(!option.Checked&&dialog.Controls.Find("lensDisableModPostProcessZoom",true).Single().Enabled,
    "recognition dialog owns reticle clipping and mod post-process settings");
   typeof(Control).GetMethod("OnClick",F).Invoke(dialog.Controls.Find("lensRegionDefaults",true).Single(),new object[]{EventArgs.Empty});
   Call("LensRegionSettingsDialog",dialog,"CopyTo",draft);
   Check(option.Checked&&(bool)Get(draft,"LensAdsReticleClipEnabled")&&!(bool)Get(draft,"LensRegionRecognitionEnabled"),
    "region dialog defaults restore clipping without touching the master switch");
  }
 }
 static void Put(object value,string name,object data){T("Settings").GetProperty(name).SetValue(value,data,null);}
 static Dictionary<string,object> Saved(object value){return (Dictionary<string,object>)Call("SettingsRegistry",null,"ValuesForWrite",value);}
 static void TestFastReloadReuseSpeed(){
  const string key="modern-reload.fast-reuse-percent", property="FastReloadReusePercent";
  var fresh=Activator.CreateInstance(T("Settings"));
  Func<object,uint[]> words=settings=>(uint[])Call("SettingsRegistry",null,"ConfigWords",settings);
  Check((int)Get(fresh,property)==150&&words(fresh)[176]==150,"fast reload reuse defaults to 1.5x in settings and Config");
  var saved=Saved(fresh);saved.Remove(key);saved["modern-reload.enabled"]=false;
  var producer=new Dictionary<string,object>{{"productVersion","4.9.9"},{"runtimeAbi",136},{"runtimeBuildId",new string('0',64)},{"stockSha256",new string('0',64)},{"registrySha256",new string('0',64)},{"nativeProjectionSha256",new string('0',64)}};
  Func<object> read=()=>{
   var payload=new Dictionary<string,object>{{"family","BF2-1.5-x86"},{"producer",producer},{"settings",saved}};
   var result=Call("SettingsRecord",null,"ReadPayload",Encoding.UTF8.GetBytes(J.Serialize(payload)),24u);
   return result.GetType().GetMethod("Copy",F).Invoke(result,null);
  };
  var migrated=read();
  Check((int)Get(migrated,property)==150&&(bool)Get(migrated,"ModernReload"),"CV136 forces the reload switch on and recovers the missing reuse speed");
  producer["runtimeAbi"]=137;
  foreach(int speed in new[]{100,151,300}){
   saved[key]=speed;var restored=read();
   Check((int)Saved(restored)[key]==speed&&words(restored)[176]==(uint)speed&&(bool)Get(restored,"ModernReload"),
    "reuse speed survives a stable settings round trip with modern reload fixed on");
  }
  foreach(object invalid in new object[]{99,301,true,"150"}){
   saved[key]=invalid;Check(words(read())[176]==150,"invalid reuse speed restores the 1.5x default");
  }
 }
 static void TestU17WeaponActionGrouping(){
  var keys=(string[])T("WeaponActionModule").GetProperty("Keys",F).GetValue(null,null);
  string[] added={"fine-rpm","crawl","ads-mouse"};
  var optional=keys.Where(key=>!FixedKey(key)).ToArray();
  Check(keys.Length==20&&keys.Distinct().Count()==20&&added.All(keys.Contains),"weapon actions has 20 unique capabilities including independent holster");
  var fresh=Activator.CreateInstance(T("Settings"));
  foreach(string key in keys)Check((bool)Call("WeaponActionModule",null,"Enabled",fresh,key)==(key!="ads-fov-timing"),"U17 defaults retain all on except ADS delayed FOV: "+key);
  Check((int)Call("WeaponActionModule",null,"Choice",fresh)==1&&((string)Call("WeaponActionModule",null,"Summary",fresh)).Contains((optional.Length-1)+" / "+optional.Length),"U17 initial aggregate counts only optional gates");
  var source=Call("Settings",fresh,"Clone");
  Put(source,"AdsMousePercent",137);Put(source,"CrawlMode",2);Put(source,"SlideDurationMs",1700);
  for(int i=1;i<=8;i++)Call("Settings",source,"SetCrawlSlot",i,i%3);
  var parameterValues=Saved(source).Where(x=>x.Key=="ads-mouse.percent"||x.Key.StartsWith("crawl.")&&x.Key!="crawl.enabled").ToDictionary(x=>x.Key,x=>x.Value);
  foreach(bool enabled in new[]{false,true,false,true}){
   Call("WeaponActionModule",null,"SetAll",source,enabled);
   Check((int)Call("WeaponActionModule",null,"Choice",source)==(enabled?2:0),"U17 repeated all-on/off has exact aggregate choice");
   Check(added.All(key=>(bool)Call("WeaponActionModule",null,"Enabled",source,key)==(FixedKey(key)||enabled)),"U17 all-on/off preserves fixed and toggles every optional newly grouped gate");
   var now=Saved(source);Check(parameterValues.All(pair=>Object.Equals(pair.Value,now[pair.Key])),"U17 all-on/off retains mouse scale and all nine crawl parameters");
  }
  var producer=new Dictionary<string,object>{{"productVersion","4.9.0"},{"runtimeAbi",129},{"runtimeBuildId",new string('0',64)},{"stockSha256",new string('0',64)},{"registrySha256",new string('0',64)},{"nativeProjectionSha256",new string('0',64)}};
  foreach(int mask in Enumerable.Range(0,8)){
   Call("WeaponActionModule",null,"SetAll",source,false);
   for(int i=0;i<added.Length;i++)Call("Settings",source,"Set",added[i],(mask&(1<<i))!=0);
   int count=optional.Count(key=>(bool)Call("WeaponActionModule",null,"Enabled",source,key));
   Check((int)Call("WeaponActionModule",null,"Choice",source)==(count==0?0:1),"U17 every combination counts optional gates without disabling fixed fine RPM");
   Check(count==0?((string)Call("WeaponActionModule",null,"Summary",source)).Contains("可选动作全关"):((string)Call("WeaponActionModule",null,"Summary",source)).Contains(count+" / "+optional.Length),"U17 each combination has exact enabled summary");
   var saved=Saved(source);var payload=new Dictionary<string,object>{{"family","BF2-1.5-x86"},{"producer",producer},{"settings",saved}};
   var result=Call("SettingsRecord",null,"ReadPayload",Encoding.UTF8.GetBytes(J.Serialize(payload)),19u);
   var recovered=result.GetType().GetMethod("Copy",F).Invoke(result,null);var after=Saved(recovered);
   Check(saved.Count==189&&saved.All(pair=>Object.Equals(pair.Value,after[pair.Key])),"U17 current payload reload preserves every value including independent off and custom parameters");
  }
  var beforeDialog=Saved(source);var output=Call("Settings",source,"Clone");
  using(var dialog=(Form)Activator.CreateInstance(T("WeaponActionsDialog"),F,null,new[]{source},null)){
   foreach(string key in added)CheckCapabilityControl(dialog,key,(bool)Call("WeaponActionModule",null,"Enabled",source,key));
   var mouse=Number(dialog,"adsMouseSensitivity");
   Check(mouse.Minimum==.25m&&mouse.Maximum==2m&&mouse.DecimalPlaces==2&&mouse.Value==1.37m,"U17 actual mouse scale bounds and exact custom reload");
   Check(mouse.Parent.Parent.Controls.Find("ads-mouse",false).Length==1,"U17 mouse scale belongs to its capability");
   var crawlButton=(Button)dialog.Controls.Find("crawlParameters",true).Single();
   Check(crawlButton.Parent.Controls.Find("crawl",false).Length==1,"U17 nested crawl entry belongs to its capability");
   var draft=T("WeaponActionsDialog").GetField("draft",F).GetValue(dialog);
   var crawlBefore=Saved(draft);
   using(var child=(Form)Activator.CreateInstance(T("CrawlParameterDialog"),F,null,new[]{draft},null)){
    var mode=(ComboBox)T("CrawlParameterDialog").GetField("mode",F).GetValue(child);
    var slots=(ComboBox[])T("CrawlParameterDialog").GetField("slots",F).GetValue(child);
    Check(mode.SelectedIndex==1&&slots.Select((box,i)=>box.SelectedIndex==(i+1)%3).All(x=>x),"U17 nested crawl reload keeps mode and all eight slots");
    mode.SelectedIndex=0;for(int i=0;i<8;i++)slots[i].SelectedIndex=(i+2)%3;
    child.DialogResult=DialogResult.Cancel;
   }
   Check(crawlBefore.All(pair=>Object.Equals(pair.Value,Saved(draft)[pair.Key])),"U17 canceled crawl editor does not mutate parent draft");
   using(var child=(Form)Activator.CreateInstance(T("CrawlParameterDialog"),F,null,new[]{draft},null)){
    var mode=(ComboBox)T("CrawlParameterDialog").GetField("mode",F).GetValue(child);
    var slots=(ComboBox[])T("CrawlParameterDialog").GetField("slots",F).GetValue(child);
    mode.SelectedIndex=0;for(int i=0;i<8;i++)slots[i].SelectedIndex=(i+2)%3;
    Call("CrawlParameterDialog",child,"CopyTo",draft);
   }
   Check(beforeDialog.All(pair=>Object.Equals(pair.Value,Saved(source)[pair.Key])),"U17 confirmed child changes remain isolated until parent OK");
   foreach(int percent in new[]{25,137,200,137}){
    mouse.Value=percent/100m;Call("WeaponActionsDialog",dialog,"CopyTo",output);
    Check((int)Get(output,"AdsMousePercent")==percent&&(int)Get(output,"CrawlMode")==1&&Enumerable.Range(1,8).All(i=>(int)Call("Settings",output,"CrawlSlot",i)==(i+1)%3),"U17 repeated CopyTo retains exact mouse and child crawl edits");
   }
   foreach(string key in added.Where(key=>!FixedKey(key)))((CheckBox)dialog.Controls.Find(key,true).Single()).Checked=false;
   Call("WeaponActionsDialog",dialog,"CopyTo",output);
   Check(added.All(key=>(bool)Call("WeaponActionModule",null,"Enabled",output,key)==FixedKey(key))&&(int)Get(output,"AdsMousePercent")==137&&(int)Get(output,"CrawlMode")==1,"U17 capability disable retains edited parameters");
   Check((int)Get(output,"SlideDurationMs")==1700,"U17 copying group preserves unrelated movement settings");
   var reset=(Button)dialog.Controls.Find("weaponActionDefaults",true).Single();
   typeof(Button).GetMethod("OnClick",BindingFlags.Instance|BindingFlags.NonPublic).Invoke(reset,new object[]{EventArgs.Empty});
   Check(mouse.Value==1m,"U17 actual reset refreshes mouse control");foreach(string key in keys)CheckCapabilityControl(dialog,key,key!="ads-fov-timing");
   using(var child=(Form)Activator.CreateInstance(T("CrawlParameterDialog"),F,null,new[]{draft},null)){
    var mode=(ComboBox)T("CrawlParameterDialog").GetField("mode",F).GetValue(child);
    var slots=(ComboBox[])T("CrawlParameterDialog").GetField("slots",F).GetValue(child);
    Check(mode.SelectedIndex==0&&slots.Select((box,i)=>box.SelectedIndex==(int)Call("Settings",fresh,"CrawlSlot",i+1)).All(x=>x),"U17 reopening child after reset shows default crawl mode and slots");
   }
   Call("WeaponActionsDialog",dialog,"CopyTo",output);
   Check((bool)Call("Settings",null,"CrawlParametersEqual",output,fresh)&&(int)Get(output,"AdsMousePercent")==100&&(int)Get(output,"SlideDurationMs")==1700,"U17 actual reset CopyTo defaults only group parameters");
   dialog.DialogResult=DialogResult.Cancel;
  }
  Check(beforeDialog.All(pair=>Object.Equals(pair.Value,Saved(source)[pair.Key])),"U17 canceled parent after edits and reset leaves original untouched");
  Call("WeaponActionModule",null,"ResetDefaults",source);
  Check(keys.All(key=>(bool)Call("WeaponActionModule",null,"Enabled",source,key)==(key!="ads-fov-timing"))&&(bool)Call("Settings",null,"CrawlParametersEqual",source,fresh)&&(int)Get(source,"AdsMousePercent")==100&&(int)Get(source,"SlideDurationMs")==1700,"U17 module reset respects group defaults and unrelated values");
 }
 static void TestCanonicalActionRows(){
  var keys=(string[])T("WeaponActionModule").GetProperty("Keys",F).GetValue(null,null);
  var rows=(Array)T("FeatureUiRows").GetField("All",F).GetValue(null);
  Check(rows.Length>50,"independent holster and later rows are present");
  foreach(var pair in new Dictionary<string,int>{{"weapon-actions",15},{"bot-affinity",26},{"real-equipment-drop",27},{"crawl",30},{"radial-gestures",31},{"custom-kit",32},{"dynamic-crosshair",43},{"force-recoil-return",44},{"sprint-fire",45},{"jump-fire",46},{"persistent-weapon-crosshair",47},{"hud-widescreen",48},{"smoke",49},{"generic-holster",50}})
   Check((int)Call("FeatureUiRows",null,"Index",pair.Key)==pair.Value,"canonical append-only index: "+pair.Key);
  foreach(string key in keys)Check((int)Call("FeatureUiRows",null,"Index",key)>=0,"every aggregated capability has a backing canonical row: "+key);
 }
 static void TestSideDirectionLimit(){
  const string gateKey="aim-mode-switch.default-direction-limit-enabled",angleKey="aim-mode-switch.default-direction-limit-millidegrees";
  const string gateProp="DefaultSideDirectionLimitEnabled",angleProp="DefaultSideDirectionLimitMilliDegrees";
  var fresh=Activator.CreateInstance(T("Settings"));
  Check((bool)Get(fresh,gateProp)&&(int)Get(fresh,angleProp)==4000,"SideSmooth new defaults on and 4 degrees");
  var words=(uint[])Call("SettingsRegistry",null,"ConfigWords",fresh);
  Check(words.Length==177&&words[1]==137&&words[159]==1&&words[160]==4000,"SideSmooth retained direction words in CV130");
  var saved=Saved(fresh);Check(saved.Count==189,"SideSmooth 188 canonical keys plus compatibility metadata");
  var producer=new Dictionary<string,object>{{"productVersion","4.9.3"},{"runtimeAbi",129},{"runtimeBuildId",new string('0',64)},{"stockSha256",new string('0',64)},{"registrySha256",new string('0',64)},{"nativeProjectionSha256",new string('0',64)}};
  Func<object> read=()=>{var payload=new Dictionary<string,object>{{"family","BF2-1.5-x86"},{"producer",producer},{"settings",saved}};var result=Call("SettingsRecord",null,"ReadPayload",Encoding.UTF8.GetBytes(J.Serialize(payload)),19u);return result.GetType().GetMethod("Copy",F).Invoke(result,null);};
  saved["aim-mode-switch.default-horizontal-mm"]=-67;saved["aim-mode-switch.default-lowering-mm"]=83;
  saved["equipment-lifecycle.first-deploy-trigger-mode"]=0;saved["equipment-lifecycle.generic-holster.duration-ms"]=701;
  foreach(bool enabled in new[]{false,true})foreach(int angle in new[]{500,600,4000,7600,15000}){
   saved[gateKey]=enabled;saved[angleKey]=angle;var result=read();
   Check((bool)Get(result,gateProp)==enabled&&(int)Get(result,angleProp)==angle,"SideSmooth exact enabled/disabled angle payload roundtrip");
   words=(uint[])Call("SettingsRegistry",null,"ConfigWords",result);Check(words[159]==(enabled?1u:0u)&&words[160]==(uint)angle,"SideSmooth exact native projection");
   Check(saved.All(pair=>Object.Equals(pair.Value,Saved(result)[pair.Key])),"SideSmooth read preserves every existing setting");
  }
  foreach(object bad in new object[]{0,499,501,15001,15100,-100,true,"4000",null,4.5m}){saved[angleKey]=bad;Check((int)Get(read(),angleProp)==4000,"SideSmooth invalid angle defaults only new scalar");}
  saved[angleKey]=7600;
  foreach(object bad in new object[]{0,1,"true",null,1.5m}){saved[gateKey]=bad;var result=read();Check((bool)Get(result,gateProp)&&(int)Get(result,angleProp)==7600,"SideSmooth invalid gate defaults without resetting angle");}
  saved.Remove(gateKey);saved.Remove(angleKey);var missing=read();
  Check((bool)Get(missing,gateProp)&&(int)Get(missing,angleProp)==4000,"SideSmooth missing fields initialize new defaults");
  Check(saved.All(pair=>Object.Equals(pair.Value,Saved(missing)[pair.Key])),"SideSmooth missing-field read does not reset existing values");
  foreach(int bad in new[]{0,499,501,15001}){
   Put(fresh,angleProp,bad);bool rejected=false;try{Call("Settings",fresh,"Validate");}catch(TargetInvocationException e){rejected=e.InnerException is InvalidDataException;}Check(rejected,"SideSmooth invalid write draft rejected");
  }
  Put(fresh,gateProp,false);Put(fresh,angleProp,7600);
  var copied=Activator.CreateInstance(T("Settings"));Call("Settings",copied,"CopyDefaultSideParameters",fresh);
  Check(!(bool)Get(copied,gateProp)&&(int)Get(copied,angleProp)==7600&&(bool)Call("Settings",copied,"DefaultSideParametersEqual",fresh),"SideSmooth copy includes gate and retained angle");
  Put(copied,gateProp,true);Check(!(bool)Call("Settings",copied,"DefaultSideParametersEqual",fresh),"SideSmooth gate-only pending change detected");
  Put(copied,gateProp,false);Put(copied,angleProp,7700);Check(!(bool)Call("Settings",copied,"DefaultSideParametersEqual",fresh),"SideSmooth angle-only pending change detected");
  foreach(bool enabled in new[]{true,false}){Call("WeaponActionModule",null,"SetAll",fresh,enabled);Check(!(bool)Get(fresh,gateProp)&&(int)Get(fresh,angleProp)==7600,"SideSmooth all-action toggles retain both subsettings");}
  var before=Saved(fresh);
  foreach(object invalidAbi in new object[]{-1,65536,"128",true}){
   var invalidProducer=new Dictionary<string,object>{{"productVersion","4.9.3"},{"runtimeAbi",invalidAbi},{"runtimeBuildId",new string('0',64)},{"stockSha256",new string('0',64)},{"registrySha256",new string('0',64)},{"nativeProjectionSha256",new string('0',64)}};
   var payload=new Dictionary<string,object>{{"family","BF2-1.5-x86"},{"producer",invalidProducer},{"settings",Saved(fresh)}};bool rejected=false;
   try{Call("SettingsRecord",null,"ReadPayload",Encoding.UTF8.GetBytes(J.Serialize(payload)),19u);}catch(TargetInvocationException e){rejected=e.InnerException is InvalidDataException;}
   Check(rejected,"invalid ABI producer remains rejected rather than defaulted by new migration");
  }
  using(var dialog=(Form)Activator.CreateInstance(T("WeaponActionsDialog"),F,null,new[]{fresh},null)){
   var gate=(CheckBox)dialog.Controls.Find("defaultSideDirectionLimitEnabled",true).Single();var angle=Number(dialog,"defaultSideDirectionLimit");
   Check(gate.Text=="指向限制"&&!gate.Checked&&angle.Value==7.6m&&!angle.Enabled,"SideSmooth actual UI reload off retains 7.6 degrees");
   Check(angle.Minimum==.5m&&angle.Maximum==15m&&angle.Increment==.1m&&angle.DecimalPlaces==1,"SideSmooth actual UI bounds and precision");
   Check(gate.Parent.Controls.Find("aim-mode-switch",false).Length==1&&angle.Parent.Parent==gate.Parent,"SideSmooth controls belong to generic SIDE group");
   Check(angle.Parent.Controls[0] is Label&&((Label)angle.Parent.Controls[0]).Text.Contains("允许偏角")&&angle.Parent.Controls[1]==angle,"SideSmooth label precedes number input");
   foreach(decimal value in new[]{.5m,15m,7.6m}){
    gate.Checked=true;Check(angle.Enabled,"SideSmooth on enables number input");angle.Value=value;gate.Checked=false;
    Check(!angle.Enabled&&angle.Value==value,"SideSmooth off retains number value");
    Call("WeaponActionsDialog",dialog,"CopyTo",copied);Check(!(bool)Get(copied,gateProp)&&(int)Get(copied,angleProp)==(int)(value*1000),"SideSmooth repeated dialog CopyTo retains off value");
   }
   var reset=(Button)dialog.Controls.Find("weaponActionDefaults",true).Single();typeof(Button).GetMethod("OnClick",BindingFlags.Instance|BindingFlags.NonPublic).Invoke(reset,new object[]{EventArgs.Empty});
   Check(gate.Checked&&angle.Enabled&&angle.Value==4m,"SideSmooth actual defaults button syncs controls");
   Check(before.All(pair=>Object.Equals(pair.Value,Saved(fresh)[pair.Key])),"SideSmooth dialog edits and reset isolated until OK");
   Call("WeaponActionsDialog",dialog,"CopyTo",copied);Check((bool)Get(copied,gateProp)&&(int)Get(copied,angleProp)==4000,"SideSmooth reset CopyTo saves new defaults");
   dialog.DialogResult=DialogResult.Cancel;
  }
  Check(before.All(pair=>Object.Equals(pair.Value,Saved(fresh)[pair.Key])),"SideSmooth cancel preserves every original value");
  Call("WeaponActionModule",null,"ResetDefaults",fresh);Check((bool)Get(fresh,gateProp)&&(int)Get(fresh,angleProp)==4000,"SideSmooth module reset restores defaults");
 }
 static void TestSimplifiedActions(){
  const string oldSlide="slide.side-presentation.enabled",holster="equipment-lifecycle.generic-holster.enabled";
  var fresh=Activator.CreateInstance(T("Settings"));
  Check(T("Settings").GetProperty("SlideSideEnabled")==null,"retired slide option has no public property");
  Check(T("MainForm").GetField("slideSide",F)==null&&T("MainForm").GetField("slideSideDraft",F)==null,"retired slide checkbox and draft do not exist");
  var defaults=Saved(fresh);Check(defaults.Count==189&&!defaults.ContainsKey(oldSlide),"188 canonical keys exclude retired slide option");
  var slideOnly=Call("Settings",fresh,"Clone");foreach(var prop in T("Settings").GetProperties().Where(p=>p.PropertyType==typeof(bool)&&p.CanWrite))prop.SetValue(slideOnly,false,null);Put(slideOnly,"SlideEnabled",true);Check((bool)Call("ResourceRequirements",null,"PackRequired",slideOnly),"slide-only clean install deploys required animation resources");Put(slideOnly,"SlideEnabled",false);Check(!(bool)Call("ResourceRequirements",null,"PackRequired",slideOnly),"raw unnormalized all-false projection has no resource consumer");var validated=Activator.CreateInstance(T("ValidatedSettings"),F,null,new[]{slideOnly},null);var normalized=Call("ValidatedSettings",validated,"Copy");Check((bool)Call("ResourceRequirements",null,"PackRequired",normalized),"validated optional-off settings still require fixed SIDE resources");Check(!(bool)Get(slideOnly,"AimModeSwitch")&&(bool)Get(normalized,"AimModeSwitch")&&!(bool)Get(normalized,"SlideEnabled"),"resource normalization preserves raw facts and does not enable optional slide");
  var words=(uint[])Call("SettingsRegistry",null,"ConfigWords",fresh);Check(words.Length==177&&words[1]==137&&words[143]==0,"reserved slot is zero and layout is 708 bytes");
  foreach(int cv in new[]{0,124,125,126,127,128,129,65535})foreach(bool old in new[]{false,true}){
   var value=Call("Settings",fresh,"Clone");Put(value,"GenericHolsterEnabled",old);Put(value,"GenericHolsterDurationMs",701);Put(value,"GenericHolsterPitchMilliDegrees",-12300);Put(value,"DefaultSideHorizontalMm",-32);
   var before=Saved(value);var decisions=new Dictionary<string,string>();Call("SettingsRegistry",null,"InitializeUnifiedHolster",value,decisions,cv);var after=Saved(value);
   Check((bool)Get(value,"GenericHolsterEnabled")==(cv<128||old),"old switch initializes on; current and future explicit values remain exact");
   Check(before.Where(x=>x.Key!=holster).All(x=>Object.Equals(x.Value,after[x.Key])),"unified holster initializer changes no parameters or other settings");
   Check(cv<128?decisions.Count==1&&decisions[holster]=="DEFAULTED_UNIFIED_HOLSTER_REVISION":decisions.Count==0,"unified holster receipt is bounded to changed switch");
  }
  foreach(int cv in new[]{125,126,127,128,129,65535})foreach(bool old in new[]{false,true}){
   var saved=Saved(fresh);saved[oldSlide]=old;saved[holster]=false;saved["equipment-lifecycle.enabled"]=false;
   saved["equipment-lifecycle.generic-holster.duration-ms"]=701;saved["equipment-lifecycle.generic-holster.pitch-millidegrees"]=-12300;saved["equipment-lifecycle.generic-holster.ads-roll-millidegrees"]=12400;saved["equipment-lifecycle.generic-holster.screen-roll-millidegrees"]=-4500;saved["equipment-lifecycle.generic-holster.lowering-mm"]=432;saved["equipment-lifecycle.generic-holster.retreat-mm"]=123;saved["equipment-lifecycle.generic-holster.rotation-lead-percent"]=38;saved["equipment-lifecycle.generic-holster.lowering-exponent"]=4;saved["equipment-lifecycle.generic-holster.retreat-exponent"]=5;
   var producer=new Dictionary<string,object>{{"productVersion","4.9.3"},{"runtimeAbi",cv},{"runtimeBuildId",new string('0',64)},{"stockSha256",new string('0',64)},{"registrySha256",new string('0',64)},{"nativeProjectionSha256",new string('0',64)}};
   var payload=new Dictionary<string,object>{{"family","BF2-1.5-x86"},{"producer",producer},{"settings",saved}};
   var result=Call("SettingsRecord",null,"ReadPayload",Encoding.UTF8.GetBytes(J.Serialize(payload)),19u);var recovered=result.GetType().GetMethod("Copy",F).Invoke(result,null);var after=Saved(recovered);
   Check(!after.ContainsKey(oldSlide)&&after.Count==189,"old slide true and false are never re-exported");
   var report=result.GetType().GetField("Report",F).GetValue(result);var unknown=(IEnumerable<string>)report.GetType().GetProperty("UnknownKeys",F).GetValue(report,null);Check(unknown.Contains(oldSlide),"retired slide key is an unknown key receipt only");
   Check(!(bool)Get(recovered,"GenericHolsterEnabled"),"older payload preserves effective holster off from the old lifecycle switch");
   Check(saved.Where(x=>x.Key!=oldSlide&&x.Key!=holster&&x.Key!="equipment-lifecycle.enabled").All(x=>Object.Equals(x.Value,after[x.Key])),"payload migration preserves all nine custom holster parameters and unrelated values");
   words=(uint[])Call("SettingsRegistry",null,"ConfigWords",recovered);Check(words[143]==0&&words[147]==0u,"old slide scalar cannot affect reserved slot or new holster bit");
  }
  foreach(object invalidAbi in new object[]{-1,65536,"128",true}){
   var producer=new Dictionary<string,object>{{"productVersion","4.9.3"},{"runtimeAbi",invalidAbi},{"runtimeBuildId",new string('0',64)},{"stockSha256",new string('0',64)},{"registrySha256",new string('0',64)},{"nativeProjectionSha256",new string('0',64)}};
   var payload=new Dictionary<string,object>{{"family","BF2-1.5-x86"},{"producer",producer},{"settings",Saved(fresh)}};bool rejected=false;
   try{Call("SettingsRecord",null,"ReadPayload",Encoding.UTF8.GetBytes(J.Serialize(payload)),19u);}catch(TargetInvocationException e){rejected=e.InnerException is InvalidDataException;}
   Check(rejected,"invalid ABI producer remains rejected rather than defaulted by new migration");
  }
  using(var dialog=(Form)Activator.CreateInstance(T("WeaponActionsDialog"),F,null,new[]{fresh},null)){
   var gate=(CheckBox)dialog.Controls.Find("generic-holster",true).Single();Check(gate.Text=="手持装备通用收起动作","holster has its own capability heading and checkbox");gate.Checked=false;Call("WeaponActionsDialog",dialog,"CopyTo",fresh);Check(!(bool)Get(fresh,"GenericHolsterEnabled")&&(bool)Get(fresh,"EquipmentLifecycleEnabled"),"holster off is independent of fixed first deployment");
  }
 }
 static void TestRetiredTransitionSettings(){
  const string fadeKey="first-person-transition.fade-threshold-ms",poseKey="first-person-transition.transient-pose-window-ms",gateKey="first-person-transition.enabled";
  string[] retiredKeys={fadeKey,poseKey};
  var fresh=Activator.CreateInstance(T("Settings"));
  foreach(string property in new[]{"FirstPersonTransitionFadeThresholdMs","TransientPoseWindowMs"}){
   Check(T("Settings").GetProperty(property,F)==null&&T("Settings").GetField("Default"+property,F)==null,"retired transition public properties and default constants do not exist");
  }
  foreach(string field in new[]{"transitionFadeThresholdDraft","transientPoseWindowDraft"})Check(T("MainForm").GetField(field,F)==null,"retired transition MainForm draft does not exist");
  foreach(string field in new[]{"transitionFadeThreshold","transientPoseWindow"})Check(T("WeaponActionsDialog").GetField(field,F)==null,"retired transition control field does not exist");
  var defaults=Saved(fresh);Check(defaults.Count==189&&retiredKeys.All(key=>!defaults.ContainsKey(key))&&(bool)defaults[gateKey],"188 canonical keys retain N1 switch but exclude both retired parameters");
  object[] arbitrary={null,false,true,int.MinValue,-1,0,1,20,33,100,200,int.MaxValue,long.MinValue,long.MaxValue,uint.MaxValue,1.5m,1e99d,"0","200","not-a-number"};
  // Compare each old payload against the same ABI without retired keys so historical
  // migrations remain independently tested, not mistaken for effects of retirement.
  foreach(int cv in new[]{0,104,105,120,121,125,126,127,128,129,65535})foreach(bool enabled in new[]{false,true}){
   var input=Call("Settings",fresh,"Clone");Put(input,"FirstPersonTransitionEnabled",enabled);Put(input,"AdsPercent",175);Put(input,"ChamberCapacityThreshold",77);Put(input,"McxChamberEnabled",false);Put(input,"FirstDeployTriggerMode",0);Put(input,"GenericHolsterEnabled",false);Put(input,"GenericHolsterDurationMs",701);Put(input,"DefaultSideHorizontalMm",-67);Put(input,"DefaultSideDirectionLimitEnabled",false);Put(input,"DefaultSideDirectionLimitMilliDegrees",7600);
   var saved=Saved(input);
   var producer=new Dictionary<string,object>{{"productVersion","4.9.3"},{"runtimeAbi",cv},{"runtimeBuildId",new string('0',64)},{"stockSha256",new string('0',64)},{"registrySha256",new string('0',64)},{"nativeProjectionSha256",new string('0',64)}};
   Func<object> read=()=>{var payload=new Dictionary<string,object>{{"family","BF2-1.5-x86"},{"producer",producer},{"settings",saved}};return Call("SettingsRecord",null,"ReadPayload",Encoding.UTF8.GetBytes(J.Serialize(payload)),19u);};
   var baselineResult=read();var baseline=baselineResult.GetType().GetMethod("Copy",F).Invoke(baselineResult,null);var baselineValues=Saved(baseline);var baselineWords=(uint[])Call("SettingsRegistry",null,"ConfigWords",baseline);
   for(int index=0;index<arbitrary.Length;index++)foreach(int presence in new[]{1,2,3}){
    saved.Remove(fadeKey);saved.Remove(poseKey);
    if((presence&1)!=0)saved[fadeKey]=arbitrary[index];
    if((presence&2)!=0)saved[poseKey]=arbitrary[arbitrary.Length-1-index];
    var result=read();var recovered=result.GetType().GetMethod("Copy",F).Invoke(result,null);var after=Saved(recovered);var words=(uint[])Call("SettingsRegistry",null,"ConfigWords",recovered);
    Check(after.Count==189&&retiredKeys.All(key=>!after.ContainsKey(key)),"arbitrary retired transition values are never imported or re-exported");
    Check(baselineValues.All(pair=>Object.Equals(pair.Value,after[pair.Key]))&&words.SequenceEqual(baselineWords),"retired transition payload leaves every surviving parameter and native word unchanged");
    Check(words.Length==177&&words[1]==137&&words[122]==0&&words[123]==0&&words[143]==0,"retired transition reserved words always zero for old current and future payloads");
    Check((bool)Get(recovered,"FirstPersonTransitionEnabled")==enabled&&(bool)Call("CurrentDispatch",null,"Enabled","first-person-transition",recovered)==enabled,"retired transition keys cannot activate or disable the retained N1 switch");
    var report=result.GetType().GetField("Report",F).GetValue(result);var unknown=((IEnumerable<string>)report.GetType().GetProperty("UnknownKeys",F).GetValue(report,null)).ToArray();var decisions=(IEnumerable<string>)report.GetType().GetProperty("FieldDecisions",F).GetValue(report,null);
    Check(unknown.Length==(presence==3?2:1)&&unknown.All(key=>retiredKeys.Contains(key))&&retiredKeys.All(key=>!decisions.Any(value=>value.StartsWith(key+":"))),"retired transition keys receive unknown-only receipts, never recovery or initialization decisions");
   }
  }
  // Unknown retired fields do not relax the envelope's scalar-only security contract.
  foreach(string key in retiredKeys)foreach(object malformed in new object[]{new object[]{1},new Dictionary<string,object>{{"nested",1}}}){
   var saved=Saved(fresh);saved[key]=malformed;
   var producer=new Dictionary<string,object>{{"productVersion","4.9.3"},{"runtimeAbi",129},{"runtimeBuildId",new string('0',64)},{"stockSha256",new string('0',64)},{"registrySha256",new string('0',64)},{"nativeProjectionSha256",new string('0',64)}};
   var payload=new Dictionary<string,object>{{"family","BF2-1.5-x86"},{"producer",producer},{"settings",saved}};bool rejected=false;
   try{Call("SettingsRecord",null,"ReadPayload",Encoding.UTF8.GetBytes(J.Serialize(payload)),19u);}catch(TargetInvocationException error){rejected=error.InnerException is InvalidDataException;}
   Check(rejected,"retired transition keys cannot bypass existing scalar-only payload structure");
  }
  foreach(int cv in new[]{0,120,121,128,129,65535}){
   var value=Call("Settings",fresh,"Clone");Put(value,"McxChamberEnabled",false);Put(value,"ChamberCapacityThreshold",77);Put(value,"FirstPersonTransitionEnabled",false);Put(value,"AdsPercent",175);
   var before=Saved(value);var decisions=new Dictionary<string,string>();Call("SettingsRegistry",null,"InitializeU12ChangedFeatures",value,decisions,cv);var after=Saved(value);
   Check(before.Where(pair=>pair.Key!="mcx-chamber.enabled"&&pair.Key!="chamber.capacity-threshold").All(pair=>Object.Equals(pair.Value,after[pair.Key])),"U12 revision touches only chamber switch and threshold after transition retirement");
   Check(cv<121?decisions.Count==2&&decisions.ContainsKey("mcx-chamber.enabled")&&decisions.ContainsKey("chamber.capacity-threshold"):decisions.Count==0,"U12 revision provenance excludes retired transition settings");
  }
  using(var dialog=(Form)Activator.CreateInstance(T("WeaponActionsDialog"),F,null,new[]{fresh},null)){
   Check(new[]{"transitionFadeThreshold","transientPoseWindow"}.All(name=>dialog.Controls.Find(name,true).Length==0),"retired transition numeric controls absent from actual dialog");
   var gate=(CheckBox)dialog.Controls.Find("first-person-transition",true).Single();gate.Checked=false;Call("WeaponActionsDialog",dialog,"CopyTo",fresh);Check(!(bool)Get(fresh,"FirstPersonTransitionEnabled"),"retained N1 checkbox still copies explicit disabled state");
   var reset=(Button)dialog.Controls.Find("weaponActionDefaults",true).Single();typeof(Button).GetMethod("OnClick",BindingFlags.Instance|BindingFlags.NonPublic).Invoke(reset,new object[]{EventArgs.Empty});Call("WeaponActionsDialog",dialog,"CopyTo",fresh);Check((bool)Get(fresh,"FirstPersonTransitionEnabled"),"retained N1 checkbox reset restores default enabled");
  }
 }
 static void TestNativeWeaponControls(){
  var keys=new[]{"force-recoil-return","sprint-fire","jump-fire","persistent-weapon-crosshair"};
  var props=new[]{"ForceRecoilReturnEnabled","SprintFireEnabled","JumpFireEnabled","PersistentWeaponCrosshairEnabled"};
  var fresh=Activator.CreateInstance(T("Settings"));
  var saved=Saved(fresh);
  var producer=new Dictionary<string,object>{{"productVersion","4.9.5"},{"runtimeAbi",130},{"runtimeBuildId",new string('0',64)},{"stockSha256",new string('0',64)},{"registrySha256",new string('0',64)},{"nativeProjectionSha256",new string('0',64)}};
  Func<uint,object> read=sem=>{var payload=new Dictionary<string,object>{{"family","BF2-1.5-x86"},{"producer",producer},{"settings",saved}};return Call("SettingsRecord",null,"ReadPayload",Encoding.UTF8.GetBytes(J.Serialize(payload)),sem);};
  for(int i=0;i<4;i++)Check((bool)Get(fresh,props[i])&&!FixedKey(keys[i]),"new weapon control defaults ON and is optional: "+keys[i]);
  foreach(int cv in new[]{90,120,129,130,65535})foreach(uint sem in new uint[]{1,18,19,20}){
   producer["runtimeAbi"]=cv;
   for(int mask=0;mask<16;mask++){
    for(int i=0;i<4;i++)saved[keys[i]+".enabled"]=(mask&(1<<i))!=0;
    var report=read(sem);var recovered=Call("SettingsReadResult",report,"Copy");var rewritten=Saved(recovered);var words=(uint[])Call("SettingsRegistry",null,"ConfigWords",recovered);
    for(int i=0;i<4;i++){bool expected=(mask&(1<<i))!=0;Check((bool)Get(recovered,props[i])==expected&&(bool)rewritten[keys[i]+".enabled"]==expected&&words[161+i]==(expected?1u:0u),"explicit bool preserved across old/new table identities and independent native words");}
   }
   for(int i=0;i<4;i++)saved.Remove(keys[i]+".enabled");
   var missing=read(sem);var missingValues=Call("SettingsReadResult",missing,"Copy");
   for(int i=0;i<4;i++)Check((bool)Get(missingValues,props[i]),"missing new key defaults ON without overriding existing semantics");
   foreach(object invalid in new object[]{0,1,"false",null,0.5m}){
    for(int i=0;i<4;i++)saved[keys[i]+".enabled"]=invalid;
    var recovered=Call("SettingsReadResult",read(sem),"Copy");for(int i=0;i<4;i++)Check((bool)Get(recovered,props[i]),"invalid boolean defaults ON; numeric zero is not explicit false");
   }
  }
  Put(fresh,"GenericHolsterDurationMs",701);Put(fresh,"HandheldAmmoCountingMode",0);Put(fresh,"FirstDeployTriggerMode",0);
  Call("WeaponActionModule",null,"SetAll",fresh,false);
  for(int i=0;i<4;i++)Check(!(bool)Get(fresh,props[i])&&!(bool)Call("CurrentDispatch",null,"Enabled",keys[i],fresh),"optional-all-off disables new host patch group");
  Check((int)Get(fresh,"GenericHolsterDurationMs")==701&&(int)Get(fresh,"HandheldAmmoCountingMode")==0&&(int)Get(fresh,"FirstDeployTriggerMode")==0,"optional-all-off preserves existing parameters");
  // Closing/canceling an edited dialog must not copy its private draft back.
  var beforeCancel=Saved(fresh);
  for(int repeat=0;repeat<2;repeat++)using(var canceled=(Form)Activator.CreateInstance(T("WeaponActionsDialog"),F,null,new[]{fresh},null)){
   for(int i=0;i<4;i++){CheckCapabilityControl(canceled,keys[i],false);((CheckBox)canceled.Controls.Find(keys[i],true).Single()).Checked=true;}
   canceled.DialogResult=DialogResult.Cancel;
  }
  Check(beforeCancel.All(pair=>Object.Equals(pair.Value,Saved(fresh)[pair.Key])),"new controls cancel and repeated open preserve the caller's settings");
  using(var dialog=(Form)Activator.CreateInstance(T("WeaponActionsDialog"),F,null,new[]{fresh},null)){
   for(int i=0;i<4;i++){CheckCapabilityControl(dialog,keys[i],false);((CheckBox)dialog.Controls.Find(keys[i],true).Single()).Checked=i%2==0;}
   Call("WeaponActionsDialog",dialog,"CopyTo",fresh);for(int i=0;i<4;i++)Check((bool)Get(fresh,props[i])==(i%2==0),"four independent UI edits copied");
   var reset=(Button)dialog.Controls.Find("weaponActionDefaults",true).Single();typeof(Button).GetMethod("OnClick",BindingFlags.Instance|BindingFlags.NonPublic).Invoke(reset,new object[]{EventArgs.Empty});Call("WeaponActionsDialog",dialog,"CopyTo",fresh);
   for(int i=0;i<4;i++)Check((bool)Get(fresh,props[i]),"UI restore defaults turns four optional controls ON");
  }
 }
 [STAThread]static int Main(string[] args){try{
 A=Assembly.LoadFile(Path.GetFullPath(args[0]));TestFixedWeaponActions();TestRequiredRadialGestures();TestHudWidescreenMode();TestNativeWeaponControls();TestSimplifiedActions();TestRetiredTransitionSettings();TestSideDirectionLimit();TestFirstDeployTriggerMode();TestThermalAppearance();TestLensRegionRecognition();TestFastReloadReuseSpeed();TestU17WeaponActionGrouping();TestCanonicalActionRows();var fresh=Activator.CreateInstance(T("Settings"));
 Check((int)Get(fresh,"ChamberCapacityThreshold")==3,"chamber default");Check((bool)Get(fresh,"FirstPersonTransitionEnabled"),"N1 transition default enabled");
 Check((int)Get(fresh,"HandheldAmmoCountingMode")==1,"default total-round mode");
 Check((bool)Get(fresh,"GenericHolsterEnabled"),"generic holster default enabled");
 var words=(uint[])Call("SettingsRegistry",null,"ConfigWords",fresh);Check(words.Length==177&&words[148]==0&&words[140]==35&&words[141]==1500&&words[142]==30000&&words[147]==1&&words[1]==137&&words[146]==1&&words[145]==3&&words[122]==0&&words[123]==0&&words[143]==0,"current ABI defaults and retired transition words reserved zero");
 var saved=(Dictionary<string,object>)Call("SettingsRegistry",null,"ValuesForWrite",fresh);Check(saved.Count==189,"188 canonical keys plus compatibility metadata");
 var producer=new Dictionary<string,object>{{"productVersion","4.9.0"},{"runtimeAbi",129},{"runtimeBuildId",new string('0',64)},{"stockSha256",new string('0',64)},{"registrySha256",new string('0',64)},{"nativeProjectionSha256",new string('0',64)}};
 Func<object> read=()=>{var root=new Dictionary<string,object>{{"family","BF2-1.5-x86"},{"producer",producer},{"settings",saved}};var result=Call("SettingsRecord",null,"ReadPayload",Encoding.UTF8.GetBytes(J.Serialize(root)),19u);return result.GetType().GetMethod("Copy",F).Invoke(result,null);};
Check((int)Get(fresh,"GenericHolsterDurationMs") == 600&&words[149]==600u,"holster default DurationMs");
foreach(int n in new[]{100,600,2000}){saved["equipment-lifecycle.generic-holster.duration-ms"]=n;Check((int)Get(read(),"GenericHolsterDurationMs") == n,"holster bounded roundtrip DurationMs");}
foreach(object bad in new object[]{99,2001,true,"1"}){saved["equipment-lifecycle.generic-holster.duration-ms"]=bad;Check((int)Get(read(),"GenericHolsterDurationMs") == 600,"holster invalid defaults DurationMs");}
saved.Remove("equipment-lifecycle.generic-holster.duration-ms");Check((int)Get(read(),"GenericHolsterDurationMs") == 600,"holster missing DurationMs");saved["equipment-lifecycle.generic-holster.duration-ms"]=100;
Check((int)Get(fresh,"GenericHolsterPitchMilliDegrees") == 20000&&words[150]==20000u,"holster default PitchMilliDegrees");
foreach(int n in new[]{-60000,20000,60000}){saved["equipment-lifecycle.generic-holster.pitch-millidegrees"]=n;Check((int)Get(read(),"GenericHolsterPitchMilliDegrees") == n,"holster bounded roundtrip PitchMilliDegrees");}
foreach(object bad in new object[]{-60001,60001,true,"1"}){saved["equipment-lifecycle.generic-holster.pitch-millidegrees"]=bad;Check((int)Get(read(),"GenericHolsterPitchMilliDegrees") == 20000,"holster invalid defaults PitchMilliDegrees");}
saved.Remove("equipment-lifecycle.generic-holster.pitch-millidegrees");Check((int)Get(read(),"GenericHolsterPitchMilliDegrees") == 20000,"holster missing PitchMilliDegrees");saved["equipment-lifecycle.generic-holster.pitch-millidegrees"]=-60000;
Check((int)Get(fresh,"GenericHolsterAdsRollMilliDegrees") == 20000&&words[151]==20000u,"holster default AdsRollMilliDegrees");
foreach(int n in new[]{-90000,20000,90000}){saved["equipment-lifecycle.generic-holster.ads-roll-millidegrees"]=n;Check((int)Get(read(),"GenericHolsterAdsRollMilliDegrees") == n,"holster bounded roundtrip AdsRollMilliDegrees");}
foreach(object bad in new object[]{-90001,90001,true,"1"}){saved["equipment-lifecycle.generic-holster.ads-roll-millidegrees"]=bad;Check((int)Get(read(),"GenericHolsterAdsRollMilliDegrees") == 20000,"holster invalid defaults AdsRollMilliDegrees");}
saved.Remove("equipment-lifecycle.generic-holster.ads-roll-millidegrees");Check((int)Get(read(),"GenericHolsterAdsRollMilliDegrees") == 20000,"holster missing AdsRollMilliDegrees");saved["equipment-lifecycle.generic-holster.ads-roll-millidegrees"]=-90000;
Check((int)Get(fresh,"GenericHolsterScreenRollMilliDegrees") == 13000&&words[152]==13000u,"holster default ScreenRollMilliDegrees");
foreach(int n in new[]{-90000,13000,90000}){saved["equipment-lifecycle.generic-holster.screen-roll-millidegrees"]=n;Check((int)Get(read(),"GenericHolsterScreenRollMilliDegrees") == n,"holster bounded roundtrip ScreenRollMilliDegrees");}
foreach(object bad in new object[]{-90001,90001,true,"1"}){saved["equipment-lifecycle.generic-holster.screen-roll-millidegrees"]=bad;Check((int)Get(read(),"GenericHolsterScreenRollMilliDegrees") == 13000,"holster invalid defaults ScreenRollMilliDegrees");}
saved.Remove("equipment-lifecycle.generic-holster.screen-roll-millidegrees");Check((int)Get(read(),"GenericHolsterScreenRollMilliDegrees") == 13000,"holster missing ScreenRollMilliDegrees");saved["equipment-lifecycle.generic-holster.screen-roll-millidegrees"]=-90000;
Check((int)Get(fresh,"GenericHolsterLoweringMm") == 650&&words[153]==650u,"holster default LoweringMm");
foreach(int n in new[]{0,650,1500}){saved["equipment-lifecycle.generic-holster.lowering-mm"]=n;Check((int)Get(read(),"GenericHolsterLoweringMm") == n,"holster bounded roundtrip LoweringMm");}
foreach(object bad in new object[]{-1,1501,true,"1"}){saved["equipment-lifecycle.generic-holster.lowering-mm"]=bad;Check((int)Get(read(),"GenericHolsterLoweringMm") == 650,"holster invalid defaults LoweringMm");}
saved.Remove("equipment-lifecycle.generic-holster.lowering-mm");Check((int)Get(read(),"GenericHolsterLoweringMm") == 650,"holster missing LoweringMm");saved["equipment-lifecycle.generic-holster.lowering-mm"]=0;
Check((int)Get(fresh,"GenericHolsterRetreatMm") == 280&&words[154]==280u,"holster default RetreatMm");
foreach(int n in new[]{0,280,750}){saved["equipment-lifecycle.generic-holster.retreat-mm"]=n;Check((int)Get(read(),"GenericHolsterRetreatMm") == n,"holster bounded roundtrip RetreatMm");}
foreach(object bad in new object[]{-1,751,true,"1"}){saved["equipment-lifecycle.generic-holster.retreat-mm"]=bad;Check((int)Get(read(),"GenericHolsterRetreatMm") == 280,"holster invalid defaults RetreatMm");}
saved.Remove("equipment-lifecycle.generic-holster.retreat-mm");Check((int)Get(read(),"GenericHolsterRetreatMm") == 280,"holster missing RetreatMm");saved["equipment-lifecycle.generic-holster.retreat-mm"]=0;
Check((int)Get(fresh,"GenericHolsterRotationLeadPercent") == 22&&words[155]==22u,"holster default RotationLeadPercent");
foreach(int n in new[]{0,22,100}){saved["equipment-lifecycle.generic-holster.rotation-lead-percent"]=n;Check((int)Get(read(),"GenericHolsterRotationLeadPercent") == n,"holster bounded roundtrip RotationLeadPercent");}
foreach(object bad in new object[]{-1,101,true,"1"}){saved["equipment-lifecycle.generic-holster.rotation-lead-percent"]=bad;Check((int)Get(read(),"GenericHolsterRotationLeadPercent") == 22,"holster invalid defaults RotationLeadPercent");}
saved.Remove("equipment-lifecycle.generic-holster.rotation-lead-percent");Check((int)Get(read(),"GenericHolsterRotationLeadPercent") == 22,"holster missing RotationLeadPercent");saved["equipment-lifecycle.generic-holster.rotation-lead-percent"]=0;
Check((int)Get(fresh,"GenericHolsterLoweringExponent") == 3&&words[156]==3u,"holster default LoweringExponent");
foreach(int n in new[]{1,3,5}){saved["equipment-lifecycle.generic-holster.lowering-exponent"]=n;Check((int)Get(read(),"GenericHolsterLoweringExponent") == n,"holster bounded roundtrip LoweringExponent");}
foreach(object bad in new object[]{0,6,true,"1"}){saved["equipment-lifecycle.generic-holster.lowering-exponent"]=bad;Check((int)Get(read(),"GenericHolsterLoweringExponent") == 3,"holster invalid defaults LoweringExponent");}
saved.Remove("equipment-lifecycle.generic-holster.lowering-exponent");Check((int)Get(read(),"GenericHolsterLoweringExponent") == 3,"holster missing LoweringExponent");saved["equipment-lifecycle.generic-holster.lowering-exponent"]=1;
Check((int)Get(fresh,"GenericHolsterRetreatExponent") == 2&&words[157]==2u,"holster default RetreatExponent");
foreach(int n in new[]{1,2,5}){saved["equipment-lifecycle.generic-holster.retreat-exponent"]=n;Check((int)Get(read(),"GenericHolsterRetreatExponent") == n,"holster bounded roundtrip RetreatExponent");}
foreach(object bad in new object[]{0,6,true,"1"}){saved["equipment-lifecycle.generic-holster.retreat-exponent"]=bad;Check((int)Get(read(),"GenericHolsterRetreatExponent") == 2,"holster invalid defaults RetreatExponent");}
saved.Remove("equipment-lifecycle.generic-holster.retreat-exponent");Check((int)Get(read(),"GenericHolsterRetreatExponent") == 2,"holster missing RetreatExponent");saved["equipment-lifecycle.generic-holster.retreat-exponent"]=1;
saved["aim-mode-switch.default-lowering-mm"]=88;saved["aim-mode-switch.default-horizontal-mm"]=-125;saved["handheld-ammo.counting-mode"]=0;saved["equipment-lifecycle.generic-holster.enabled"]=false;producer["runtimeAbi"]=124;var oldHolster=read();
Check((int)Get(oldHolster,"GenericHolsterDurationMs") == 600,"old source holster init DurationMs");
Check((int)Get(oldHolster,"GenericHolsterPitchMilliDegrees") == 20000,"old source holster init PitchMilliDegrees");
Check((int)Get(oldHolster,"GenericHolsterAdsRollMilliDegrees") == 20000,"old source holster init AdsRollMilliDegrees");
Check((int)Get(oldHolster,"GenericHolsterScreenRollMilliDegrees") == 13000,"old source holster init ScreenRollMilliDegrees");
Check((int)Get(oldHolster,"GenericHolsterLoweringMm") == 650,"old source holster init LoweringMm");
Check((int)Get(oldHolster,"GenericHolsterRetreatMm") == 280,"old source holster init RetreatMm");
Check((int)Get(oldHolster,"GenericHolsterRotationLeadPercent") == 22,"old source holster init RotationLeadPercent");
Check((int)Get(oldHolster,"GenericHolsterLoweringExponent") == 3,"old source holster init LoweringExponent");
Check((int)Get(oldHolster,"GenericHolsterRetreatExponent") == 2,"old source holster init RetreatExponent");
Check((int)Get(oldHolster,"DefaultSideLoweringMm")==35&&(int)Get(oldHolster,"DefaultSideHorizontalMm")==0&&(int)Get(oldHolster,"HandheldAmmoCountingMode")==0&&(bool)Get(oldHolster,"GenericHolsterEnabled"),"CV124 new side defaults and unrelated options preserved");producer["runtimeAbi"]=125;var currentHolster=read();
Check((int)Get(currentHolster,"GenericHolsterDurationMs") == 100,"current holster custom retained DurationMs");
Check((int)Get(currentHolster,"GenericHolsterPitchMilliDegrees") == -60000,"current holster custom retained PitchMilliDegrees");
Check((int)Get(currentHolster,"GenericHolsterAdsRollMilliDegrees") == -90000,"current holster custom retained AdsRollMilliDegrees");
Check((int)Get(currentHolster,"GenericHolsterScreenRollMilliDegrees") == -90000,"current holster custom retained ScreenRollMilliDegrees");
Check((int)Get(currentHolster,"GenericHolsterLoweringMm") == 0,"current holster custom retained LoweringMm");
Check((int)Get(currentHolster,"GenericHolsterRetreatMm") == 0,"current holster custom retained RetreatMm");
Check((int)Get(currentHolster,"GenericHolsterRotationLeadPercent") == 0,"current holster custom retained RotationLeadPercent");
Check((int)Get(currentHolster,"GenericHolsterLoweringExponent") == 1,"current holster custom retained LoweringExponent");
Check((int)Get(currentHolster,"GenericHolsterRetreatExponent") == 1,"current holster custom retained RetreatExponent");
 Check((int)Get(fresh,"DefaultSideLoweringMm")==35&&(int)Get(fresh,"DefaultSideHorizontalMm")==0&&
  (int)Get(fresh,"DefaultSideRollMilliDegrees")==30000&&(int)Get(fresh,"DefaultSideMaxMagnificationPermille")==1500,"four side pose defaults");
 foreach(int value in new[]{-500,-15,0,15,500}){saved["aim-mode-switch.default-horizontal-mm"]=value;Check((int)Get(read(),"DefaultSideHorizontalMm")==value,"signed horizontal roundtrip");}
 foreach(object value in new object[]{-501,501,true,"15",1.5m}){saved["aim-mode-switch.default-horizontal-mm"]=value;Check((int)Get(read(),"DefaultSideHorizontalMm")==0,"invalid horizontal defaults");}
 saved.Remove("aim-mode-switch.default-horizontal-mm");saved.Remove("aim-mode-switch.default-lowering-mm");Check((int)Get(read(),"DefaultSideHorizontalMm")==0&&(int)Get(read(),"DefaultSideLoweringMm")==35,"side missing defaults");
 saved["aim-mode-switch.default-horizontal-mm"]=-125;saved["aim-mode-switch.default-lowering-mm"]=88;
 producer["runtimeAbi"]=129;
 foreach(bool value in new[]{false,true}){saved["equipment-lifecycle.generic-holster.enabled"]=value;Check((bool)Get(read(),"GenericHolsterEnabled")==value,"generic holster explicit roundtrip");}
 foreach(object value in new object[]{0,1,"false",null}){saved["equipment-lifecycle.generic-holster.enabled"]=value;Check((bool)Get(read(),"GenericHolsterEnabled"),"invalid generic holster defaults on");}
 saved.Remove("equipment-lifecycle.generic-holster.enabled");Check((bool)Get(read(),"GenericHolsterEnabled"),"missing generic holster defaults on");saved["equipment-lifecycle.generic-holster.enabled"]=false;
 foreach(int value in new[]{0,1}){saved["handheld-ammo.counting-mode"]=value;Check((int)Get(read(),"HandheldAmmoCountingMode")==value,"CV123 ammo mode roundtrip");}
 foreach(object value in new object[]{-1,2,true,"1",1.5m}){saved["handheld-ammo.counting-mode"]=value;Check((int)Get(read(),"HandheldAmmoCountingMode")==1,"invalid ammo mode defaults");}
 saved.Remove("handheld-ammo.counting-mode");Check((int)Get(read(),"HandheldAmmoCountingMode")==1,"missing ammo mode defaults");
 saved["handheld-ammo.counting-mode"]=1;
 foreach(int value in new[]{0,1,2,3,1000}){saved["chamber.capacity-threshold"]=value;saved["mcx-chamber.enabled"]=false;var recovered=read();Check((int)Get(recovered,"ChamberCapacityThreshold")==value&&(bool)Get(recovered,"McxChamberEnabled"),"current roundtrip retains threshold with chamber retention fixed on");}
 foreach(object value in new object[]{-1,1001,true,"2",1.5m}){saved["chamber.capacity-threshold"]=value;Check((int)Get(read(),"ChamberCapacityThreshold")==3,"invalid scalar defaults");}
 saved.Remove("chamber.capacity-threshold");var missing=read();Check((int)Get(missing,"ChamberCapacityThreshold")==3,"missing scalar defaults");
 saved["mcx-chamber.enabled"]=false;saved["chamber.capacity-threshold"]=77;saved["ads-speed.percent"]=175;producer["runtimeAbi"]=120;
 var revised=read();Check((bool)Get(revised,"McxChamberEnabled")&&(int)Get(revised,"ChamberCapacityThreshold")==3,"older changed features initialize to U12 defaults");Check((int)Get(revised,"AdsPercent")==175,"unrelated custom parameter retained");producer["runtimeAbi"]=121;var current=read();Check((bool)Get(current,"McxChamberEnabled")&&(int)Get(current,"ChamberCapacityThreshold")==3,"current custom values retained");
 Check((bool)Get(current,"GenericHolsterEnabled"),"CV121 generic holster initializes on");Check((int)Get(current,"HandheldAmmoCountingMode")==1,"CV121 initializes current mode and revised threshold");saved["handheld-ammo.counting-mode"]=0;producer["runtimeAbi"]=122;var current122=read();Check((bool)Get(current122,"GenericHolsterEnabled"),"CV122 old fallback off initializes unified holster on");Check((int)Get(current122,"HandheldAmmoCountingMode")==1&&(int)Get(current122,"ChamberCapacityThreshold")==77,"CV122 ammo default revised but unrelated threshold retained");
 producer["runtimeAbi"]=123;var current123=read();Check((int)Get(current123,"HandheldAmmoCountingMode")==0&&(bool)Get(current123,"GenericHolsterEnabled")&&(int)Get(current123,"ChamberCapacityThreshold")==77,"CV123 explicit zero and unrelated settings retained");
 Check((bool)Get(current122,"McxChamberEnabled")&&(int)Get(current122,"AdsPercent")==175,"CV122 unrelated switch and parameters retained");
 Check((int)Get(current123,"DefaultSideLoweringMm")==35&&(int)Get(current123,"DefaultSideHorizontalMm")==0,"CV123 side fields initialize new defaults");producer["runtimeAbi"]=125;var current124=read();Check((int)Get(current124,"DefaultSideLoweringMm")==88&&(int)Get(current124,"DefaultSideHorizontalMm")==-125&&(int)Get(current124,"HandheldAmmoCountingMode")==0&&(bool)Get(current124,"GenericHolsterEnabled"),"CV125 explicit side and unrelated options retained");
 saved["aim-mode-switch.default-roll-millidegrees"]=-7000;saved["aim-mode-switch.default-max-magnification-permille"]=2300;producer["runtimeAbi"]=124;var side124=read();Check((int)Get(side124,"DefaultSideLoweringMm")==35&&(int)Get(side124,"DefaultSideHorizontalMm")==0&&(int)Get(side124,"DefaultSideRollMilliDegrees")==30000&&(int)Get(side124,"DefaultSideMaxMagnificationPermille")==1500,"CV124 screenshot defaults");producer["runtimeAbi"]=125;var side125=read();Check((int)Get(side125,"DefaultSideLoweringMm")==88&&(int)Get(side125,"DefaultSideHorizontalMm")==-125&&(int)Get(side125,"DefaultSideRollMilliDegrees")==-7000&&(int)Get(side125,"DefaultSideMaxMagnificationPermille")==2300,"CV125 all four explicit side values retained");
 Call("WeaponActionModule",null,"SetAll",fresh,true);Check((int)Get(fresh,"HandheldAmmoCountingMode")==1,"all actions on retain default counting");
 using(var dialog=(Form)Activator.CreateInstance(T("WeaponActionsDialog"),F,null,new[]{fresh},null)){
{var n=(NumericUpDown)dialog.Controls.Find("genericHolsterDurationMs",true).Single();Check(n.Value==600m/1&&n.Minimum==100m/1&&n.Maximum==2000m/1,"actual holster UI DurationMs");n.Value=100m/1;}
{var n=(NumericUpDown)dialog.Controls.Find("genericHolsterPitchMilliDegrees",true).Single();Check(n.Value==20000m/1000&&n.Minimum==-60000m/1000&&n.Maximum==60000m/1000,"actual holster UI PitchMilliDegrees");n.Value=-60000m/1000;}
{var n=(NumericUpDown)dialog.Controls.Find("genericHolsterAdsRollMilliDegrees",true).Single();Check(n.Value==20000m/1000&&n.Minimum==-90000m/1000&&n.Maximum==90000m/1000,"actual holster UI AdsRollMilliDegrees");n.Value=-90000m/1000;}
{var n=(NumericUpDown)dialog.Controls.Find("genericHolsterScreenRollMilliDegrees",true).Single();Check(n.Value==13000m/1000&&n.Minimum==-90000m/1000&&n.Maximum==90000m/1000,"actual holster UI ScreenRollMilliDegrees");n.Value=-90000m/1000;}
{var n=(NumericUpDown)dialog.Controls.Find("genericHolsterLoweringMm",true).Single();Check(n.Value==650m/1&&n.Minimum==0m/1&&n.Maximum==1500m/1,"actual holster UI LoweringMm");n.Value=0m/1;}
{var n=(NumericUpDown)dialog.Controls.Find("genericHolsterRetreatMm",true).Single();Check(n.Value==280m/1&&n.Minimum==0m/1&&n.Maximum==750m/1,"actual holster UI RetreatMm");n.Value=0m/1;}
{var n=(NumericUpDown)dialog.Controls.Find("genericHolsterRotationLeadPercent",true).Single();Check(n.Value==22m/1&&n.Minimum==0m/1&&n.Maximum==100m/1,"actual holster UI RotationLeadPercent");n.Value=0m/1;}
{var n=(NumericUpDown)dialog.Controls.Find("genericHolsterLoweringExponent",true).Single();Check(n.Value==3m/1&&n.Minimum==1m/1&&n.Maximum==5m/1,"actual holster UI LoweringExponent");n.Value=1m/1;}
{var n=(NumericUpDown)dialog.Controls.Find("genericHolsterRetreatExponent",true).Single();Check(n.Value==2m/1&&n.Minimum==1m/1&&n.Maximum==5m/1,"actual holster UI RetreatExponent");n.Value=1m/1;}
 var generic=(CheckBox)dialog.Controls.Find("generic-holster",true).Single();
 var mode=(ComboBox)T("WeaponActionsDialog").GetField("handheldAmmoCountingMode",F).GetValue(dialog);Check(mode.Items.Count==2&&mode.SelectedIndex==1&&mode.DropDownStyle==ComboBoxStyle.DropDownList,"actual mode selector");mode.SelectedIndex=0;Check(generic.Checked,"generic holster UI initial on");generic.Checked=false;
 var horizontal=Number(dialog,"defaultSideHorizontal");var lowering=Number(dialog,"defaultSideLowering");Check(horizontal.Minimum==-500&&horizontal.Maximum==500&&horizontal.Value==0&&lowering.Value==35&&Number(dialog,"defaultSideRoll").Value==30&&Number(dialog,"defaultSideCap").Value==1.50m,"side UI signed range and defaults");horizontal.Value=-125;lowering.Value=88;
 var capacity=Number(dialog,"chamberCapacityThreshold");Check(capacity.Minimum==0&&capacity.Maximum==1000&&capacity.Value==3,"UI range and initial value");capacity.Value=7;Call("WeaponActionsDialog",dialog,"CopyTo",fresh);Check((int)Get(fresh,"ChamberCapacityThreshold")==7,"actual dialog CopyTo");Check((int)Get(fresh,"HandheldAmmoCountingMode")==0,"mode CopyTo explicit zero");Check(!(bool)Get(fresh,"GenericHolsterEnabled"),"generic holster UI CopyTo");Check((int)Get(fresh,"DefaultSideHorizontalMm")==-125&&(int)Get(fresh,"DefaultSideLoweringMm")==88,"side UI CopyTo");Check((int)Get(fresh,"GenericHolsterDurationMs") == 100,"holster UI copied DurationMs");Check((int)Get(fresh,"GenericHolsterPitchMilliDegrees") == -60000,"holster UI copied PitchMilliDegrees");Check((int)Get(fresh,"GenericHolsterAdsRollMilliDegrees") == -90000,"holster UI copied AdsRollMilliDegrees");Check((int)Get(fresh,"GenericHolsterScreenRollMilliDegrees") == -90000,"holster UI copied ScreenRollMilliDegrees");Check((int)Get(fresh,"GenericHolsterLoweringMm") == 0,"holster UI copied LoweringMm");Check((int)Get(fresh,"GenericHolsterRetreatMm") == 0,"holster UI copied RetreatMm");Check((int)Get(fresh,"GenericHolsterRotationLeadPercent") == 0,"holster UI copied RotationLeadPercent");Check((int)Get(fresh,"GenericHolsterLoweringExponent") == 1,"holster UI copied LoweringExponent");Check((int)Get(fresh,"GenericHolsterRetreatExponent") == 1,"holster UI copied RetreatExponent");}
 using(var dialog=(Form)Activator.CreateInstance(T("WeaponActionsDialog"),F,null,new[]{fresh},null)){
 var mode=(ComboBox)T("WeaponActionsDialog").GetField("handheldAmmoCountingMode",F).GetValue(dialog);Check(mode.SelectedIndex==0,"reload dialog preserves selected zero");}
 Check(!(bool)Call("CurrentDispatch",null,"Enabled","round-ammo",fresh),"explicit zero does not install round ammo hooks");
 Call("WeaponActionModule",null,"SetAll",fresh,true);Check((int)Get(fresh,"HandheldAmmoCountingMode")==0,"all actions on preserve explicit zero");
 T("Settings").GetProperty("HandheldAmmoCountingMode").SetValue(fresh,1,null);
 Check((bool)Call("CurrentDispatch",null,"Enabled","round-ammo",fresh),"selected one installs round ammo hooks");
 Check((bool)Get(fresh,"GenericHolsterEnabled"),"all actions on enables the separate generic holster option");
 Call("Settings",fresh,"Set","generic-holster",false);
 var copied=Activator.CreateInstance(T("Settings"));Call("Settings",copied,"CopyDefaultSideParameters",fresh);Check((int)Get(copied,"DefaultSideHorizontalMm")==-125&&(bool)Call("Settings",copied,"DefaultSideParametersEqual",fresh),"side copy and equality preserve signed field");T("Settings").GetProperty("DefaultSideHorizontalMm").SetValue(copied,-124,null);Check(!(bool)Call("Settings",copied,"DefaultSideParametersEqual",fresh),"side pending equality detects horizontal-only edit");
 var selectedWords=(uint[])Call("SettingsRegistry",null,"ConfigWords",fresh);Check(selectedWords[148]==unchecked((uint)-125)&&selectedWords[146]==1&&selectedWords[147]==0,"selected mode projects to native word");
 Call("WeaponActionModule",null,"SetAll",fresh,false);Check((int)Get(fresh,"HandheldAmmoCountingMode")==1,"all actions off preserve chosen mode");Check(!(bool)Get(fresh,"GenericHolsterEnabled"),"all actions off preserve generic holster option");Check((bool)Call("CurrentDispatch",null,"Enabled","round-ammo",fresh)&&(bool)Call("CurrentDispatch",null,"Enabled","mcx-chamber",fresh)&&(bool)Call("CurrentDispatch",null,"Enabled","modern-reload",fresh),"required reload and chamber hooks remain enabled independent of optional actions");
 Call("WeaponActionModule",null,"ResetDefaults",fresh);Check((int)Get(fresh,"ChamberCapacityThreshold")==3,"module restore defaults");
 Check((int)Get(fresh,"HandheldAmmoCountingMode")==1,"mode restore default one");Check((bool)Get(fresh,"GenericHolsterEnabled"),"generic holster reset on");Check((bool)Call("CurrentDispatch",null,"Enabled","round-ammo",fresh),"default mode installs round ammo hooks");
 Check((int)Get(fresh,"DefaultSideLoweringMm")==35&&(int)Get(fresh,"DefaultSideHorizontalMm")==0&&
  (int)Get(fresh,"DefaultSideRollMilliDegrees")==30000&&(int)Get(fresh,"DefaultSideMaxMagnificationPermille")==1500,"side restore defaults");
 var sideDefaultWords=(uint[])Call("SettingsRegistry",null,"ConfigWords",fresh);
 Check(sideDefaultWords[140]==35&&sideDefaultWords[141]==1500&&sideDefaultWords[142]==30000&&sideDefaultWords[148]==0,"side defaults projected to native ABI");
Check((int)Get(fresh,"GenericHolsterDurationMs") == 600,"holster restored DurationMs");
Check((int)Get(fresh,"GenericHolsterPitchMilliDegrees") == 20000,"holster restored PitchMilliDegrees");
Check((int)Get(fresh,"GenericHolsterAdsRollMilliDegrees") == 20000,"holster restored AdsRollMilliDegrees");
Check((int)Get(fresh,"GenericHolsterScreenRollMilliDegrees") == 13000,"holster restored ScreenRollMilliDegrees");
Check((int)Get(fresh,"GenericHolsterLoweringMm") == 650,"holster restored LoweringMm");
Check((int)Get(fresh,"GenericHolsterRetreatMm") == 280,"holster restored RetreatMm");
Check((int)Get(fresh,"GenericHolsterRotationLeadPercent") == 22,"holster restored RotationLeadPercent");
Check((int)Get(fresh,"GenericHolsterLoweringExponent") == 3,"holster restored LoweringExponent");
Check((int)Get(fresh,"GenericHolsterRetreatExponent") == 2,"holster restored RetreatExponent");
 Console.WriteLine("U16_SETTINGS_CASES="+checks);return 0;
 }catch(Exception e){Console.Error.WriteLine(e);return 1;}}
}
