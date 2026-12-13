// Runs actual Host Apply against disposable BF2.exe copies and a fixture-local ownership journal.
using System;using System.IO;using System.Linq;using System.Collections;using System.Collections.Generic;using System.Reflection;using System.Security.Cryptography;using System.Text;using System.Web.Script.Serialization;
class VerifyManagedCompanionUpgrade {
 const BindingFlags F=BindingFlags.Public|BindingFlags.NonPublic|BindingFlags.Instance|BindingFlags.Static;static Assembly A;static int passed;static readonly List<string> cases=new List<string>();
 static Type T(string n){return A.GetType("BF2Patcher."+n,true);}static object Member(object o,string n){var f=o.GetType().GetField(n,F);if(f!=null)return f.GetValue(o);var p=o.GetType().GetProperty(n,F);if(p!=null)return p.GetValue(o,null);throw new MissingMemberException(o.GetType().FullName,n);}
 static void Set(object o,string n,object value){var f=o.GetType().GetField(n,F);if(f!=null){f.SetValue(o,value);return;}var p=o.GetType().GetProperty(n,F);if(p!=null){p.SetValue(o,value,null);return;}throw new MissingMemberException(o.GetType().FullName,n);}
 static object Invoke(object o,string n,params object[] a){try{return o.GetType().GetMethods(F).Single(m=>m.Name==n&&m.GetParameters().Length==a.Length).Invoke(o,a);}catch(TargetInvocationException e){Console.Error.WriteLine("INNER_TYPE="+e.InnerException.GetType().FullName);Console.Error.WriteLine("INNER_MESSAGE_BASE64="+Convert.ToBase64String(Encoding.UTF8.GetBytes(e.InnerException.Message)));throw e.InnerException;}}
 static object Static(string t,string n,params object[] a){try{return T(t).GetMethods(F).Single(m=>m.Name==n&&m.GetParameters().Length==a.Length).Invoke(null,a);}catch(TargetInvocationException e){Console.Error.WriteLine("INNER_TYPE="+e.InnerException.GetType().FullName);Console.Error.WriteLine("INNER_MESSAGE_BASE64="+Convert.ToBase64String(Encoding.UTF8.GetBytes(e.InnerException.Message)));throw e.InnerException;}}
 static void Check(bool ok,string name){if(!ok)throw new Exception("FAIL "+name);passed++;cases.Add(name);Console.WriteLine("PASS "+name);}
 static string P(string root,string relative){return Path.Combine(root,relative.Replace('/',Path.DirectorySeparatorChar));}
 static byte[] Embedded(string name){using(var s=A.GetManifestResourceStream(name)){if(s==null)throw new InvalidDataException("Missing embedded resource "+name);using(var m=new MemoryStream()){s.CopyTo(m);return m.ToArray();}}}
 static string Hash(byte[] b){using(var h=SHA256.Create())return BitConverter.ToString(h.ComputeHash(b)).Replace("-","").ToLowerInvariant();}
 static void Write(string root,string relative,byte[] bytes){string path=P(root,relative);Directory.CreateDirectory(Path.GetDirectoryName(path));File.WriteAllBytes(path,bytes);}
 static object Engine(){var packed=Static("FeatureEngine","Embedded");var catalog=Member(packed,"Catalog");var engine=Activator.CreateInstance(T("FeatureEngine"),F,null,new object[]{catalog,(Action<string>)(x=>{})},null);return engine;}
 static object Inspect(object engine,string exe){return Invoke(engine,"InspectFile",exe);}
 static object[] Apply(object engine,string exe,int hud,bool ai,bool async){var inspection=Inspect(engine,exe);var settings=Member(inspection,"Config");Set(settings,"HudWidescreenMode",hud);Set(settings,"AiEnhancementEnabled",ai);Set(settings,"AiAsyncEnabled",async);var result=Invoke(engine,"ChangeFileSettings",exe,settings,Member(inspection,"SHA256"));return new object[]{result,settings};}
 static object ReadSnapshot(string path,int limit){var m=T("WindowsFileOps").GetMethods(F).Single(x=>x.Name=="Read"&&x.GetParameters().Length==2);return m.Invoke(null,new object[]{path,limit});}
 static object Request(string root,string role,string relative,byte[] bytes){string path=role=="exe"?P(root,"BF2.exe"):P(root,relative);var before=ReadSnapshot(path,role=="exe"?128*1024*1024:256*1024*1024);return Activator.CreateInstance(T("ParticipantRequest"),F,null,new object[]{role,relative,before,bytes,null,null,false},null);}
 static void SeedOldOwnership(string root,string exeSource,string dllSource,string loaderSource,string aiSource){
  var exe=File.ReadAllBytes(exeSource);File.WriteAllBytes(P(root,"BF2.exe"),exe);Write(root,"BF2OE/bin/hud/HudCorrective.dll",File.ReadAllBytes(dllSource));Write(root,"BF2OE/bin/hud/HudCorrectiveLoader.exe",File.ReadAllBytes(loaderSource));Write(root,"BF2OE/bin/AIDLL.dll",File.ReadAllBytes(aiSource));
  var binding=Static("InstallationBinding","Read",P(root,"BF2.exe"));var requests=(IList)Activator.CreateInstance(typeof(List<>).MakeGenericType(T("ParticipantRequest")));
  requests.Add(Request(root,"resource","BF2OE/bin/hud/HudCorrective.dll",File.ReadAllBytes(dllSource)));
  requests.Add(Request(root,"resource","BF2OE/bin/hud/HudCorrectiveLoader.exe",File.ReadAllBytes(loaderSource)));
  requests.Add(Request(root,"resource","BF2OE/bin/AIDLL.dll",File.ReadAllBytes(aiSource)));
  requests.Add(Request(root,"exe","BF2.exe",exe));
  var coordinator=Activator.CreateInstance(T("TransactionCoordinator"),F,null,new object[]{null,(Action<string>)(x=>{})},null);
  var commit=Invoke(coordinator,"Execute",binding,requests,"current",new string('a',64),new string('b',64),null,null);
  Check((bool)Member(commit,"Success"),"fixture-local-old-modifier-owner-journal-committed");
 }
 static void VerifyActualTargetOwnership(string exe,string dll,string loader,string ai){
  var binding=Static("InstallationBinding","Read",exe);var coordinator=Activator.CreateInstance(T("TransactionCoordinator"),F,null,new object[]{null,(Action<string>)(x=>{})},null);
  foreach(var pair in new[]{new{Path=dll,Relative="BF2OE/bin/hud/HudCorrective.dll"},new{Path=loader,Relative="BF2OE/bin/hud/HudCorrectiveLoader.exe"},new{Path=ai,Relative="BF2OE/bin/AIDLL.dll"}}){
   var snapshot=ReadSnapshot(pair.Path,256*1024*1024);bool owned=(bool)Invoke(coordinator,"OwnsCommittedResource",binding,pair.Relative,snapshot);object identity=Member(snapshot,"Identity");
   Console.WriteLine("TARGET_FILE "+pair.Relative+" sha256="+Member(snapshot,"SHA256")+" length="+Member(snapshot,"Length")+" id="+Member(identity,"Volume")+":"+Member(identity,"Index")+" write="+Member(snapshot,"WriteFileTime")+" committedCurrentOwner="+owned);
   Check(owned,"actual-G-target-file-exact-committed-current-owner-"+pair.Relative);
  }
 }
 static void AssertInstalled(object engine,string root,bool async){
  string dll=P(root,"BF2OE/bin/hud/HudCorrective.dll"),loader=P(root,"BF2OE/bin/hud/HudCorrectiveLoader.exe");
  Check(File.Exists(dll)&&Hash(File.ReadAllBytes(dll))==Hash(Embedded("BF2OE.HudCorrective.dll")),"current-HUD-helper-deployed");
  Check(File.Exists(loader)&&Hash(File.ReadAllBytes(loader))==Hash(Embedded("BF2OE.HudCorrectiveLoader.exe")),"current-HUD-loader-deployed");
  string ai=async?"BF2OE/bin/ai-async/AIDLL.dll":"BF2OE/bin/AIDLL.dll";string embedded=async?"BF2OE.AIDLL.Async004E.dll":"BF2OE.AIDLL.V022.dll";
  Check(File.Exists(P(root,ai))&&Hash(File.ReadAllBytes(P(root,ai)))==Hash(Embedded(embedded)),"current-AI-companion-deployed-"+(async?"async":"sync"));
  if(async)Check(!File.Exists(P(root,"BF2OE/bin/AIDLL.dll"))&&File.Exists(P(root,"BF2OE/AIService/PRODUCT_RUNTIME_MANIFEST.json"))&&Directory.GetFiles(P(root,"BF2OE/AIService"),"*",SearchOption.AllDirectories).Length==1301,"complete-current-AIService-runtime-deployed");
 }
 static void VerifySettings(object engine,string exe,object expected,string label){var normalized=Activator.CreateInstance(T("ValidatedSettings"),F,null,new object[]{expected},null);expected=Invoke(normalized,"Copy");var actual=Member(Inspect(engine,exe),"Config");bool equal=(bool)Static("SettingsRegistry","Equal",expected,actual);Check(equal,label+"-settings-retained-through-stock-rebuild");}
 static void Fresh(string root){Directory.CreateDirectory(root);string exe=P(root,"BF2.exe");File.WriteAllBytes(exe,(byte[])Static("EmbeddedStock","Read"));var engine=Engine();var applied=Apply(engine,exe,2,true,false);AssertInstalled(engine,root,false);VerifySettings(engine,exe,applied[1],"first-apply");
  string unowned=P(root,"AIDLL.dll");byte[] sentinel=Encoding.ASCII.GetBytes("user-managed-root-ai");File.WriteAllBytes(unowned,sentinel);var check=Inspect(engine,exe);Check(File.ReadAllBytes(unowned).SequenceEqual(sentinel),"root-user-managed-AI-left-untouched");
 }
 static void Upgrade(string root,string exeSource,string oldDll,string oldLoader,string oldAi){Directory.CreateDirectory(root);SeedOldOwnership(root,exeSource,oldDll,oldLoader,oldAi);var engine=Engine();var applied=Apply(engine,P(root,"BF2.exe"),2,true,true);AssertInstalled(engine,root,true);VerifySettings(engine,P(root,"BF2.exe"),applied[1],"strong-compat-upgrade");
  var latest=Inspect(engine,P(root,"BF2.exe"));var config=Member(latest,"Config");var again=Invoke(engine,"ChangeFileSettings",P(root,"BF2.exe"),config,Member(latest,"SHA256"));Check(Member(again,"AfterSHA256")!=null,"repeat-apply-completes");AssertInstalled(engine,root,true);VerifySettings(engine,P(root,"BF2.exe"),config,"repeat-apply");
 }
 static void Unknown(string root){Directory.CreateDirectory(root);string exe=P(root,"BF2.exe");File.WriteAllBytes(exe,(byte[])Static("EmbeddedStock","Read"));byte[] sentinel=Encoding.ASCII.GetBytes("third-party-HUD-helper");Write(root,"BF2OE/bin/hud/HudCorrective.dll",sentinel);var engine=Engine();bool blocked=false;try{Apply(engine,exe,2,false,false);}catch(IOException e){blocked=e.Message.Contains("HUD helper drift/unowned file");}Check(blocked&&File.ReadAllBytes(P(root,"BF2OE/bin/hud/HudCorrective.dll")).SequenceEqual(sentinel),"unknown-third-party-HUD-file-preserved-and-blocks-apply");
  Directory.Delete(root,true);Directory.CreateDirectory(root);File.WriteAllBytes(exe,(byte[])Static("EmbeddedStock","Read"));byte[] ai=Encoding.ASCII.GetBytes("third-party-AI-component");Write(root,"BF2OE/bin/ai-async/AIDLL.dll",ai);blocked=false;try{Apply(engine,exe,0,true,true);}catch(IOException e){blocked=e.Message.Contains("Unowned AI companion blocks Apply");}Check(blocked&&File.ReadAllBytes(P(root,"BF2OE/bin/ai-async/AIDLL.dll")).SequenceEqual(ai),"unknown-third-party-AI-file-preserved-and-blocks-apply");
 }
 static int Main(string[] args){string root=Path.GetFullPath(args[5]);string reportPath=Path.GetFullPath(args[6]);try{A=Assembly.LoadFrom(Path.GetFullPath(args[0]));VerifyActualTargetOwnership(args[1],args[2],args[3],args[4]);Fresh(Path.Combine(root,"fresh"));Upgrade(Path.Combine(root,"upgrade"),args[1],args[2],args[3],args[4]);Unknown(Path.Combine(root,"unknown"));var report=new{status="PASS",cases=cases.ToArray(),count=passed,scope="actual ApplyService on independent BF2.exe copies; fixture-local transaction ownership; no game or G: writes"};Directory.CreateDirectory(Path.GetDirectoryName(reportPath));File.WriteAllText(reportPath,new JavaScriptSerializer().Serialize(report),new UTF8Encoding(false));Console.WriteLine("FIXTURE_RESULT="+new JavaScriptSerializer().Serialize(report));return 0;}catch(Exception e){Console.Error.WriteLine(e);return 1;}finally{if(Directory.Exists(root))Directory.Delete(root,true);}}
}
