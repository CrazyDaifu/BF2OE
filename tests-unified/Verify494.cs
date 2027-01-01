using System;using System.IO;using System.Linq;using System.Collections;using System.Collections.Generic;using System.Reflection;
class Verify494 {
 const BindingFlags F=BindingFlags.Instance|BindingFlags.Static|BindingFlags.Public|BindingFlags.NonPublic;
 static Assembly A;static int checks;
 static Type T(string n){return A.GetType("BF2Patcher."+n,true);}
 static bool Match(MethodInfo method,string name,object[] args){var p=method.GetParameters();return method.Name==name&&p.Length==args.Length&&p.Select((v,i)=>args[i]==null?!v.ParameterType.IsValueType:v.ParameterType.IsInstanceOfType(args[i])).All(v=>v);}
 static object Call(object target,string name,params object[] args){return target.GetType().GetMethods(F).Single(m=>Match(m,name,args)).Invoke(target,args);}
 static object Static(string type,string name,params object[] args){return T(type).GetMethods(F).Single(m=>Match(m,name,args)).Invoke(null,args);}
 static void Check(bool value,string name){if(!value)throw new Exception(name);checks++;Console.WriteLine("PASS "+name);}
 static object Prop(object value,string name){return value.GetType().GetProperty(name,F).GetValue(value,null);}
 static byte[] Hex(string value){return Enumerable.Range(0,value.Length/2).Select(i=>Convert.ToByte(value.Substring(i*2,2),16)).ToArray();}
 static int RawOffset(byte[] image,int rva){
  int pe=BitConverter.ToInt32(image,60),sections=BitConverter.ToUInt16(image,pe+6),table=pe+24+BitConverter.ToUInt16(image,pe+20);
  var matches=new List<int>();for(int i=0;i<sections;i++){int at=table+40*i,va=BitConverter.ToInt32(image,at+12),size=BitConverter.ToInt32(image,at+16),raw=BitConverter.ToInt32(image,at+20);if(rva>=va&&(long)rva+5<=(long)va+size)matches.Add(raw+rva-va);}
  if(matches.Count!=1||matches[0]<0||matches[0]>image.Length-5)throw new Exception("required presentation boundary lacks unique raw mapping");return matches[0];
 }
 static int Main(string[] args){try{
  A=Assembly.LoadFile(Path.GetFullPath(args[0]));var settings=Activator.CreateInstance(T("Settings"));
  Check((int)Prop(settings,"HudWidescreenMode")==0,"new settings default to widescreen HUD correction off");
  string registryPath=Path.GetFullPath(args[2]);
  var registry=new System.Web.Script.Serialization.JavaScriptSerializer().Deserialize<Dictionary<string,object>>(File.ReadAllText(registryPath));
  var registryFields=((IEnumerable)registry["fields"]).Cast<object>().Select(v=>(Dictionary<string,object>)v).ToArray();
  // The registry also documents derived/alias properties (e.g. Any); these are not independently disabled settings.
  var persistedBoolFields=registryFields.Where(field=>(bool)field["persist"]&&(string)field["type"]=="bool").ToArray();
  var fixedPolicy=(Dictionary<string,object>)registry["fixedFeaturePolicy"];
  var fixedValues=((IEnumerable)fixedPolicy["fields"]).Cast<object>().Select(v=>(Dictionary<string,object>)v).ToDictionary(v=>(string)registryFields.Single(f=>(string)f["stableKey"]==(string)v["key"])["currentProperty"],v=>v["value"]);
  Check(fixedValues.Count==11&&Equals(fixedValues["LargeAddressAware"],true)&&Equals(fixedValues["CoopBotCapEnabled"],true)&&!fixedValues.ContainsKey("RadialGesturesEnabled"),"eleven approved fixed properties with separate optional radial gestures");
  foreach(var field in (IEnumerable)T("SettingsRegistry").GetField("Fields",F).GetValue(null))if((string)field.GetType().GetField("TypeName",F).GetValue(field)=="bool")Call(field,"Set",settings,false);
  foreach(string name in new[]{"AimMode","SprintMode","CrouchMode","DirectionMode","AdsMode","AdsMouseMode","MouseFix","HealthRegenMode","HandheldAmmoCountingMode","CustomKitBotMode","HudWidescreenMode"})T("Settings").GetProperty(name,F).SetValue(settings,0,null);
  var engine=Static("FeatureEngine","Embedded");var catalog=engine.GetType().GetField("Catalog",F).GetValue(engine);
  var builder=Activator.CreateInstance(T("CurrentPeBuilder"),F,null,new[]{catalog},null);
  var validated=Activator.CreateInstance(T("ValidatedSettings"),F,null,new[]{settings},null);
  var rawSettings=settings;settings=Call(validated,"Copy");
  foreach(var field in (IEnumerable)T("SettingsRegistry").GetField("Fields",F).GetValue(null))if((string)field.GetType().GetField("TypeName",F).GetValue(field)=="bool")Check(!(bool)Call(field,"Get",rawSettings),"validation preserves raw disabled input");
  Check((int)T("Settings").GetProperty("MouseFix",F).GetValue(rawSettings,null)==0,"validation preserves raw mouse mode input");
  foreach(var pair in fixedValues)Check(Object.Equals(T("Settings").GetProperty(pair.Key,F).GetValue(settings,null),pair.Value),"production validation normalizes fixed property "+pair.Key);
  foreach(var field in persistedBoolFields)if(!fixedValues.ContainsKey((string)field["currentProperty"]))Check(!(bool)T("Settings").GetProperty((string)field["currentProperty"],F).GetValue(settings,null),"validation leaves optional bool off "+field["currentProperty"]);
  var built=Call(builder,"Build",validated);var image=(byte[])Call(built,"Copy");
  var mandatory=((IEnumerable)registry["sharedDispatchExpressions"]).Cast<object>().Select(v=>(Dictionary<string,object>)v).Where(v=>(v.ContainsKey("mandatoryInfrastructure")&&(bool)v["mandatoryInfrastructure"])||v.ContainsKey("fixedFeatureSourceExpression")).Select(v=>(string)v["group"]).ToArray();
  // Historical dispatch declaration only: current assemble/catalog has no reload-visual write.
  // This is an explicit reviewed exception, NOT an intersection with whatever the build happened to emit.
  var declarationOnly=new[]{"reload-visual"};
  foreach(string group in declarationOnly){
   Check(mandatory.Contains(group),"reviewed declaration-only group is still registered "+group);
   Check(!((IEnumerable)Prop(catalog,"Conditional")).Cast<object>().Any(p=>(string)Prop(p,"Group")==group),"declaration-only group has no conditional site; new sites require review "+group);
   Check(!((IEnumerable)Prop(catalog,"OwnedSites")).Cast<object>().Any(p=>(string)Prop(p,"Group")==group),"declaration-only group has no owned site; missing emission is not exempt "+group);
   Check((bool)Static("CurrentDispatch","Enabled",group,settings),"fixed declaration remains enabled "+group);
  }
  // presentation-shared is a historical dispatch label. Its two actual root
  // routes are unconditional catalog.Edits, not Conditional entries. Require
  // those emitted calls and their appended-payload destinations explicitly.
  foreach(var boundary in new[]{new[]{0x7f5370,0x7f4e10},new[]{0x61deb8,0x7f5360}}){
   int rva=boundary[0]-0x400000,offset=RawOffset(image,rva);var before=new byte[5];before[0]=0xe8;Buffer.BlockCopy(BitConverter.GetBytes(boundary[1]-boundary[0]-5),0,before,1,4);
   Check(image[offset]==0xe8&&!image.Skip(offset).Take(5).SequenceEqual(before),"required presentation root call emitted "+boundary[0].ToString("X"));
   int target=boundary[0]+5+BitConverter.ToInt32(image,offset+1),targetOffset=RawOffset(image,target-0x400000);
   Check(targetOffset>=(int)Prop(catalog,"BaselineLength"),"required presentation call targets appended payload "+boundary[0].ToString("X"));
   for(int k=1;k<5;k++)if(image[offset+k]!=before[k]){
    int byteOffset=offset+k;var edits=((IEnumerable)Prop(catalog,"Edits")).Cast<object>().Where(e=>byteOffset>=(int)Prop(e,"Offset")&&byteOffset<(int)Prop(e,"Offset")+((byte[])Prop(e,"NewBytes")).Length).ToArray();
    Check(edits.Length==1&&((byte[])Prop(edits[0],"NewBytes"))[byteOffset-(int)Prop(edits[0],"Offset")]==image[byteOffset]&&((byte[])Prop(edits[0],"OldBytes"))[byteOffset-(int)Prop(edits[0],"Offset")]==before[k],"required presentation changed byte has exact unconditional edit "+byteOffset);
   }
  }
  var requiredSiteGroups=mandatory.Except(declarationOnly).ToArray();
  var observed=new HashSet<string>();int sites=0;
  foreach(var patch in (IEnumerable)Prop(catalog,"Conditional")){
   string group=(string)Prop(patch,"Group");bool enabled=(bool)Static("CurrentDispatch","Enabled",group,settings);
   if(mandatory.Contains(group)){observed.Add(group);Check(enabled,"optional-off installs required group "+group);var after=Hex((string)Prop(patch,"After"));int offset=(int)Prop(patch,"Offset");Check(image.Skip(offset).Take(after.Length).SequenceEqual(after),"actual optional-off PE contains required group "+group);sites++;}
   else Check(!enabled,"optional-off dispatcher disabled "+group);
  }
  Check(sites>=5&&requiredSiteGroups.All(g=>observed.Contains(g)),"every required group has actual PE site coverage");
  var values=(Dictionary<string,object>)Static("SettingsRegistry","Values",settings);
  var countContract=(Dictionary<string,object>)registry["counts"];int expectedPersisted=Convert.ToInt32(countContract["persistedCanonicalKeys"]);
  var persistedKeys=new HashSet<string>(registryFields.Where(f=>(bool)f["persist"]).Select(f=>(string)f["stableKey"]),StringComparer.Ordinal);
  int persistedPresent=values.Keys.Count(persistedKeys.Contains),metadataCount=values.Keys.Count(k=>!persistedKeys.Contains(k));
  Check(persistedPresent==expectedPersisted&&metadataCount==0&&!values.Keys.Any(k=>k.Contains("prerequisite")),expectedPersisted+" canonical settings; no prerequisite off key");
  var read=Static("SettingsRecord","Read",image);var restored=Call(read,"Copy");
  Check((bool)Static("SettingsRegistry","Equal",settings,restored),"normalized optional-off settings survive current build/read");
  Check((int)Prop(restored,"HudWidescreenMode")==0,"roundtrip preserves explicit widescreen HUD off");
  foreach(var field in persistedBoolFields)if(!fixedValues.ContainsKey((string)field["currentProperty"]))Check(!(bool)T("Settings").GetProperty((string)field["currentProperty"],F).GetValue(restored,null),"roundtrip keeps optional bool off "+field["currentProperty"]);
  foreach(var pair in fixedValues)Check(Object.Equals(T("Settings").GetProperty(pair.Key,F).GetValue(restored,null),pair.Value),"roundtrip keeps fixed property "+pair.Key);
  var rawValues=(Dictionary<string,object>)Static("SettingsRegistry","Values",rawSettings);
  var producer=(Dictionary<string,object>)read.GetType().GetField("Producer",F).GetValue(read);
  var invalid=(byte[])Static("StrictJson","Canonical",new Dictionary<string,object>{{"family","BF2-1.5-x86"},{"producer",producer},{"settings",rawValues}});
  bool invalidRejected=false;try{Static("SettingsRecord","ReadPayload",invalid);}catch(TargetInvocationException e){invalidRejected=e.InnerException is InvalidDataException;}
  Check(invalidRejected,"a malformed same-version record with fixed features disabled is rejected");
 
  var prerequisites=((IEnumerable)registry["prerequisiteMechanisms"]).Cast<object>().Select(v=>(Dictionary<string,object>)v).ToArray();
  string[] prerequisiteNames={"蹲卧起身与奔跑衔接","输入与装备基础支持","对象状态与随机记录维护","配置、资源与关联校验","ShaderRedux Vulkan 后处理通信"};
  Check(prerequisites.Length==prerequisiteNames.Length,"registry has five prerequisite categories");
  Check(prerequisites.All(v=>v.ContainsKey("name")&&v["name"] is string&&v.ContainsKey("role")&&v["role"] is string&&!String.IsNullOrWhiteSpace((string)v["role"])),"prerequisite names and roles are populated strings");
  Check(prerequisites.Select(v=>(string)v["name"]).SequenceEqual(prerequisiteNames),"registry prerequisite categories and order match UI contract");
  var prerequisitePolicy=(Dictionary<string,object>)registry["prerequisitePolicy"];
  Check(prerequisitePolicy["persistedSwitches"] is bool&&!(bool)prerequisitePolicy["persistedSwitches"],"registry prerequisite policy remains read-only");
  var mechanisms=(KeyValuePair<string,string>[])T("PrerequisiteInfo").GetField("Mechanisms",F).GetValue(null);
  Check(mechanisms.SequenceEqual(prerequisites.Select(v=>new KeyValuePair<string,string>((string)v["name"],(string)v["role"]))),"compiled prerequisite list exactly matches registry name-role projection");
  var bridge=mechanisms.Last();
  var bridgeHelp=(string)Static("EnglishText","Translate",bridge.Value);
  Check((string)Static("EnglishText","Translate",bridge.Key)=="ShaderRedux Vulkan post-processing bridge"
   &&bridgeHelp.Contains("V1 render callbacks")&&bridgeHelp.Contains("Stock Direct3D 9"),"ShaderRedux prerequisite has English compatibility guidance");
  string profile=Path.GetFullPath(args[1]);string report=(string)Static("ApplyService","CheckWeaponProfile",profile,(object)null);
  Check(report.Contains("[PROFILE PASS]")&&report.Contains("[REGISTERED]")&&report.Contains("[GAME BINDING NOT TESTED]")&&report.Contains("[SOUND RUNTIME NOT CHECKED]"),"actual ApplyService to embedded production text-parser helper, with runtime boundaries");
  string prefix=Path.Combine(Path.GetTempPath(),"bf2oe-profile-"+Guid.NewGuid().ToString("N"));
  string bad=prefix+"-bad.ini",upper=prefix+"-case.INI",retired=prefix+".con";
  try{
   string text="rem minimal current profile\nLens.Magnification\n";
   File.WriteAllText(upper,text,new System.Text.UTF8Encoding(false));
   string extensionReport=(string)Static("ApplyService","CheckWeaponProfile",upper,(object)null);
   Check(extensionReport.Contains("[PROFILE PASS]"),"preflight accepts the INI extension case insensitively");
   Check(File.ReadAllText(upper)==text,"offline Profile check preserves valid user bytes");
   File.WriteAllText(retired,text,new System.Text.UTF8Encoding(false));
   bool retiredRejected=false;
   try{Static("ApplyService","CheckWeaponProfile",retired,(object)null);}
   catch(TargetInvocationException error){if(!(error.InnerException is InvalidDataException))throw;retiredRejected=true;}
   Check(retiredRejected&&File.ReadAllText(retired)==text,"preflight rejects retired CON paths and preserves their bytes");
   string legacy="{\"version\":1,\"weapon\":\"usrif_mk47\"}";
   File.WriteAllText(bad,legacy,new System.Text.UTF8Encoding(false));
   string badReport=(string)Static("ApplyService","CheckWeaponProfile",bad,(object)null);
   Check(badReport.Contains("[PROFILE ERROR]")&&badReport.Contains("legacy JSON profiles are not supported"),"old JSON is explicitly rejected even with INI extension");
   Check(((byte[])Call(Call(builder,"Build",validated),"Copy")).Length>0,"optional Profile report does not block current PE build");
   Check(File.ReadAllText(bad)==legacy,"offline Profile check preserves rejected user bytes");
   File.WriteAllText(bad,text+"Action.reload.typo reload\n",new System.Text.UTF8Encoding(false));
   string commandReport=(string)Static("ApplyService","CheckWeaponProfile",bad,(object)null);
   Check(commandReport.Contains("[PROFILE ERROR]")&&commandReport.Contains("Command: Action.reload.typo")&&commandReport.Contains(":3:1 byte="),"text diagnostic exposes source line, column and command");
  }finally{File.Delete(bad);File.Delete(upper);File.Delete(retired);}
  Console.WriteLine("V494_CHECKS="+checks);Console.WriteLine("GUI_ENTRY_NOT_RUN; GAME_NOT_RUN");return 0;
 }catch(Exception e){Console.Error.WriteLine(e);return 1;}}
}
