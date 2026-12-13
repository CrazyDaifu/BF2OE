// Verifies that retired resources are not opened from the current host and
// that the AIService directory shortcut preserves normal transactions.
using System;
using System.Collections;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Reflection;

class VerifyHudShaderResources {
 const BindingFlags F=BindingFlags.Public|BindingFlags.NonPublic|BindingFlags.Instance|BindingFlags.Static;
 const string AiRoot="BF2OE/AIService";
 const string AiManifest=AiRoot+"/PRODUCT_RUNTIME_MANIFEST.json";
 const string Lens="BF2OE/bin/BF2OE.LensMVP.dll";
 static readonly string[] Retired={
  "BF2OE/resources/BF2OE.HudWidescreen.Shaders.zip",
  "BF2OE/resources/BF2OE.HudWidescreen.install.json",
  "BF2OE.resources.zip","BF2OE.CustomKit.Experimental.zip","BF2OE.LensMVP.dll",
  "BF2OE.MissingTexture.addon32","BF2AK105LocalLens.addon32"
 };
 const string ConPath="mods/example/ClientArchives.con";
 const string Con="rem BF2OE HUD MODE2 BEGIN v1\r\nfileManager.mountArchive ../../BF2OE/resources/BF2OE.HudWidescreen.Shaders.zip Shaders\r\nrem BF2OE HUD MODE2 END v1\r\n";
 static Assembly A;
 static object catalog;
 static byte[] stock;
 static string[] aiPaths;
 static int checks;

 static Type T(string name){return A.GetType("BF2Patcher."+name,true);}
 static object New(string t,params object[] a){return Activator.CreateInstance(T(t),F,null,a,null);}
 static object Get(object o,string name){
  var f=o.GetType().GetField(name,F);
  return f!=null?f.GetValue(o):o.GetType().GetProperty(name,F).GetValue(o,null);
 }
 static void Set(object o,string n,object v){o.GetType().GetProperty(n,F).SetValue(o,v,null);}
 static object Invoke(Type type,object o,string name,object[] args){
  try{return type.GetMethods(F).Single(m=>m.Name==name&&m.GetParameters().Length==args.Length).Invoke(o,args);}
  catch(TargetInvocationException e){throw e.InnerException;}
 }
 static object Call(object o,string n,params object[] a){return Invoke(o.GetType(),o,n,a);}
 static object Static(string t,string n,params object[] a){return Invoke(T(t),null,n,a);}
 static void Check(bool truth,string name){
  if(!truth)throw new Exception(name);
  checks++;Console.WriteLine("PASS "+name);
 }
 static string PathOf(string dir,string relative){return Path.Combine(dir,relative.Replace('/',Path.DirectorySeparatorChar));}
 static void Write(string dir,string relative,string value){
  string file=PathOf(dir,relative);Directory.CreateDirectory(Path.GetDirectoryName(file));File.WriteAllText(file,value);
 }
 static string Setup(string root,string subdir){
  string directory=Path.Combine(root,subdir);Directory.CreateDirectory(directory);
  File.WriteAllBytes(PathOf(directory,"BF2.exe"),stock);
  return directory;
 }

