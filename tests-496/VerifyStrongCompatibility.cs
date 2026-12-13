// Actual Host reflection tests. All writable targets are inside the supplied,
// initially empty project-temp fixture root. No game discovery or execution.
// Usage: VerifyStrongCompatibility.exe <Host.exe> <fixture-root> [report.json]
using System;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Collections;
using System.Collections.Generic;
using System.Reflection;
using System.Security.Cryptography;
using System.Text;
using System.Web.Script.Serialization;

internal static class VerifyStrongCompatibility {
 const BindingFlags F=BindingFlags.Public|BindingFlags.NonPublic|BindingFlags.Instance|BindingFlags.Static;
 const string ServiceRoot="BF2OE/AIService";
 const string Manifest=ServiceRoot+"/PRODUCT_RUNTIME_MANIFEST.json";
 const string Retired=ServiceRoot+"/runtime/python/Lib/retired-member.py";
 const string HudDll="BF2OE/bin/hud/HudCorrective.dll",HudLoader="BF2OE/bin/hud/HudCorrectiveLoader.exe",AsyncDll="BF2OE/bin/ai-async/AIDLL.dll";
 static readonly JavaScriptSerializer Json=new JavaScriptSerializer{MaxJsonLength=8*1024*1024};
 static readonly List<string> Cases=new List<string>();
 static readonly Dictionary<string,object> Details=new Dictionary<string,object>();
 static Assembly A;
 static string Fixture;

