using System;using System.IO;using System.Text;using System.Linq;using System.Reflection;using System.Collections.Generic;using System.Windows.Forms;using System.Web.Script.Serialization;
// Actual built Host settings/UI only. Never calls Inspect, Apply, Restore or game APIs.
class VerifyDefaultSideCrosshair {
 const BindingFlags F=BindingFlags.Public|BindingFlags.NonPublic|BindingFlags.Instance|BindingFlags.Static;
 const string Key="aim-mode-switch.default-crosshair-enabled",Prop="DefaultSideCrosshairEnabled";
 static Assembly A;static int Checks;static JavaScriptSerializer Json=new JavaScriptSerializer{MaxJsonLength=8*1024*1024};
 static Type T(string name){return A.GetType("BF2Patcher."+name,true);}
 static object Call(string type,object target,string name,params object[] args){return T(type).GetMethods(F).Single(m=>m.Name==name&&m.GetParameters().Length==args.Length).Invoke(target,args);}
 static object Get(object obj,string name){return obj.GetType().GetProperty(name,F).GetValue(obj,null);}
 static void Put(object obj,string name,object value){obj.GetType().GetProperty(name,F).SetValue(obj,value,null);}
 static object Fresh(){return Activator.CreateInstance(T("Settings"));}
 static void Check(bool value,string message){++Checks;if(!value)throw new Exception(message);}
 static object Constant(string type,string name){return T(type).GetField(name,F).GetValue(null);}
 static Dictionary<string,object> Saved(object obj){return (Dictionary<string,object>)Call("SettingsRegistry",null,"Values",obj);}
 static object Read(Dictionary<string,object> values,out string[] decisions,string olderVersion=null){
  var producer=new Dictionary<string,object>{{"productVersion",olderVersion??Constant("ReleaseInfo","ProgramVersion")},{"runtimeAbi",Constant("SettingsRegistry","ConfigVersion")},{"runtimeBuildId",new string('0',64)},{"stockSha256",Constant("EmbeddedStock","Sha256")},{"registrySha256",Constant("SettingsRegistry","Digest")},{"nativeProjectionSha256",new string('0',64)}};
  var payload=new Dictionary<string,object>{{"family","BF2-1.5-x86"},{"producer",producer},{"settings",values}};
  var result=Call("SettingsRecord",null,"ReadPayload",Encoding.UTF8.GetBytes(Json.Serialize(payload)));
  var report=result.GetType().GetField("Report",F).GetValue(result);
  decisions=((IEnumerable<string>)Get(report,"FieldDecisions")).ToArray();
  return result.GetType().GetMethod("Copy",F).Invoke(result,null);
 }
 static void Reject(Dictionary<string,object> values,string reason,string olderVersion=null){
  bool rejected=false;
  try {string[] decisions;Read(values,out decisions,olderVersion);}
  catch(TargetInvocationException e){var error=e.InnerException as InvalidDataException;rejected=error!=null&&error.Message==reason;}
  Check(rejected,"current payload rejects "+reason);
 }
 [STAThread]static int Main(string[] args){try{
  if(args.Length!=1)throw new Exception("Expected exact built Host path");
  A=Assembly.LoadFrom(Path.GetFullPath(args[0]));var fresh=Fresh();
  Check((bool)Get(fresh,Prop),"new settings default ON");
  Check((int)Constant("SettingsRegistry","SemanticRevision")>0,"declared current settings schema");
  var words=(uint[])Call("SettingsRegistry",null,"ConfigWords",fresh);
  Check(words.Length==(int)Constant("SettingsRegistry","ConfigWordCount")&&words[1]==(int)Constant("SettingsRegistry","ConfigVersion")&&words[168]==1,"current ABI preserves side crosshair ON word");
  Check(words[122]==0&&words[123]==0&&words[143]==0,"reserved slots remain zero");
  var saved=Saved(fresh);Check(saved.Count==((Array)Constant("SettingsRegistry","Fields")).Length&&(bool)saved[Key],"all current persisted fields");
  foreach(bool enabled in new[]{false,true}){
   saved[Key]=enabled;string[] decisions;var read=Read(saved,out decisions);
   Check((bool)Get(read,Prop)==enabled,"valid explicit value preserved");
   Check(decisions.Contains(Key+":RECOVERED_TABLE"),"explicit choice provenance");
   Check((bool)Saved(read)[Key]==enabled,"explicit choice re-exported");
   Check(((uint[])Call("SettingsRegistry",null,"ConfigWords",read))[168]==(enabled?1u:0u),"explicit native value");
  }
  Reject(saved,"CURRENT_PRODUCER_REQUIRED","5.0.1");
  saved.Remove(Key);Reject(saved,"CURRENT_FIELDS_REQUIRED");
  foreach(object invalid in new object[]{0,1,"false",null,.5}){saved[Key]=invalid;Reject(saved,"INVALID_CURRENT_SETTING: "+Key);}
  var changed=Fresh();Put(changed,Prop,false);Check(!(bool)Call("Settings",fresh,"DefaultSideParametersEqual",changed),"pending side parameter change detected");
  Call("Settings",fresh,"CopyDefaultSideParameters",changed);Check(!(bool)Get(fresh,Prop)&&(bool)Call("Settings",fresh,"DefaultSideParametersEqual",changed),"copy preserves OFF");
  Call("WeaponActionModule",null,"SetAll",fresh,false);Check(!(bool)Get(fresh,Prop),"optional action all-off retains side parameter");
  Call("WeaponActionModule",null,"ResetDefaults",fresh);Check((bool)Get(fresh,Prop),"module defaults restore ON");
  Put(fresh,Prop,false);
  using(var dialog=(Form)Activator.CreateInstance(T("WeaponActionsDialog"),F,null,new object[]{fresh},null)){
   var check=(CheckBox)dialog.Controls.Find("defaultSideCrosshairEnabled",true).Single();
   Check(!check.Checked,"dialog loads explicit OFF");var copy=Fresh();Call("WeaponActionsDialog",dialog,"CopyTo",copy);Check(!(bool)Get(copy,Prop),"dialog copies OFF");
   check.Checked=true;Call("WeaponActionsDialog",dialog,"CopyTo",copy);Check((bool)Get(copy,Prop),"dialog copies ON");
   check.Checked=false;var reset=(Button)dialog.Controls.Find("weaponActionDefaults",true).Single();
   typeof(Button).GetMethod("OnClick",F).Invoke(reset,new object[]{EventArgs.Empty});
   Check(check.Checked,"dialog restore defaults checks ON");Call("WeaponActionsDialog",dialog,"CopyTo",copy);Check((bool)Get(copy,Prop),"dialog default copied to draft");
   Check(!(bool)Get(fresh,Prop),"dialog edits do not mutate input before CopyTo");
  }
  Console.WriteLine(Json.Serialize(new{scope="ACTUAL_HOST_SETTINGS_AND_UNSHOWN_DIALOG",checks=Checks,passed=true,gameExecuted=false,applyCalled=false}));return 0;
 }catch(Exception error){Console.Error.WriteLine(error.ToString());return 2;}}
}