 static object Engine(){return New("FeatureEngine",catalog,(Action<string>)(x=>{}));}
 static object Inspect(object engine,string dir){return Call(engine,"InspectFile",PathOf(dir,"BF2.exe"));}
 static object Snapshot(object inspection){return Get(inspection,"Snapshot");}
 static object Settings(object inspection){return Get(inspection,"Config");}
 static object Apply(object engine,string dir,object inspection,object settings){
  return Call(engine,"ChangeFileSettings",PathOf(dir,"BF2.exe"),settings,Get(inspection,"SHA256"));
 }
 static void DisableAi(object settings){Set(settings,"AiEnhancementEnabled",false);Set(settings,"AiAsyncEnabled",false);}
 static void BumpWeapon(object s){
  int old=(int)Get(s,"GrenadeMs");
  Set(s,"GrenadeMs",old==180?181:180);
 }
 static bool AiPending(object snapshot,bool enable){return (bool)Static("ResourcePlanner","AiLayoutPending",snapshot,enable,enable);}
 static object NewTiming(){return New("HostOperationTiming","ai-resource-verification",null);}
 static int Count(object timing,string bucket){
  var counts=(IDictionary)Get(timing,"counts");
  return counts.Contains(bucket)?Convert.ToInt32(counts[bucket]):0;
 }
 static void LegacyUntouchedAndAbsentAi(string root){
  string dir=Setup(root,"old-resources");
  string[] legacy=Retired.Concat(new[]{ConPath}).ToArray();
  foreach(string path in legacy){
   Write(dir,path,path==ConPath?Con:"R129 managed residue "+path);
   File.SetLastWriteTimeUtc(PathOf(dir,path),new DateTime(2020,3,13,8,40,00,DateTimeKind.Utc));
  }
  var stamps=legacy.ToDictionary(path=>path,path=>File.GetLastWriteTimeUtc(PathOf(dir,path)));
  var engine=Engine();
  var warm=Inspect(engine,dir);var setup=Settings(warm);DisableAi(setup);Apply(engine,dir,warm,setup);

  var timing=NewTiming();var locks=new List<FileStream>();
  var time=Stopwatch.StartNew();
  try{
   foreach(string path in legacy)locks.Add(new FileStream(PathOf(dir,path),FileMode.Open,FileAccess.Read,FileShare.None));
   time.Restart();
   using((IDisposable)Call(timing,"EnterWorker")){
    var inspected=Inspect(engine,dir);var snapshot=Snapshot(inspected);
    var companions=(IDictionary)Get(snapshot,"Companions");var errors=(IDictionary)Get(snapshot,"ObservationErrors");
    Check(legacy.All(path=>!companions.Contains(path)&&!errors.Contains(path)),"ordinary preview opens none of the retired files");
    Check((bool)Get(snapshot,"AiServiceRootObserved")&&Get(snapshot,"AiServiceRootIdentity")==null,"missing AIService recorded as a directory observation");
    Check(!AiPending(snapshot,false)&&AiPending(snapshot,true),"missing disabled service is current; enabling becomes pending");
    var s=Settings(inspected);DisableAi(s);BumpWeapon(s);
    Check(Get(Apply(engine,dir,inspected,s),"AfterSHA256")!=null,"unrelated weapon setting applies with all old files exclusively locked");
   }
   time.Stop();
  }finally{foreach(var handle in locks)handle.Dispose();}
  Check(legacy.All(path=>File.ReadAllText(PathOf(dir,path))==(path==ConPath?Con:"R129 managed residue "+path)
     &&File.GetLastWriteTimeUtc(PathOf(dir,path))==stamps[path]),"old files retain bytes and timestamps");
  Check(Count(timing,"ai-service-member-probes")==0&&Count(timing,"ai-service-directory-probes")==4,"missing disabled path makes four directory checks and zero member probes");
  Check(!Directory.Exists(PathOf(dir,AiRoot)),"weapon apply leaves missing AIService absent");
  Console.WriteLine("AI_RESOURCE_FAST_PATH totalPreviewAndApplyMs="+time.ElapsedMilliseconds
    +" formerMemberProbesPerPreview="+aiPaths.Length+" actualMemberProbes="+Count(timing,"ai-service-member-probes"));
 }
 static void ExistingPartialAi(string root){
  string dir=Setup(root,"partial-ai");
  string managed=aiPaths.First(p=>p!=AiManifest);
  string foreign=AiRoot+"/user-keep.txt";
  Write(dir,managed,"partial managed file");Write(dir,foreign,"user-owned");
  var engine=Engine();var measured=NewTiming();object inspection;
  using((IDisposable)Call(measured,"EnterWorker"))inspection=Inspect(engine,dir);
  Check(Count(measured,"ai-service-member-probes")==aiPaths.Length,"present resource directory still inspects the whole managed list without a manifest");
  Check(AiPending(Snapshot(inspection),false),"partial service with no manifest is pending cleanup");
  var s=Settings(inspection);DisableAi(s);Apply(engine,dir,inspection,s);
  Check(!File.Exists(PathOf(dir,managed))&&File.ReadAllText(PathOf(dir,foreign))=="user-owned","disable removes partial current members and keeps unrelated files");
  Check(!AiPending(Snapshot(Inspect(engine,dir)),false),"remaining empty/private foreign directory is clean");
  string retired=AiRoot+"/retired-managed-output.txt";
  Write(dir,retired,"obsolete managed member");
  Write(dir,AiManifest,"{\"files\":[{\"path\":\"retired-managed-output.txt\"}]}");
  inspection=Inspect(engine,dir);s=Settings(inspection);DisableAi(s);Apply(engine,dir,inspection,s);
  Check(!File.Exists(PathOf(dir,retired))&&!File.Exists(PathOf(dir,AiManifest))&&File.ReadAllText(PathOf(dir,foreign))=="user-owned","on-disk service manifest still identifies obsolete members for cleanup");
 }
 static void ChangedAfterPreview(string root){
  string dir=Setup(root,"appears-after-preview");var engine=Engine();
  var inspection=Inspect(engine,dir);var s=Settings(inspection);DisableAi(s);
  Write(dir,AiRoot+"/user-keep.txt","appeared");
  try{Apply(engine,dir,inspection,s);throw new Exception("changed directory accepted");}
  catch(IOException e){Check(e.Message.Contains("目录在预览后已改变"),"directory appearing after preview is rejected");}
  Check(stock.SequenceEqual(File.ReadAllBytes(PathOf(dir,"BF2.exe")))&&File.ReadAllText(PathOf(dir,AiRoot+"/user-keep.txt"))=="appeared","stale preview leaves EXE and appeared foreign data alone");
 }
 static void ChangedDuringStage(string root){
  string dir=Setup(root,"appears-during-staging");var preview=Inspect(Engine(),dir);var observed=Snapshot(preview);
  var binding=Get(observed,"Binding");
  var before=Get(observed,"File");
  var requests=(IList)Activator.CreateInstance(typeof(List<>).MakeGenericType(T("ParticipantRequest")));
  string aiPath=aiPaths.First(p=>p!=AiManifest);
  requests.Add(New("ParticipantRequest","resource",aiPath,New("FileSnapshot"),new byte[]{1,4,7}));
  requests.Add(New("ParticipantRequest","exe","BF2.exe",before,stock));
  Action<string> fault=point=>{
   if(point=="after-stage:p0001")Write(dir,AiRoot+"/user-keep.txt","appeared midway");
  };
  var txn=New("TransactionCoordinator",fault,(Action<string>)(path=>{}));
  Action verify=()=>Static("AiServiceResources","RequireObservedRoot",observed);
  var result=Call(txn,"ExecuteWithStagedExe",binding,requests,"current",null,null,null,null,verify,null);
  Check((string)Get(result,"Status")=="AbortedUnchanged"&&((string)Get(result,"Message")).Contains("目录在预览后已改变"),"publication rejects an AIService directory created during staging");
  Check(stock.SequenceEqual(File.ReadAllBytes(PathOf(dir,"BF2.exe")))&&!File.Exists(PathOf(dir,aiPath))
     &&File.ReadAllText(PathOf(dir,AiRoot+"/user-keep.txt"))=="appeared midway","stage rejection leaves the original and external directory untouched");
  Check(!Directory.Exists(PathOf(dir,"BF2OE/.apply")),"staged files and journal removed after rejection");
 }
 static void BlockedRoot(string root){
  string dir=Setup(root,"file-as-directory");Write(dir,AiRoot,"file blocking the target directory");
  var inspection=Inspect(Engine(),dir);var snapshot=Snapshot(inspection);
  var errors=(IDictionary)Get(snapshot,"ObservationErrors");
  Check(errors.Contains(AiRoot)&&AiPending(snapshot,false),"file at directory path is an error, not absence");
 }
 static void RedirectedRoot(string root){
  string dir=Setup(root,"ai-directory-redirect");
  string redirect=PathOf(dir,AiRoot),target=PathOf(dir,"separate-target");
  Directory.CreateDirectory(Path.GetDirectoryName(redirect));Directory.CreateDirectory(target);
  File.WriteAllText(Path.Combine(target,"sentinel.txt"),"outside managed tree");
  var junction=new ProcessStartInfo("cmd.exe","/d /c mklink /J \""+redirect+"\" \""+target+"\""){
   UseShellExecute=false,CreateNoWindow=true,RedirectStandardOutput=true,RedirectStandardError=true};
  using(var p=Process.Start(junction)){
   p.WaitForExit();
   if(p.ExitCode!=0)throw new IOException(p.StandardOutput.ReadToEnd()+p.StandardError.ReadToEnd());
  }
  try{
   var timing=NewTiming();object inspection;
   using((IDisposable)Call(timing,"EnterWorker"))inspection=Inspect(Engine(),dir);
   var errors=(IDictionary)Get(Snapshot(inspection),"ObservationErrors");
   Check(errors.Contains(AiRoot)&&Count(timing,"ai-service-member-probes")==0&&AiPending(Snapshot(inspection),false),"redirect is reported and never traversed");
   Check(File.ReadAllText(Path.Combine(target,"sentinel.txt"))=="outside managed tree","redirect target remains untouched");
  }finally{Directory.Delete(redirect);}
 }
 static void EnableFromAbsent(string root){
  string dir=Setup(root,"enable-then-disable");
  var engine=Engine();var inspection=Inspect(engine,dir);var s=Settings(inspection);
  Set(s,"AiEnhancementEnabled",true);Set(s,"AiAsyncEnabled",true);
  Check(Get(Apply(engine,dir,inspection,s),"AfterSHA256")!=null,"missing enabled service publishes the entire runtime transaction");
  Check(aiPaths.All(path=>File.Exists(PathOf(dir,path))),"all current AIService members present");
  var actual=Inspect(engine,dir);
  Check(!AiPending(Snapshot(actual),true),"published AIService and companion match current identities");
  s=Settings(actual);DisableAi(s);Apply(engine,dir,actual,s);
  Check(aiPaths.All(path=>!File.Exists(PathOf(dir,path)))&&!AiPending(Snapshot(Inspect(engine,dir)),false),"disable removes already installed service");
 }
 static bool ResourcePending(object inspected,object settings){
  return (bool)Static("ResourcePlanner","LayoutPending",Snapshot(inspected),settings);
 }
 static void SharedLensLayout(string root){
  string dir=Setup(root,"shared-lens");
  string lens=PathOf(dir,Lens);
  var engine=Engine();var inspection=Inspect(engine,dir);var settings=Settings(inspection);
  DisableAi(settings);
  Set(settings,"AudioEnhancementEnabled",false);
  Set(settings,"HudWidescreenMode",0);
  Set(settings,"LensRegionRecognitionEnabled",false);
  Set(settings,"InfantrySwimEnabled",false);
  Set(settings,"AdsReloadEnabled",false);
  Apply(engine,dir,inspection,settings);
  inspection=Inspect(engine,dir);settings=Settings(inspection);
  Check(!File.Exists(lens)&&!ResourcePending(inspection,settings),"disabled shared lens component may be absent");

  Set(settings,"LensRegionRecognitionEnabled",true);
  Check(ResourcePending(inspection,settings),"lens-only settings require the shared DLL");
  Apply(engine,dir,inspection,settings);
  inspection=Inspect(engine,dir);settings=Settings(inspection);
  Check(File.Exists(lens)&&!ResourcePending(inspection,settings),"lens-only deploys a matching DLL");
  var good=File.ReadAllBytes(lens);
  Set(settings,"LensRegionRecognitionEnabled",false);
  Set(settings,"InfantrySwimEnabled",true);
  Check(!ResourcePending(inspection,settings),"switching to swim-only reuses the same DLL");
  Apply(engine,dir,inspection,settings);

  var damaged=(byte[])good.Clone();
  damaged[damaged.Length-1]^=1;
  File.WriteAllBytes(lens,damaged);
  inspection=Inspect(engine,dir);settings=Settings(inspection);
  Check(ResourcePending(inspection,settings),"same-size damaged shared DLL needs maintenance");
  Apply(engine,dir,inspection,settings);
  Check(good.SequenceEqual(File.ReadAllBytes(lens)),"swim-only repairs the damaged shared DLL");
  File.Delete(lens);
  inspection=Inspect(engine,dir);settings=Settings(inspection);
  Check(ResourcePending(inspection,settings),"missing shared DLL needs maintenance for swim-only");
  Apply(engine,dir,inspection,settings);
  Check(good.SequenceEqual(File.ReadAllBytes(lens)),"swim-only restores the missing shared DLL");

  inspection=Inspect(engine,dir);settings=Settings(inspection);
  Set(settings,"InfantrySwimEnabled",false);
  Set(settings,"AdsReloadEnabled",true);
  Check(!ResourcePending(inspection,settings),"ADS-only settings reuse the same DLL");
  Apply(engine,dir,inspection,settings);
  File.Delete(lens);
  inspection=Inspect(engine,dir);settings=Settings(inspection);
  Check(ResourcePending(inspection,settings),"missing shared DLL needs maintenance for ADS-only");
  Apply(engine,dir,inspection,settings);
  Check(good.SequenceEqual(File.ReadAllBytes(lens)),"ADS-only restores the missing shared DLL");

  inspection=Inspect(engine,dir);settings=Settings(inspection);
  Set(settings,"AdsReloadEnabled",false);
  Check(ResourcePending(inspection,settings),"deactivating all three features retires the shared DLL");
  Apply(engine,dir,inspection,settings);
  Check(!File.Exists(lens),"shared DLL removed on deactivation");
  File.WriteAllBytes(lens,good);
  inspection=Inspect(engine,dir);settings=Settings(inspection);
  Check(ResourcePending(inspection,settings),"shared DLL residue is reported with all three features disabled");
  Apply(engine,dir,inspection,settings);

  Directory.CreateDirectory(lens);
  string sentinel=Path.Combine(lens,"keep.txt");
  File.WriteAllText(sentinel,"foreign directory");
  byte[] before=File.ReadAllBytes(PathOf(dir,"BF2.exe"));
  inspection=Inspect(engine,dir);settings=Settings(inspection);
  Check(((IDictionary)Get(Snapshot(inspection),"ObservationErrors")).Contains(Lens)&&ResourcePending(inspection,settings),
   "a directory at the managed DLL path is an observation error");
  try{Apply(engine,dir,inspection,settings);throw new Exception("directory accepted as a DLL");}
  catch(IOException error){Check(error.Message.Contains("目录占用"),"apply rejects the obstructing directory");}
  Check(before.SequenceEqual(File.ReadAllBytes(PathOf(dir,"BF2.exe")))&&File.ReadAllText(sentinel)=="foreign directory",
   "DLL path conflict changes neither the executable nor the directory");
 }
 static void SmokeUsesBundledInterpreter(string root){
  string dir=Setup(root,"smoke");
  Directory.CreateDirectory(PathOf(dir,"mods/bf2"));
  string stalePython="BF2OE/AIService/runtime/python/python.exe";
  string smokeArchive="BF2OE/resources/smoke/bf2.zip",smokeReceipt="BF2OE/resources/smoke/_receipts/bf2.zip";
  string work=PathOf(dir,"BF2OE/SmokeWork");
  Write(dir,stalePython,"incomplete AI interpreter");
  byte[] original=File.ReadAllBytes(PathOf(dir,"BF2.exe"));
  string status=(string)Static("SmokeResourceService","ApplyFiltered",PathOf(dir,"BF2.exe"),"bf2","",false,4000,3000);
  Check(!String.IsNullOrWhiteSpace(status)&&!Directory.Exists(work),"no-op smoke cleanup does not extract a runtime");
  Write(dir,smokeArchive,"owned smoke fixture");
  Write(dir,smokeReceipt,"owned smoke fixture");
  status=(string)Static("SmokeResourceService","ApplyFiltered",PathOf(dir,"BF2.exe"),"bf2","",false,4000,3000);
  Check(!String.IsNullOrWhiteSpace(status)&&!File.Exists(PathOf(dir,smokeArchive))&&!File.Exists(PathOf(dir,smokeReceipt)),
   "smoke cleanup succeeds beside an incomplete installed AI interpreter");
  Check(File.ReadAllText(PathOf(dir,stalePython))=="incomplete AI interpreter"&&original.SequenceEqual(File.ReadAllBytes(PathOf(dir,"BF2.exe")))&&
   !Directory.Exists(work),"smoke cleanup preserves AI and EXE files and removes its temporary interpreter");
 }
 public static int Main(string[] args){
  string temp=Path.GetFullPath(Path.GetTempPath());
  if(!temp.EndsWith(Path.DirectorySeparatorChar.ToString(),StringComparison.Ordinal))temp+=Path.DirectorySeparatorChar;
  string root=Path.GetFullPath(Path.Combine(temp,"r-"+Guid.NewGuid().ToString("N").Substring(0,8)));
  if(!root.StartsWith(temp,StringComparison.OrdinalIgnoreCase))throw new IOException("fixture path escaped");
  Directory.CreateDirectory(root);
  try{
   A=Assembly.LoadFile(Path.GetFullPath(args[0]));
   catalog=Get(Static("FeatureEngine","Embedded"),"Catalog");
   stock=(byte[])Static("EmbeddedStock","Read");
   aiPaths=(string[])T("AiServiceResources").GetProperty("Paths",F).GetValue(null,null);
   LegacyUntouchedAndAbsentAi(root);
   ExistingPartialAi(root);
   ChangedAfterPreview(root);
   ChangedDuringStage(root);
   BlockedRoot(root);
   RedirectedRoot(root);
   EnableFromAbsent(root);
   SharedLensLayout(root);
   SmokeUsesBundledInterpreter(root);
   Console.WriteLine("PASS "+checks+" current resource checks; private files only");
   return 0;
  }catch(Exception e){Console.Error.WriteLine(e);return 1;}
  finally{if(Directory.Exists(root))Directory.Delete(root,true);}
 }
}