 static Type T(string name){return A.GetType("BF2Patcher."+name,true);}
 static object Member(object value,string name){var field=value.GetType().GetField(name,F);if(field!=null)return field.GetValue(value);var property=value.GetType().GetProperty(name,F);if(property!=null)return property.GetValue(value,null);throw new MissingMemberException(value.GetType().FullName,name);}
 static object StaticMember(string type,string name){var field=T(type).GetField(name,F);if(field!=null)return field.GetValue(null);var property=T(type).GetProperty(name,F);if(property!=null)return property.GetValue(null,null);throw new MissingMemberException(type,name);}
 static void Set(object value,string name,object next){var field=value.GetType().GetField(name,F);if(field!=null){field.SetValue(value,next);return;}var property=value.GetType().GetProperty(name,F);if(property!=null){property.SetValue(value,next,null);return;}throw new MissingMemberException(value.GetType().FullName,name);}
 static object Call(MethodInfo method,object target,object[] args){try{return method.Invoke(target,args);}catch(TargetInvocationException error){throw error.InnerException;}}
 static object Invoke(object target,string name,params object[] args){return Call(target.GetType().GetMethods(F).Single(m=>m.Name==name&&m.GetParameters().Length==args.Length),target,args);}
 static object Static(string type,string name,params object[] args){return Call(T(type).GetMethods(F).Single(m=>m.Name==name&&m.GetParameters().Length==args.Length),null,args);}
 static object New(string type,params object[] args){return Activator.CreateInstance(T(type),F&~BindingFlags.Static,null,args,null);}
 static void Check(bool ok,string name){if(!ok)throw new InvalidOperationException("FAIL "+name);Cases.Add(name);Console.WriteLine("PASS "+name);}
 static string Hash(byte[] bytes){using(var sha=SHA256.Create())return BitConverter.ToString(sha.ComputeHash(bytes)).Replace("-","").ToLowerInvariant();}
 static byte[] Embedded(string name){using(var stream=A.GetManifestResourceStream(name)){if(stream==null)throw new InvalidDataException("Missing Host embedded resource: "+name);using(var output=new MemoryStream()){stream.CopyTo(output);return output.ToArray();}}}
 static string Full(string path){return Path.GetFullPath(path).TrimEnd(Path.DirectorySeparatorChar,Path.AltDirectorySeparatorChar);}
 static bool Under(string root,string path){return Full(path).StartsWith(Full(root)+Path.DirectorySeparatorChar,StringComparison.OrdinalIgnoreCase);}
 static string P(string root,string relative){string path=Path.GetFullPath(Path.Combine(root,relative.Replace('/',Path.DirectorySeparatorChar)));if(!Under(root,path))throw new InvalidDataException("Fixture relative path escapes root: "+relative);return path;}
 static void Write(string root,string relative,byte[] bytes){string path=P(root,relative);Directory.CreateDirectory(Path.GetDirectoryName(path));File.WriteAllBytes(path,bytes);}
 static bool Same(string root,string relative,byte[] expected){string path=P(root,relative);return File.Exists(path)&&File.ReadAllBytes(path).SequenceEqual(expected);}
 static void PrepareRoot(string root){
  bool belowTemp=false;for(string at=Path.GetDirectoryName(Full(root));at!=null;at=Path.GetDirectoryName(at))if(String.Equals(Path.GetFileName(at),"temp",StringComparison.OrdinalIgnoreCase)){belowTemp=true;break;}
  if(!belowTemp)throw new ArgumentException("fixture-root must be beneath a directory named temp");
  for(string at=Full(root);at!=null;at=Path.GetDirectoryName(at))if(Directory.Exists(at)&&(File.GetAttributes(at)&FileAttributes.ReparsePoint)!=0)throw new IOException("Fixture path contains a reparse point: "+at);
  if(Directory.Exists(root)&&Directory.EnumerateFileSystemEntries(root).Any())throw new IOException("Use a new or empty fixture root; existing data is never deleted");
  Directory.CreateDirectory(root);
 }
 static bool FixtureProcessRunning;static int FixtureProcessGuardChecks;
 static void RequireFixtureProcessStopped(string path){if(!Under(Fixture,path)&&!String.Equals(Full(path),Full(Fixture),StringComparison.OrdinalIgnoreCase))throw new IOException("Process guard escaped fixture");FixtureProcessGuardChecks++;if(FixtureProcessRunning)throw new IOException("Fixture target process is running.");}
 static void VerifyFixtureProcessGuard(string path){FixtureProcessRunning=true;bool blocked=false;try{RequireFixtureProcessStopped(path);}catch(IOException){blocked=true;}Check(blocked,"fixture-process-guard-rejects-running-target");FixtureProcessRunning=false;int before=FixtureProcessGuardChecks;RequireFixtureProcessStopped(path);Check(FixtureProcessGuardChecks==before+1,"fixture-process-guard-allows-stopped-target");}
 static object Engine(){var packed=Static("FeatureEngine","Embedded");var engine=New("FeatureEngine",Member(packed,"Catalog"),(Action<string>)RequireFixtureProcessStopped);Set(engine,"ResourceOverwriteConfirmation",(Func<string[],bool>)(paths=>true));return engine;}
 static object Inspect(object engine,string exe){return Invoke(engine,"InspectFile",exe);}
 static object Normalized(object settings){return Invoke(New("ValidatedSettings",settings),"Copy");}
 static bool Equal(object a,object b){return (bool)Static("SettingsRegistry","Equal",a,b);}
 static object MinimalSettings(){
  var settings=New("Settings");
  foreach(var field in (IEnumerable)StaticMember("SettingsRegistry","Fields"))if((string)Member(field,"TypeName")=="bool")Invoke(field,"Set",settings,false);
  foreach(string property in new[]{"AimMode","SprintMode","CrouchMode","DirectionMode","AdsMode","AdsMouseMode","HealthRegenMode"})Set(settings,property,0);
  Set(settings,"AdsPercent",175);Set(settings,"JetpackFuelMs",6000);Set(settings,"HudWidescreenMode",2);Set(settings,"AiEnhancementEnabled",true);Set(settings,"AiAsyncEnabled",true);
  return Normalized(settings);
 }
 static object Apply(object engine,string exe,object settings){var inspected=Inspect(engine,exe);return Invoke(engine,"ChangeFileSettings",exe,settings,Member(inspected,"SHA256"));}
 static bool AiPending(object inspection){return (bool)Static("ResourcePlanner","AiLayoutPending",Member(inspection,"Snapshot"),true,true);}
 static object Binding(string root){return Static("InstallationBinding","Read",P(root,"BF2.exe"));}
 static IList ServicePlan(string root){return (IList)Static("AiServiceResources","Plan",Binding(root),true,null);}
 static object FindRequest(IList requests,string relative){return requests.Cast<object>().Single(r=>String.Equals((string)Member(r,"RelativePath"),relative,StringComparison.OrdinalIgnoreCase));}
 static void VerifyPlanOnlyManifest(string root,byte[] expected,string label){
  var plan=ServicePlan(root);Check(plan.Count==1,label+"-only-current-manifest-needs-write");
  var request=FindRequest(plan,Manifest);var expectedOutput=New("FileSnapshot");
  Set(expectedOutput,"Length",expected.Length);Set(expectedOutput,"SHA256",Hash(expected));
  Check(!(bool)Member(request,"Remove")&&(bool)Invoke(request,"MatchesOutput",expectedOutput),label+"-uses-current-embedded-manifest");
 }
 static Dictionary<string,byte[]> ExtractRuntime(string root){
  var files=new Dictionary<string,byte[]>(StringComparer.OrdinalIgnoreCase);
  using(var bytes=new MemoryStream(Embedded("AIService.runtime.zip"),false))using(var zip=new ZipArchive(bytes,ZipArchiveMode.Read,false)){
   foreach(var entry in zip.Entries){if(String.IsNullOrEmpty(entry.Name))continue;if(entry.Length>256L*1024*1024)throw new InvalidDataException("Oversized runtime fixture member");
    using(var input=entry.Open())using(var output=new MemoryStream()){input.CopyTo(output);var data=output.ToArray();files.Add(entry.FullName,data);Write(root,ServiceRoot+"/"+entry.FullName,data);}
   }
  }
  Check(files.ContainsKey("PRODUCT_RUNTIME_MANIFEST.json"),"Host-runtime-archive-has-manifest");Details["runtimeMembersIncludingManifest"]=files.Count;return files;
 }
 static void VerifyNoBackupArtifacts(string root,string label){
  Check(!Directory.Exists(P(root,"BF2-Patcher-Backups")),label+"-no-legacy-backup-directory");
  Check(!Directory.Exists(P(root,"BF2OE/.apply")),label+"-no-pending-write-material");
 }
 static byte[] MainUpgrade(string root){
  Directory.CreateDirectory(root);Write(root,"BF2.exe",(byte[])Static("EmbeddedStock","Read"));var files=ExtractRuntime(root);
  string damaged="source/candidates/ai-joint-cancel-race-20261024/product_controller.py";
  Check(files.ContainsKey(damaged),"current-controller-present-in-Host-runtime");
  string missing=files.Keys.Where(x=>x.StartsWith("runtime/python/Lib/",StringComparison.Ordinal)&&x.EndsWith(".py",StringComparison.Ordinal)).OrderBy(x=>x,StringComparer.Ordinal).First();
  byte[] currentManifest=files["PRODUCT_RUNTIME_MANIFEST.json"],retiredBefore=Encoding.UTF8.GetBytes("historical member with arbitrary changed bytes\r\n");
  var oldManifest=Json.Deserialize<Dictionary<string,object>>(Encoding.UTF8.GetString(currentManifest));var oldRows=((IEnumerable)oldManifest["files"]).Cast<object>().ToList();
  oldRows.Add(new Dictionary<string,object>{{"path",Retired.Substring(ServiceRoot.Length+1)},{"bytes",1},{"sha256",new string('0',64)}});oldManifest["files"]=oldRows.ToArray();
  Write(root,Manifest,Encoding.UTF8.GetBytes(Json.Serialize(oldManifest)));Write(root,Retired,retiredBefore);
  Write(root,ServiceRoot+"/"+damaged,Encoding.UTF8.GetBytes("damaged-current-controller"));File.Delete(P(root,ServiceRoot+"/"+missing));
  foreach(string path in new[]{HudDll,HudLoader,AsyncDll,"BF2OE/bin/AIDLL.dll"})Write(root,path,Encoding.UTF8.GetBytes("unknown managed output "+path));
  byte[] userRoot=Encoding.UTF8.GetBytes("user-owned root AIDLL stays unchanged");Write(root,"AIDLL.dll",userRoot);
  var engine=Engine();Check(AiPending(Inspect(engine,P(root,"BF2.exe"))),"damaged-existing-AI-layout-is-pending");
  VerifyFixtureProcessGuard(P(root,"BF2.exe"));int processGuardChecks=FixtureProcessGuardChecks;var settings=MinimalSettings();var result=Apply(engine,P(root,"BF2.exe"),settings);Check(FixtureProcessGuardChecks>processGuardChecks,"actual-Apply-uses-injected-fixture-process-guard");
  Check((string)Member(result,"AfterSHA256")==Hash(File.ReadAllBytes(P(root,"BF2.exe"))),"actual-Apply-output-hash-matches");
  Check(Same(root,ServiceRoot+"/"+damaged,files[damaged])&&Same(root,ServiceRoot+"/"+missing,files[missing]),"actual-Apply-repairs-changed-and-missing-runtime-members");
  Check(Same(root,Manifest,currentManifest)&&!File.Exists(P(root,Retired)),"actual-Apply-updates-manifest-and-removes-retired-member");
  Check(Directory.GetFiles(P(root,ServiceRoot),"*",SearchOption.AllDirectories).Length==files.Count,"runtime-member-count-is-current-not-hardcoded");
  Check(Same(root,HudDll,Embedded("BF2OE.HudCorrective.dll"))&&Same(root,HudLoader,Embedded("BF2OE.HudCorrectiveLoader.exe")),"unknown-managed-HUD-pair-updated-directly");
  Check(Same(root,AsyncDll,Embedded("BF2OE.AIDLL.Async004E.dll"))&&!File.Exists(P(root,"BF2OE/bin/AIDLL.dll")),"unknown-managed-AI-selection-updated-directly");
  Check(Same(root,"AIDLL.dll",userRoot),"user-root-AIDLL-remains-untouched");
  var fresh=Inspect(engine,P(root,"BF2.exe"));Check(Equal(Member(fresh,"Config"),settings)&&!AiPending(fresh),"current-settings-roundtrip-and-AI-layout-not-pending");
  VerifyNoBackupArtifacts(root,"actual-upgrade");
  Check(!Directory.Exists(P(root,"BF2OE.CPython27")),"ordinary-apply-does-not-install-private-Python");
  // Only plans follow. They perform no second 1300-member deployment.
  Write(root,Manifest,Encoding.UTF8.GetBytes("{broken manifest"));VerifyPlanOnlyManifest(root,currentManifest,"broken-manifest-repair");
  File.Delete(P(root,Manifest));VerifyPlanOnlyManifest(root,currentManifest,"missing-manifest-repair");Write(root,Manifest,currentManifest);
  Check(ServicePlan(root).Count==0,"correct-runtime-has-empty-update-plan");
  Write(root,ServiceRoot+"/"+damaged,Encoding.UTF8.GetBytes("new explicit fixture corruption"));Check(AiPending(Inspect(engine,P(root,"BF2.exe"))),"current-file-corruption-makes-AI-layout-pending");
  Write(root,ServiceRoot+"/"+damaged,files[damaged]);Check(!AiPending(Inspect(engine,P(root,"BF2.exe"))),"restored-current-file-clears-AI-layout-pending");
  Details["damagedRuntimeMember"]=damaged;Details["missingRuntimeMember"]=missing;
  return File.ReadAllBytes(P(root,"BF2.exe"));
 }
 static uint U32(byte[] b,int at){return BitConverter.ToUInt32(b,at);}
 static void Put32(byte[] b,int at,uint value){Buffer.BlockCopy(BitConverter.GetBytes(value),0,b,at,4);}
 static byte[] ChangeFamilyAndSections(byte[] original){
  var b=(byte[])original.Clone();b[0x30000]^=0x40; // One of three family anchors may differ on replaceable images.
  int nt=(int)U32(b,60),optional=nt+24,table=optional+BitConverter.ToUInt16(b,nt+20),count=BitConverter.ToUInt16(b,nt+6);uint alignment=U32(b,optional+32);
  for(int i=0;i<count;++i){int at=table+i*40;var name=Encoding.ASCII.GetBytes(".fixture");Buffer.BlockCopy(name,0,b,at,8);if(Math.Max(U32(b,at+8),U32(b,at+16))!=0)Put32(b,at+12,checked(U32(b,at+12)+alignment));}
  Put32(b,optional+56,checked(U32(b,optional+56)+alignment));return b;
 }
 static void SettingsCompatibility(string mainRoot,string fallbackRoot,byte[] good){
  var expected=Normalized(New("Settings"));var changed=ChangeFamilyAndSections(good);
  Check(Static("PeDiskMap","Read",changed)!=null,"changed-family-and-virtual-section-layout-remains-structurally-valid");
  Write(mainRoot,"BF2.exe",changed);var engine=Engine();var inspection=Inspect(engine,P(mainRoot,"BF2.exe"));
  Check((bool)Member(inspection,"Supported")&&Equal(Member(inspection,"Config"),expected),"actual-Inspect-defaults-target-with-changed-body");
  Check(!(bool)Member(Member(inspection,"SettingsRecovery"),"ImageBindingMatches"),"changed-body-invalidates-binding");
  Apply(engine,P(mainRoot,"BF2.exe"),Member(inspection,"Config"));var rebuilt=Inspect(engine,P(mainRoot,"BF2.exe"));
  Check((bool)Member(rebuilt,"RuntimeDiagnosticsCapability")&&Equal(Member(rebuilt,"Config"),expected),"actual-Apply-rebuilds-current-image-with-default-settings");
  byte[] badLayout=(byte[])good.Clone();int optional=(int)U32(badLayout,60)+24;Put32(badLayout,optional+36,3);
  bool strictRejected=false;try{Static("PeDiskMap","Read",badLayout);}catch(InvalidDataException){strictRejected=true;}Check(strictRejected&&(bool)Static("Bf2150Identity","CanReplace",badLayout),"fixture-has-bad-layout-but-valid-basic-PE32-header");
  Check(Equal(Invoke(Static("SettingsRecord","Read",badLayout),"Copy"),expected),"unreadable-PE-layout-previews-default-settings");
  Directory.CreateDirectory(fallbackRoot);Write(fallbackRoot,"BF2.exe",badLayout);
  byte[] unknownSidecar=Encoding.UTF8.GetBytes("<?xml version=\"1.0\"?><assembly xmlns=\"urn:schemas-microsoft-com:asm.v1\" manifestVersion=\"1.0\"><description>fixture unknown sidecar</description></assembly>");
  Write(fallbackRoot,"BF2.exe.manifest",unknownSidecar);var fallbackEngine=Engine();var preserved=Inspect(fallbackEngine,P(fallbackRoot,"BF2.exe"));
  Check((bool)Member(preserved,"Supported")&&Equal(Member(preserved,"Config"),expected),"actual-Inspect-uses-defaults-with-bad-layout");

  Check(Same(fallbackRoot,"BF2.exe.manifest",unknownSidecar),"unknown-sidecar-does-not-block-Inspect-and-remains-untouched");
  badLayout[badLayout.Length-1]^=0x01;Write(fallbackRoot,"BF2.exe",badLayout);var defaults=Normalized(New("Settings"));
  var fallback=Inspect(fallbackEngine,P(fallbackRoot,"BF2.exe"));Check((bool)Member(fallback,"Supported")&&Equal(Member(fallback,"Config"),defaults),"bad-footer-and-bad-layout-recover-defaults-without-blocking");
  byte[] blockedHistory=Encoding.UTF8.GetBytes("existing file blocks the obsolete backup root");
  Write(fallbackRoot,"BF2-Patcher-Backups",blockedHistory);
  using(var oldPath=File.Open(P(fallbackRoot,"BF2-Patcher-Backups"),FileMode.Open,FileAccess.Read,FileShare.None))
   Apply(fallbackEngine,P(fallbackRoot,"BF2.exe"),Member(fallback,"Config"));
  Check(Same(fallbackRoot,"BF2-Patcher-Backups",blockedHistory),"locked-legacy-backup-path-ignored-and-preserved");
  VerifyNoBackupArtifacts(fallbackRoot,"fallback-upgrade");
  var output=File.ReadAllBytes(P(fallbackRoot,"BF2.exe"));var final=Inspect(fallbackEngine,P(fallbackRoot,"BF2.exe"));
  Check(Static("PeDiskMap","Read",output)!=null&&(bool)Member(final,"RuntimeDiagnosticsCapability")&&Equal(Member(final,"Config"),defaults),"actual-Apply-from-bad-layout-produces-valid-current-output");
  Check(Same(fallbackRoot,"BF2.exe.manifest",unknownSidecar)&&!Directory.Exists(P(fallbackRoot,"BF2OE.CPython27")),
    "apply-keeps-unowned-sidecar-and-does-not-install-private-Python");
  Write(fallbackRoot,"not-bf2.exe",output);bool wrongName=false;try{Inspect(fallbackEngine,P(fallbackRoot,"not-bf2.exe"));}catch(InvalidDataException){wrongName=true;}
  Check(wrongName&&Same(fallbackRoot,"not-bf2.exe",output),"non-BF2-executable-name-rejected-without-write");
 }
 static object SnapshotFile(string path){return Static("WindowsFileOps","Read",path,128*1024*1024);}
 static IList Requests(string root,byte[] afterResource,byte[] afterExe){
  var list=(IList)Activator.CreateInstance(typeof(List<>).MakeGenericType(T("ParticipantRequest")));
  list.Add(New("ParticipantRequest","resource",HudDll,SnapshotFile(P(root,HudDll)),afterResource));
  list.Add(New("ParticipantRequest","resource",Retired,SnapshotFile(P(root,Retired)),null));
  list.Add(New("ParticipantRequest","exe","BF2.exe",SnapshotFile(P(root,"BF2.exe")),afterExe));return list;
 }
 static object Execute(object coordinator,object binding,IList requests,Action dependencies){
  return Invoke(coordinator,"Execute",binding,requests,"current",new string('a',64),new string('b',64),null,dependencies);
 }
 static void SmallRollback(string root){
  Directory.CreateDirectory(root);byte[] beforeExe=(byte[])Static("EmbeddedStock","Read"),afterExe=(byte[])beforeExe.Clone();afterExe[1024]^=0x20;
  byte[] beforeResource=Encoding.UTF8.GetBytes("original managed helper"),afterResource=Encoding.UTF8.GetBytes("new managed helper"),retiredBytes=Encoding.UTF8.GetBytes("original historical AI member");
  Write(root,"BF2.exe",beforeExe);Write(root,HudDll,beforeResource);Write(root,Retired,retiredBytes);
  for(int scenario=0;scenario<2;++scenario){
   int dependencyCalls=0;bool injected=false,allAfterObserved=false;int selected=scenario;
   Action<string> fault=point=>{if(selected==0&&point=="after-replace:p0001"){injected=true;throw new IOException("fixture mid-transaction failure");}};
   Action dependencies=()=>{++dependencyCalls;if(selected==1&&Same(root,HudDll,afterResource)&&!File.Exists(P(root,Retired))&&Same(root,"BF2.exe",afterExe)){allAfterObserved=true;injected=true;throw new IOException("fixture dependency changed at final barrier");}};
   var binding=Binding(root);var coordinator=New("TransactionCoordinator",fault,(Action<string>)(path=>{}));object result;
   result=Execute(coordinator,binding,Requests(root,afterResource,afterExe),dependencies);
   Check(injected&&(string)Member(result,"Status")=="FailedRolledBack",selected==0?"mid-resource-failure-rolls-back":"final-dependency-change-rolls-back");
   Check(Same(root,HudDll,beforeResource)&&Same(root,Retired,retiredBytes)&&Same(root,"BF2.exe",beforeExe),"all-three-participant-originals-restored-"+selected);
   VerifyNoBackupArtifacts(root,"rollback-"+selected);
   if(selected==1)Check(allAfterObserved&&dependencyCalls==2,"dependencies-checked-once-before-and-once-after-all-writes");
  }
 }
 static int Main(string[] args){
  string report=null;bool prepared=false;
  try{
   if(args.Length<2||args.Length>3)throw new ArgumentException("Usage: <Host.exe> <fixture-root under a temp directory> [report.json within fixture-root]");
   Fixture=Full(args[1]);report=args.Length==3?Path.GetFullPath(args[2]):P(Fixture,"report.json");if(!Under(Fixture,report))throw new ArgumentException("report must stay inside fixture root");
   PrepareRoot(Fixture);prepared=true;Directory.CreateDirectory(Path.GetDirectoryName(report));A=Assembly.LoadFrom(Path.GetFullPath(args[0]));Details["host"]=Path.GetFullPath(args[0]);Details["fixtureRoot"]=Fixture;
   string main=P(Fixture,"upgrade");byte[] good=MainUpgrade(main);SettingsCompatibility(main,P(Fixture,"fallback"),good);SmallRollback(P(Fixture,"rollback"));
   var result=new{status="PASS",count=Cases.Count,cases=Cases.ToArray(),details=Details,scope="actual Host Inspect/Apply and small real file transactions in owned fixtures; no game/runtime/visual acceptance",fixtureRetained=true};
   File.WriteAllText(report,Json.Serialize(result),new UTF8Encoding(false));Console.WriteLine("STRONG_COMPATIBILITY_RESULT="+Json.Serialize(new{status="PASS",count=Cases.Count,report=report}));return 0;
  }catch(Exception error){
   Console.Error.WriteLine(error);if(prepared&&report!=null)File.WriteAllText(report,Json.Serialize(new{status="FAIL",count=Cases.Count,cases=Cases.ToArray(),details=Details,error=error.ToString(),fixtureRetained=true}),new UTF8Encoding(false));return 1;
  }
 }
}
